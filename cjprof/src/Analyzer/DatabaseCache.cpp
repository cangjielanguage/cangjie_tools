// Copyright (c) Huawei Technologies Co., Ltd. 2026. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include "Analyzer/DatabaseCache.h"
#include "Analyzer/Logger.h"
#include <fstream>
#include <cstring>
#include <cstdint>
#include <unordered_map>
#include <sys/stat.h>

#ifdef _WIN32
#include <process.h>
#define CJPROF_GETPID() _getpid()
#else
#include <unistd.h>
#define CJPROF_GETPID() getpid()
#endif

namespace cjprof {

// Version 4 invalidates caches with unnormalized names or incomplete local roots.
static constexpr uint32_t K_CACHE_FORMAT_VERSION = 4;

#pragma pack(push, 1)
struct BinaryHeader
{
    char magic[8] = {'c', 'j', 'p', 'r', 'o', 'f', 'd', 'b'};
    uint32_t version = K_CACHE_FORMAT_VERSION;
    uint32_t header_size;

    uint64_t snapshot_offset;
    uint64_t snapshot_size;

    uint64_t classes_offset;
    uint64_t classes_count;

    uint64_t objects_offset;
    uint64_t objects_count;

    uint64_t refs_offset;
    uint64_t refs_count;

    uint64_t gcroots_offset;
    uint64_t gcroots_count;

    uint64_t dominance_offset;
    uint64_t dominance_count;

    uint64_t children_offset;
    uint64_t children_count;

    uint64_t strings_offset;
    uint64_t strings_size;
};

struct SnapshotEntry
{
    uint64_t heapTotalSize;
    uint64_t objectCount;
    uint64_t gcRootCount;
    uint64_t usedSize;
    uint64_t addressRangeStart;
    uint64_t addressRangeEnd;
};

struct ClassEntry
{
    uint64_t class_id;
    uint32_t name_offset;
    uint64_t size;
    uint8_t is_struct;
};

struct ObjectEntry
{
    uint64_t object_id;
    uint64_t class_id;
    uint64_t size;
    uint64_t address;
    uint8_t category;
    uint32_t name_offset;
    uint8_t is_pinned;
    uint8_t is_large;
    uint64_t refs_offset;
    uint32_t refs_count;
};

struct GcRootEntry
{
    uint8_t type;
    uint64_t object_id;
    uint32_t thread_idx;
    uint32_t frame_idx;
};

struct DominanceEntry
{
    uint64_t object_id;
    uint64_t parent_id;
    uint64_t retained_size;
    uint64_t shallow_size;
    uint32_t depth;
    uint64_t children_offset;
    uint32_t children_count;
};

struct SourceFingerprintTrailer
{
    char magic[8] = {'c', 'j', 'p', 'r', 'o', 'f', 's', 'f'};
    uint32_t version = 1;
    uint64_t sourceSize;
    uint64_t sourceMtimeSec;
    uint64_t sourceMtimeNsec;
    uint64_t sourceInode;
};
#pragma pack(pop)

static std::string getCachePath(const std::string& heapFilePath)
{
    return heapFilePath + ".cjprof.db";
}

bool DatabaseCache::GetSourceFingerprint(const std::string& heapFilePath, SourceFingerprint& fp)
{
    struct stat st = {0};
    if (stat(heapFilePath.c_str(), &st) != 0) {
        return false;
    }
    fp.size = static_cast<uint64_t>(st.st_size);
    fp.mtimeSec = static_cast<uint64_t>(st.st_mtime);
    fp.mtimeNsec = 0;
    fp.inode = 0;
#if !defined(_WIN32)
#if defined(__APPLE__)
    fp.mtimeNsec = static_cast<uint64_t>(st.st_mtimespec.tv_nsec);
#else
    fp.mtimeNsec = static_cast<uint64_t>(st.st_mtim.tv_nsec);
#endif
    fp.inode = static_cast<uint64_t>(st.st_ino);
#endif
    return true;
}

static bool SourceFingerprintMatches(const SourceFingerprintTrailer& trailer, const SourceFingerprint& fp)
{
    if ((trailer.sourceSize != fp.size) || (trailer.sourceMtimeSec != fp.mtimeSec)) {
        return false;
    }
#if !defined(_WIN32)
    if ((trailer.sourceMtimeNsec != fp.mtimeNsec) || (trailer.sourceInode != fp.inode)) {
        return false;
    }
#endif
    return true;
}

bool DatabaseCache::isCacheValid(const std::string& heapFilePath)
{
    std::ifstream file(getCachePath(heapFilePath), std::ios::binary);
    if (!file) {
        return false;
    }
    char magic[8];
    file.read(magic, 8);
    return file.gcount() == 8 && std::memcmp(magic, "cjprofdb", 8) == 0;
}

bool DatabaseCache::save(const std::string& heapFilePath,
                         const SourceFingerprint& sourceFp,
                         const SnapshotInfo& snapshot,
                         const std::vector<ClassInfo>& classes,
                         const std::vector<HeapObject>& objects,
                         const std::vector<GcRoot>& gcRoots,
                         const std::vector<DominanceNode>& dominanceNodes)
{
    std::string dbPath = getCachePath(heapFilePath);
    std::string tmpPath = dbPath + ".tmp." + std::to_string(CJPROF_GETPID());
    std::remove(tmpPath.c_str());

    // Build string table (deduplicated)
    std::unordered_map<std::string, uint32_t> stringOffsets;
    std::string stringTableData;
    auto addString = [&](const std::string& s) -> uint32_t {
        auto it = stringOffsets.find(s);
        if (it != stringOffsets.end()) {
            return it->second;
        }
        uint32_t offset = static_cast<uint32_t>(stringTableData.size());
        stringOffsets[s] = offset;
        stringTableData += s;
        stringTableData.push_back('\0');
        return offset;
    };

    // Pre-populate string table so header.strings_size is correct
    for (const auto& cls : classes) {
        addString(cls.class_name);
    }
    for (const auto& obj : objects) {
        addString(obj.name);
    }

    // Flatten refs and children into contiguous arrays
    std::vector<uint64_t> flatRefs;
    std::vector<uint64_t> flatChildren;
    size_t totalRefs = 0;
    size_t totalChildren = 0;
    for (const auto& obj : objects) {
        totalRefs += obj.refs.size();
    }
    for (const auto& node : dominanceNodes) {
        totalChildren += node.children.size();
    }
    flatRefs.reserve(totalRefs);
    flatChildren.reserve(totalChildren);
    for (const auto& obj : objects) {
        flatRefs.insert(flatRefs.end(), obj.refs.begin(), obj.refs.end());
    }
    for (const auto& node : dominanceNodes) {
        flatChildren.insert(flatChildren.end(), node.children.begin(), node.children.end());
    }

    // Calculate section offsets
    BinaryHeader header;
    header.header_size = sizeof(BinaryHeader);

    uint64_t offset = sizeof(BinaryHeader);
    header.snapshot_offset = offset;
    header.snapshot_size = sizeof(SnapshotEntry);
    offset += header.snapshot_size;

    header.classes_offset = offset;
    header.classes_count = classes.size();
    offset += classes.size() * sizeof(ClassEntry);

    header.objects_offset = offset;
    header.objects_count = objects.size();
    offset += objects.size() * sizeof(ObjectEntry);

    header.refs_offset = offset;
    header.refs_count = flatRefs.size();
    offset += flatRefs.size() * sizeof(uint64_t);

    header.gcroots_offset = offset;
    header.gcroots_count = gcRoots.size();
    offset += gcRoots.size() * sizeof(GcRootEntry);

    header.dominance_offset = offset;
    header.dominance_count = dominanceNodes.size();
    offset += dominanceNodes.size() * sizeof(DominanceEntry);

    header.children_offset = offset;
    header.children_count = flatChildren.size();
    offset += flatChildren.size() * sizeof(uint64_t);

    header.strings_offset = offset;
    header.strings_size = stringTableData.size();

    // Write file
    std::ofstream file(tmpPath, std::ios::binary);
    if (!file) {
        LOG_ERROR("Failed to open cache file for writing: {}", tmpPath);
        return false;
    }

    file.write(reinterpret_cast<const char*>(&header), sizeof(header));

    SnapshotEntry snap{snapshot.heap_total_size, snapshot.object_count, snapshot.gc_root_count, snapshot.used_size,
        snapshot.address_range_start, snapshot.address_range_end};
    file.write(reinterpret_cast<const char*>(&snap), sizeof(snap));

    for (const auto& cls : classes) {
        ClassEntry e{cls.class_id, addString(cls.class_name), cls.size, static_cast<uint8_t>(cls.is_struct ? 1 : 0)};
        file.write(reinterpret_cast<const char*>(&e), sizeof(e));
    }

    uint64_t refsIdx = 0;
    for (const auto& obj : objects) {
        ObjectEntry e{
            obj.object_id, obj.class_id, obj.size, obj.address,
            static_cast<uint8_t>(obj.category), addString(obj.name),
            static_cast<uint8_t>(obj.is_pinned ? 1 : 0), static_cast<uint8_t>(obj.is_large ? 1 : 0),
            refsIdx, static_cast<uint32_t>(obj.refs.size())
        };
        file.write(reinterpret_cast<const char*>(&e), sizeof(e));
        refsIdx += obj.refs.size();
    }

    if (!flatRefs.empty()) {
        file.write(reinterpret_cast<const char*>(flatRefs.data()), flatRefs.size() * sizeof(uint64_t));
    }

    for (const auto& root : gcRoots) {
        GcRootEntry e{static_cast<uint8_t>(root.type), root.object_id, root.thread_idx, root.frame_idx};
        file.write(reinterpret_cast<const char*>(&e), sizeof(e));
    }

    uint64_t childIdx = 0;
    for (const auto& node : dominanceNodes) {
        DominanceEntry e{
            node.object_id, node.parent_id, node.retained_size, node.shallow_size,
            node.depth, childIdx, static_cast<uint32_t>(node.children.size())
        };
        file.write(reinterpret_cast<const char*>(&e), sizeof(e));
        childIdx += node.children.size();
    }

    if (!flatChildren.empty()) {
        file.write(reinterpret_cast<const char*>(flatChildren.data()), flatChildren.size() * sizeof(uint64_t));
    }

    if (!stringTableData.empty()) {
        file.write(stringTableData.data(), stringTableData.size());
    }

    SourceFingerprintTrailer trailer;
    trailer.sourceSize = sourceFp.size;
    trailer.sourceMtimeSec = sourceFp.mtimeSec;
    trailer.sourceMtimeNsec = sourceFp.mtimeNsec;
    trailer.sourceInode = sourceFp.inode;
    file.write(reinterpret_cast<const char*>(&trailer), sizeof(trailer));

    file.close();
    if (file.fail()) {
        LOG_ERROR("Failed to write cache file: {}", tmpPath);
        std::remove(tmpPath.c_str());
        return false;
    }

#if defined(_WIN32)
    if (std::rename(tmpPath.c_str(), dbPath.c_str()) != 0) {
        std::remove(dbPath.c_str());
        if (std::rename(tmpPath.c_str(), dbPath.c_str()) != 0) {
            LOG_ERROR("Failed to rename cache file from {} to {}", tmpPath, dbPath);
            std::remove(tmpPath.c_str());
            return false;
        }
    }
#else
    if (std::rename(tmpPath.c_str(), dbPath.c_str()) != 0) {
        LOG_ERROR("Failed to rename cache file from {} to {}", tmpPath, dbPath);
        std::remove(tmpPath.c_str());
        return false;
    }
#endif

    LOG_DEBUG("Binary cache saved: {} (objects={}, refs={}, children={})",
        dbPath, objects.size(), flatRefs.size(), flatChildren.size());
    return true;
}

bool DatabaseCache::load(const std::string& heapFilePath,
                         const SourceFingerprint& sourceFp,
                         SnapshotInfo& outSnapshot,
                         std::vector<ClassInfo>& outClasses,
                         std::vector<HeapObject>& outObjects,
                         std::vector<GcRoot>& outGcRoots,
                         std::vector<DominanceNode>& outDominanceNodes,
                         StringTable& outStringTable)
{
    SnapshotInfo snapshot{};
    std::vector<ClassInfo> classes{};
    std::vector<HeapObject> objects{};
    std::vector<GcRoot> gcRoots{};
    std::vector<DominanceNode> dominanceNodes{};
    StringTable stringTable{};
    std::string dbPath = getCachePath(heapFilePath);
    std::ifstream file(dbPath, std::ios::binary);
    if (!file) {
        LOG_ERROR("Failed to open cache file: {}", dbPath);
        return false;
    }

    BinaryHeader header;
    file.read(reinterpret_cast<char*>(&header), sizeof(header));
    if (file.gcount() != sizeof(header)) {
        LOG_ERROR("Cache file too small: {}", dbPath);
        return false;
    }
    if (std::memcmp(header.magic, "cjprofdb", 8) != 0) {
        LOG_ERROR("Invalid cache file magic: {}", dbPath);
        return false;
    }
    if (header.version != K_CACHE_FORMAT_VERSION) {
        LOG_ERROR("Unsupported cache file version: {}", header.version);
        return false;
    }

    file.seekg(0, std::ios::end);
    const auto fileSize = file.tellg();

    SourceFingerprintTrailer trailer;
    bool trailerFound = false;
    if (fileSize >= static_cast<std::streamoff>(sizeof(trailer))) {
        file.seekg(static_cast<std::streamoff>(fileSize) - static_cast<std::streamoff>(sizeof(trailer)));
        file.read(reinterpret_cast<char*>(&trailer), sizeof(trailer));
        trailerFound = (file.gcount() == sizeof(trailer)) &&
            (std::memcmp(trailer.magic, "cjprofsf", sizeof(trailer.magic)) == 0) && (trailer.version == 1);
    }
    if (!trailerFound) {
        LOG_ERROR("Cache predates source dump binding, ignoring cache: {}", dbPath);
        return false;
    }
    if (!SourceFingerprintMatches(trailer, sourceFp)) {
        LOG_ERROR("Cache does not match source dump, ignoring cache: {}", dbPath);
        return false;
    }
    auto sectionFits = [fileSize](uint64_t offset, uint64_t count, uint64_t elemSize) -> bool {
        if ((elemSize == 0) || (count > UINT64_MAX / elemSize)) {
            return false;
        }
        uint64_t need = count * elemSize;
        if (offset > static_cast<uint64_t>(fileSize)) {
            return false;
        }
        return need <= static_cast<uint64_t>(fileSize) - offset;
    };
    if (!sectionFits(header.snapshot_offset, 1, sizeof(SnapshotEntry)) ||
        !sectionFits(header.classes_offset, header.classes_count, sizeof(ClassEntry)) ||
        !sectionFits(header.objects_offset, header.objects_count, sizeof(ObjectEntry)) ||
        !sectionFits(header.refs_offset, header.refs_count, sizeof(uint64_t)) ||
        !sectionFits(header.gcroots_offset, header.gcroots_count, sizeof(GcRootEntry)) ||
        !sectionFits(header.dominance_offset, header.dominance_count, sizeof(DominanceEntry)) ||
        !sectionFits(header.children_offset, header.children_count, sizeof(uint64_t)) ||
        !sectionFits(header.strings_offset, header.strings_size, 1)) {
        LOG_ERROR("Cache file corrupt: section table exceeds file size: {}", dbPath);
        return false;
    }

    // Read snapshot
    file.seekg(static_cast<std::streamoff>(header.snapshot_offset));
    SnapshotEntry snap;
    file.read(reinterpret_cast<char*>(&snap), sizeof(snap));
    if (file.gcount() != sizeof(snap)) {
        LOG_ERROR("Cache file corrupt: snapshot entry truncated: {}", dbPath);
        return false;
    }
    snapshot.heap_total_size = snap.heapTotalSize;
    snapshot.object_count = snap.objectCount;
    snapshot.gc_root_count = snap.gcRootCount;
    snapshot.used_size = snap.usedSize;
    snapshot.address_range_start = snap.addressRangeStart;
    snapshot.address_range_end = snap.addressRangeEnd;

    // Read string table
    std::string stringTableData;
    if (header.strings_size > 0) {
        stringTableData.resize(header.strings_size);
        file.seekg(static_cast<std::streamoff>(header.strings_offset));
        file.read(stringTableData.data(), static_cast<std::streamsize>(header.strings_size));
        if (static_cast<uint64_t>(file.gcount()) != header.strings_size) {
            LOG_ERROR("Cache file corrupt: string table truncated: {}", dbPath);
            return false;
        }
    }
    auto getString = [&](uint32_t offset) -> const char* {
        return offset < stringTableData.size() ? stringTableData.data() + offset : "";
    };

    struct ObjectRefsInfo { uint64_t refs_offset; uint32_t refs_count; };
    struct NodeChildrenInfo { uint64_t children_offset; uint32_t children_count; };

    std::vector<ObjectRefsInfo> objectRefsInfos;
    std::vector<NodeChildrenInfo> nodeChildrenInfos;
    objectRefsInfos.reserve(header.objects_count);
    nodeChildrenInfos.reserve(header.dominance_count);

    // Read classes
    classes.resize(header.classes_count);
    if (header.classes_count > 0) {
        file.seekg(static_cast<std::streamoff>(header.classes_offset));
        for (uint64_t i = 0; i < header.classes_count; ++i) {
            ClassEntry e;
            file.read(reinterpret_cast<char*>(&e), sizeof(e));
            if (file.gcount() != sizeof(e)) {
                LOG_ERROR("Cache file corrupt: class entry {} truncated: {}", i, dbPath);
                return false;
            }
            ClassInfo cls;
            cls.class_id = e.class_id;
            cls.class_name = getString(e.name_offset);
            cls.size = e.size;
            cls.is_struct = e.is_struct != 0;
            classes[i] = cls;
            stringTable[e.class_id] = cls.class_name;
        }
    }

    // Read objects
    objects.resize(header.objects_count);
    if (header.objects_count > 0) {
        file.seekg(static_cast<std::streamoff>(header.objects_offset));
        for (uint64_t i = 0; i < header.objects_count; ++i) {
            ObjectEntry e;
            file.read(reinterpret_cast<char*>(&e), sizeof(e));
            if (file.gcount() != sizeof(e)) {
                LOG_ERROR("Cache file corrupt: object entry {} truncated: {}", i, dbPath);
                return false;
            }
            HeapObject obj;
            obj.object_id = e.object_id;
            obj.class_id = e.class_id;
            obj.size = e.size;
            obj.address = e.address;
            obj.category = static_cast<ObjectCategory>(e.category);
            obj.name = getString(e.name_offset);
            obj.is_pinned = e.is_pinned != 0;
            obj.is_large = e.is_large != 0;
            objects[i] = obj;
            objectRefsInfos.push_back({e.refs_offset, e.refs_count});
        }
    }

    // Read refs and populate objects.refs
    if (header.refs_count > 0) {
        std::vector<uint64_t> flatRefs(header.refs_count);
        file.seekg(static_cast<std::streamoff>(header.refs_offset));
        file.read(reinterpret_cast<char*>(flatRefs.data()),
            static_cast<std::streamsize>(header.refs_count * sizeof(uint64_t)));
        if (static_cast<uint64_t>(file.gcount()) != header.refs_count * sizeof(uint64_t)) {
            LOG_ERROR("Cache file corrupt: refs section truncated: {}", dbPath);
            return false;
        }
        for (size_t i = 0; i < objects.size(); ++i) {
            const auto& info = objectRefsInfos[i];
            if (info.refs_count <= 0) {
                continue;
            }
            if (info.refs_offset > flatRefs.size() ||
                info.refs_count > flatRefs.size() - info.refs_offset) {
                LOG_ERROR("Cache file corrupt: refs offset/count out of bounds");
                return false;
            }
            objects[i].refs.assign(
                flatRefs.begin() + info.refs_offset,
                flatRefs.begin() + info.refs_offset + info.refs_count);
        }
    }

    // Read gc roots
    gcRoots.resize(header.gcroots_count);
    if (header.gcroots_count > 0) {
        file.seekg(static_cast<std::streamoff>(header.gcroots_offset));
        for (uint64_t i = 0; i < header.gcroots_count; ++i) {
            GcRootEntry e;
            file.read(reinterpret_cast<char*>(&e), sizeof(e));
            if (file.gcount() != sizeof(e)) {
                LOG_ERROR("Cache file corrupt: gc root entry {} truncated: {}", i, dbPath);
                return false;
            }
            GcRoot root;
            root.type = static_cast<RootType>(e.type);
            root.object_id = e.object_id;
            root.thread_idx = e.thread_idx;
            root.frame_idx = e.frame_idx;
            gcRoots[i] = root;
        }
    }

    // Read dominance nodes
    dominanceNodes.resize(header.dominance_count);
    if (header.dominance_count > 0) {
        file.seekg(static_cast<std::streamoff>(header.dominance_offset));
        for (uint64_t i = 0; i < header.dominance_count; ++i) {
            DominanceEntry e;
            file.read(reinterpret_cast<char*>(&e), sizeof(e));
            if (file.gcount() != sizeof(e)) {
                LOG_ERROR("Cache file corrupt: dominance entry {} truncated: {}", i, dbPath);
                return false;
            }
            DominanceNode node;
            node.object_id = e.object_id;
            node.parent_id = e.parent_id;
            node.retained_size = e.retained_size;
            node.shallow_size = e.shallow_size;
            node.depth = e.depth;
            dominanceNodes[i] = node;
            nodeChildrenInfos.push_back({e.children_offset, e.children_count});
        }
    }

    // Read children and populate dominanceNodes.children
    if (header.children_count > 0) {
        std::vector<uint64_t> flatChildren(header.children_count);
        file.seekg(static_cast<std::streamoff>(header.children_offset));
        file.read(reinterpret_cast<char*>(flatChildren.data()),
            static_cast<std::streamsize>(header.children_count * sizeof(uint64_t)));
        if (static_cast<uint64_t>(file.gcount()) != header.children_count * sizeof(uint64_t)) {
            LOG_ERROR("Cache file corrupt: children section truncated: {}", dbPath);
            return false;
        }
        for (size_t i = 0; i < dominanceNodes.size(); ++i) {
            const auto& info = nodeChildrenInfos[i];
            if (info.children_count <= 0) {
                continue;
            }
            if (info.children_offset > flatChildren.size() ||
                info.children_count > flatChildren.size() - info.children_offset) {
                LOG_ERROR("Cache file corrupt: children offset/count out of bounds");
                return false;
            }
            dominanceNodes[i].children.assign(
                flatChildren.begin() + info.children_offset,
                flatChildren.begin() + info.children_offset + info.children_count);
        }
    }

    LOG_DEBUG("Binary cache loaded: {} (objects={}, refs={}, children={})",
        dbPath, objects.size(), header.refs_count, header.children_count);
    outSnapshot = snapshot;
    outClasses = std::move(classes);
    outObjects = std::move(objects);
    outGcRoots = std::move(gcRoots);
    outDominanceNodes = std::move(dominanceNodes);
    outStringTable = std::move(stringTable);
    return true;
}

} // namespace cjprof

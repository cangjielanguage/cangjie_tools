// Copyright (c) Huawei Technologies Co., Ltd. 2025-2026. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0 
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include <fstream>
#include <sstream>
#include <algorithm>
#include <functional>
#include <queue>
#include <iostream>
#include <atomic>
#include <chrono>
#include <cinttypes>
#include <iomanip>
#include <numeric>
#include <limits>
#include <stdexcept>
#include "Analyzer/HeapAnalyzer.h"
#include "Analyzer/Logger.h"

static std::vector<std::pair<std::string, uint64_t>> g_phaseBreakdown;

static std::string GetStringSafe(const std::map<Hprof::ID, std::string>& strings, Hprof::ID id)
{
    auto it = strings.find(id);
    return it != strings.end() ? it->second : "";
}

static void AddPhase(const std::string& name, uint64_t ms)
{
    g_phaseBreakdown.emplace_back(name, ms);
}

class HeapSinkParserV1 : public HprofParserV1 {
public:
    HeapSinkParserV1(HprofData& data, HeapAnalyzer& analyzer)
        : HprofParserV1(data), m_analyzer(analyzer) {}

    bool HasGraphSink() const override { return true; }

    void ParseHeapDumpPrimitiveArrayDump(bool verbose, ObjectCategory category) override
    {
        SinkPrimitiveArrayDump(*this, m_analyzer, verbose, category);
    }

    void ParseHeapDumpInstanceDump(bool verbose, ObjectCategory category) override;

    void ParseHeapDumpObjectArrayDump(bool verbose, ObjectCategory category) override;

    void ParseHeapDumpStructArrayDump(bool verbose, ObjectCategory category) override;

private:
    HeapAnalyzer& m_analyzer;
};

class HeapSinkParserV2 : public HprofParserV2 {
public:
    HeapSinkParserV2(HprofData& data, HeapAnalyzer& analyzer)
        : HprofParserV2(data), m_analyzer(analyzer) {}

    bool HasGraphSink() const override { return true; }

    void ParseHeapDumpPrimitiveArrayDump(bool verbose, ObjectCategory category) override
    {
        SinkPrimitiveArrayDump(*this, m_analyzer, verbose, category);
    }

    void ParseHeapDumpInstanceDump(bool verbose, ObjectCategory category) override;

    void ParseHeapDumpObjectArrayDump(bool verbose, ObjectCategory category) override;

    void ParseHeapDumpStructArrayDump(bool verbose, ObjectCategory category) override;

private:
    HeapAnalyzer& m_analyzer;
};

void SinkPrimitiveArrayDump(HprofParserBase& parser, HeapAnalyzer& an, bool verbose, ObjectCategory category)
{
    size_t startPos = parser.GetCurPos() - sizeof(HprofParserBase::u1);
    HprofParserBase::ID id = parser.ReadId();

    auto numRec = parser.ReadAs<HprofParserBase::u4>();
    if (numRec == nullptr) {
        return;
    }
    uint32_t idx = an.GetOrCreateIndex(id);
    an.m_objKind[idx] |= HeapAnalyzer::kKindArray;
    an.m_arrayLens[idx] = HprofParserBase::SwapEndian(*numRec);
    parser.SetCurPos(parser.GetCurPos() + sizeof(HprofParserBase::u4));

    auto typeRec = parser.ReadAs<HprofParserBase::u1>();
    if (typeRec == nullptr) {
        return;
    }
    an.m_elemTypes[idx] = *typeRec;
    parser.SetCurPos(parser.GetCurPos() + sizeof(HprofParserBase::u1));

    an.m_categories[idx] = static_cast<uint8_t>(
        category == ObjectCategory::INSTANCE_OBJECT ? ObjectCategory::PRIMITIVE_ARRAY : category);
    if (verbose) {
        printf("[PRIMITIVE ARRAY DUMP@0x%zx] id = 0x%" PRIx64 ", num = %u, type = %u\n",
            startPos, id, an.m_arrayLens[idx], an.m_elemTypes[idx]);
    }
}

void HeapSinkParserV2::ParseHeapDumpInstanceDump(bool verbose, ObjectCategory category)
{
    size_t startPos = m_curPos;
    ID id = ReadId();
    u4 cls = ReadAndSwap<u4>();
    u4 num = ReadAndSwap<u4>();

    uint32_t idx = m_analyzer.GetOrCreateIndex(id);
    m_analyzer.m_objKind[idx] |= HeapAnalyzer::kKindInstance;
    m_analyzer.m_clsIds[idx] = cls;
    m_analyzer.m_categories[idx] = static_cast<uint8_t>(category);

    if (verbose) {
        printf("[INSTANCE DUMP@0x%zx] id = 0x%" PRIx64 ", class = 0x%x, value = [", startPos, id, cls);
    }
    if (CountFitsInRemaining(num, m_dataRef.idSize)) {
        for (size_t i = 0; i < num; i++) {
            ID field = ReadId();
            if (verbose) {
                printf("0x%" PRIx64 "%s", field, i < num - 1 ? ", " : "");
            }
            if (field != 0) {
                m_analyzer.m_edgePairs.emplace_back(idx, m_analyzer.GetOrCreateIndex(field));
            }
        }
    }
    if (verbose) {
        printf("]\n");
    }
}

void HeapSinkParserV2::ParseHeapDumpObjectArrayDump(bool verbose, ObjectCategory category)
{
    size_t startPos = m_curPos;
    ID id = ReadId();
    u4 num = ReadAndSwap<u4>();
    u4 cls = ReadAndSwap<u4>();

    uint32_t idx = m_analyzer.GetOrCreateIndex(id);
    m_analyzer.m_objKind[idx] |= HeapAnalyzer::kKindArray;
    m_analyzer.m_arrClsIds[idx] = cls;
    m_analyzer.m_arrayLens[idx] = num;
    m_analyzer.m_elemTypes[idx] = static_cast<uint8_t>(BasicType::OBJECT);
    m_analyzer.m_categories[idx] = static_cast<uint8_t>(
        category == ObjectCategory::INSTANCE_OBJECT ? ObjectCategory::OBJECT_ARRAY : category);

    if (verbose) {
        printf("[OBJECT ARRAY DUMP@0x%zx] id = 0x%" PRIx64 ", class = 0x%x, elements = [", startPos, id, cls);
    }
    if (CountFitsInRemaining(num, m_dataRef.idSize)) {
        for (size_t i = 0; i < num; i++) {
            ID element = ReadId();
            if (verbose) {
                printf("0x%" PRIx64 "%s", element, i < num - 1 ? ", " : "");
            }
            if (element != 0) {
                m_analyzer.m_edgePairs.emplace_back(idx, m_analyzer.GetOrCreateIndex(element));
            }
        }
    }
    if (verbose) {
        printf("]\n");
    }
}

void HeapSinkParserV2::ParseHeapDumpStructArrayDump(bool verbose, ObjectCategory category)
{
    size_t startPos = m_curPos;
    ID id = ReadId();
    m_dataRef.componentNums[id] = ReadAndSwap<u4>();
    u4 num = ReadAndSwap<u4>();
    u4 cls = ReadAndSwap<u4>();

    uint32_t idx = m_analyzer.GetOrCreateIndex(id);
    m_analyzer.m_objKind[idx] |= HeapAnalyzer::kKindArray;
    m_analyzer.m_arrClsIds[idx] = cls;
    m_analyzer.m_arrayLens[idx] = num;
    m_analyzer.m_elemTypes[idx] = static_cast<uint8_t>(BasicType::OBJECT);
    m_analyzer.m_categories[idx] = static_cast<uint8_t>(
        category == ObjectCategory::INSTANCE_OBJECT ? ObjectCategory::STRUCT_ARRAY : category);

    if (verbose) {
        printf("[STRUCT ARRAY DUMP@0x%zx] id = 0x%" PRIx64 ", class = 0x%x, elements = [", startPos, id, cls);
    }
    if (CountFitsInRemaining(num, m_dataRef.idSize)) {
        for (size_t i = 0; i < num; i++) {
            ID element = ReadId();
            if (verbose) {
                printf("0x%" PRIx64 "%s", element, i < num - 1 ? ", " : "");
            }
            if (element != 0) {
                m_analyzer.m_edgePairs.emplace_back(idx, m_analyzer.GetOrCreateIndex(element));
            }
        }
    }
    if (verbose) {
        printf("]\n");
    }
}

void HeapSinkParserV1::ParseHeapDumpInstanceDump(bool verbose, ObjectCategory category)
{
    size_t startPos = m_curPos;
    u8 id = ReadAndSwap<u8>();
    u8 cls = ReadAndSwap<u8>();
    u4 num = ReadAndSwap<u4>();
    if (!CountFitsInRemaining(num, sizeof(u8))) {
        return;
    }
    uint32_t idx = m_analyzer.GetOrCreateIndex(id);
    m_analyzer.m_objKind[idx] |= HeapAnalyzer::kKindInstance;
    m_analyzer.m_clsIds[idx] = cls;
    m_analyzer.m_categories[idx] = static_cast<uint8_t>(category);

    if (verbose) {
        printf("[INSTANCE DUMP@0x%zx] id = 0x%" PRIx64 ", class = 0x%" PRIx64 ", value = [", startPos, id, cls);
    }
    for (size_t i = 0; i < num; i++) {
        ID field = ReadAndSwap<u8>();
        if (verbose) {
            printf("0x%" PRIx64 "%s", field, i < num - 1 ? ", " : "");
        }
        if (field != 0) {
            m_analyzer.m_edgePairs.emplace_back(idx, m_analyzer.GetOrCreateIndex(field));
        }
    }
    if (verbose) {
        printf("]\n");
    }
}

void HeapSinkParserV1::ParseHeapDumpObjectArrayDump(bool verbose, ObjectCategory category)
{
    size_t startPos = m_curPos;
    u8 id = ReadAndSwap<u8>();
    u4 num = ReadAndSwap<u4>();
    u8 cls = ReadAndSwap<u8>();

    uint32_t idx = m_analyzer.GetOrCreateIndex(id);
    m_analyzer.m_objKind[idx] |= HeapAnalyzer::kKindArray;
    m_analyzer.m_arrClsIds[idx] = cls;
    m_analyzer.m_arrayLens[idx] = num;
    m_analyzer.m_elemTypes[idx] = static_cast<uint8_t>(BasicType::OBJECT);
    m_analyzer.m_categories[idx] = static_cast<uint8_t>(
        category == ObjectCategory::INSTANCE_OBJECT ? ObjectCategory::OBJECT_ARRAY : category);

    if (verbose) {
        printf("[OBJECT ARRAY DUMP@0x%zx] id = 0x%" PRIx64 ", class = 0x%" PRIx64 ", elements = [", startPos, id, cls);
    }
    if (CountFitsInRemaining(num, sizeof(u8))) {
        for (size_t i = 0; i < num; i++) {
            ID element = ReadAndSwap<u8>();
            if (verbose) {
                printf("0x%" PRIx64 "%s", element, i < num - 1 ? ", " : "");
            }
            if (element != 0) {
                m_analyzer.m_edgePairs.emplace_back(idx, m_analyzer.GetOrCreateIndex(element));
            }
        }
    }
    if (verbose) {
        printf("]\n");
    }
}

void HeapSinkParserV1::ParseHeapDumpStructArrayDump(bool verbose, ObjectCategory category)
{
    size_t startPos = m_curPos;
    u8 id = ReadAndSwap<u8>();
    m_dataRef.componentNums[id] = ReadAndSwap<u4>();
    u4 num = ReadAndSwap<u4>();
    u8 cls = ReadAndSwap<u8>();

    uint32_t idx = m_analyzer.GetOrCreateIndex(id);
    m_analyzer.m_objKind[idx] |= HeapAnalyzer::kKindArray;
    m_analyzer.m_arrClsIds[idx] = cls;
    m_analyzer.m_arrayLens[idx] = num;
    m_analyzer.m_elemTypes[idx] = static_cast<uint8_t>(BasicType::OBJECT);
    m_analyzer.m_categories[idx] = static_cast<uint8_t>(
        category == ObjectCategory::INSTANCE_OBJECT ? ObjectCategory::STRUCT_ARRAY : category);

    if (verbose) {
        printf("[STRUCT ARRAY DUMP@0x%zx] id = 0x%" PRIx64 ", class = 0x%" PRIx64 ", elements = [", startPos, id, cls);
    }
    if (CountFitsInRemaining(num, sizeof(u8))) {
        for (size_t i = 0; i < num; i++) {
            ID element = ReadAndSwap<u8>();
            if (verbose) {
                printf("0x%" PRIx64 "%s", element, i < num - 1 ? ", " : "");
            }
            if (element != 0) {
                m_analyzer.m_edgePairs.emplace_back(idx, m_analyzer.GetOrCreateIndex(element));
            }
        }
    }
    if (verbose) {
        printf("]\n");
    }
}

static void PrintPhaseBreakdown(uint64_t totalMs)
{
    LOG_INFO("[perf] ============================================");
    LOG_INFO("[perf] Phase Breakdown:");
    uint64_t sum = 0;
    for (const auto& p : g_phaseBreakdown) {
        std::ostringstream oss;
        oss << "[perf]   " << std::setw(40) << std::right << p.first << ": " << std::setw(10) << std::right << p.second << " ms";
        LOG_INFO("{}", oss.str());
        sum += p.second;
    }
    {
        std::ostringstream oss;
        oss << "[perf]   " << std::setw(40) << std::right << "SUM" << ": " << std::setw(10) << std::right << sum << " ms";
        LOG_INFO("{}", oss.str());
    }
    {
        std::ostringstream oss;
        oss << "[perf]   " << std::setw(40) << std::right << "TOTAL" << ": " << std::setw(10) << std::right << totalMs << " ms";
        LOG_INFO("{}", oss.str());
    }
    if (totalMs > sum) {
        std::ostringstream oss;
        oss << "[perf]   " << std::setw(40) << std::right << "UNACCOUNTED" << ": " << std::setw(10) << std::right << (totalMs - sum) << " ms";
        LOG_INFO("{}", oss.str());
    }
    LOG_INFO("[perf] ============================================");
    g_phaseBreakdown.clear();
}

bool HeapAnalyzer::SetData(const std::string &file)
{
    auto t0 = std::chrono::steady_clock::now();

    cjprof::SourceFingerprint fpBefore = {};
    cjprof::SourceFingerprint fpAfter = {};
    bool fpBeforeValid = cjprof::DatabaseCache::GetSourceFingerprint(file, fpBefore);

    std::ifstream ifs(file, std::ifstream::binary);
    if (ifs.fail()) {
        fprintf(stderr, "error: Open file '%s' failed.\n", file.c_str());
        return false;
    }

    ifs.seekg(0, ifs.end);
    auto size = ifs.tellg();
    if (!ifs || size < 0 ||
        static_cast<uintmax_t>(size) > static_cast<uintmax_t>(std::numeric_limits<std::streamsize>::max()) ||
        static_cast<uintmax_t>(size) > std::vector<char>().max_size()) {
        fprintf(stderr, "error: Cannot determine a supported file size for '%s'.\n", file.c_str());
        return false;
    }
    ifs.seekg(0, ifs.beg);
    if (!ifs) {
        fprintf(stderr, "error: Cannot seek input file '%s'.\n", file.c_str());
        return false;
    }

    size_t buf_size = static_cast<size_t>(size);
    try {
        std::vector<char> buf(buf_size);
        ifs.read(buf.data(), buf_size);
        std::streamsize bytesRead = ifs.gcount();
        if (ifs.bad() || bytesRead != static_cast<std::streamsize>(buf_size)) {
            fprintf(stderr, "error: Cannot read complete input file '%s'.\n", file.c_str());
            return false;
        }
        bool fpAfterValid = cjprof::DatabaseCache::GetSourceFingerprint(file, fpAfter);

        m_data = buf.empty() ? std::string() : std::string(buf.data(), static_cast<size_t>(bytesRead));
        m_fileSize = static_cast<uint64_t>(bytesRead);
        m_filePath = file;
        m_sourceFp = fpBefore;
        m_sourceFpValid = fpBeforeValid && fpAfterValid && fpBefore == fpAfter &&
            (bytesRead == static_cast<std::streamsize>(buf_size));
    } catch (const std::bad_alloc &) {
        fprintf(stderr, "error: Not enough memory to read '%s'.\n", file.c_str());
        return false;
    } catch (const std::length_error &) {
        fprintf(stderr, "error: Input file '%s' is too large.\n", file.c_str());
        return false;
    }

    auto t1 = std::chrono::steady_clock::now();
    auto setDataMs = std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count();
    LOG_INFO("[perf] SetData (file read): {} ms", setDataMs);
    AddPhase("SetData(file read)", setDataMs);
    return true;
}

bool HeapAnalyzer::Analyze(bool verbose)
{
    if (m_analyzed) {
        fprintf(stderr, "error: HeapAnalyzer cannot analyze a second snapshot.\n");
        return false;
    }
    m_analyzed = true;
    auto t0 = std::chrono::steady_clock::now();
    if (!m_dumpReport) {
        m_emptyNameId = InternName("");
        m_hprof.SetParserFactory([this](HprofData& data, bool isV2) {
            if (isV2) {
                return std::unique_ptr<HprofParserBase>(std::make_unique<HeapSinkParserV2>(data, *this));
            }
            return std::unique_ptr<HprofParserBase>(std::make_unique<HeapSinkParserV1>(data, *this));
        });
    }
    if (!m_hprof.Parse(m_data, verbose)) {
        return false;
    }
    std::string().swap(m_data);
    auto t1 = std::chrono::steady_clock::now();
    if (!m_dumpReport) {
        AnalyzeObject();
    }
    auto t2 = std::chrono::steady_clock::now();
    if (!m_dumpReport) {
        AnalyzeThread();
        FilterPlaceholderObjects();
        std::vector<uint32_t>().swap(m_indexVals);
        m_indexMask = 0;
        m_indexCount = 0;
        std::unordered_map<std::string, uint32_t>().swap(m_nameIntern);
    }
    auto t3 = std::chrono::steady_clock::now();

    auto parseMs = std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count();
    auto analyzeObjMs = std::chrono::duration_cast<std::chrono::milliseconds>(t2 - t1).count();
    auto analyzeThreadMs = std::chrono::duration_cast<std::chrono::milliseconds>(t3 - t2).count();
    LOG_INFO("[perf] Hprof::Parse: {} ms", parseMs);
    LOG_INFO("[perf] AnalyzeObject: {} ms", analyzeObjMs);
    LOG_INFO("[perf] AnalyzeThread: {} ms", analyzeThreadMs);
    AddPhase("Hprof::Parse", parseMs);
    // AnalyzeObject breakdown is added by its internal sub-phases (ResolveInstances + ResolveArrays + ...)
    AddPhase("AnalyzeThread", analyzeThreadMs);
    return true;
}

void HeapAnalyzer::ReleaseParseTables()
{
    m_hprof.ReleaseHeapTables();
    std::vector<uint64_t>().swap(m_clsIds);
    std::vector<uint64_t>().swap(m_arrClsIds);
    std::vector<uint8_t>().swap(m_elemTypes);
}

void HeapAnalyzer::ReleaseSnapshotMetadata()
{
    std::vector<uint8_t>().swap(m_objKind);
    std::vector<uint32_t>().swap(m_arrayLens);
}

void HeapAnalyzer::ShowThread()
{
    auto t0 = std::chrono::steady_clock::now();
    printf("Object/Stack Frame                                                            "
        "Shallow Heap   Retained Heap\n");
    printf("============================================================================  "
        "=============  =============\n");
    for (auto thread : m_threads) {
        printf("%s\n", thread.name.c_str());
        for (auto frame : thread.frames) {
            if (frame.fileName.empty()) {
                printf("  at %s\n", frame.name.c_str());
            } else {
                printf("  at %s (%s:%d)\n", frame.name.c_str(), frame.fileName.c_str(), frame.line);
            }
            for (auto local : frame.locals) {
                std::stringstream ss;
                ss << m_names[local.nameId] << " @ 0x" << std::hex << local.id;
                printf("    <local> %-64s  %13llu  %13llu\n", ss.str().c_str(),
                    static_cast<unsigned long long>(local.size),
                    static_cast<unsigned long long>(local.retainedSize));
            }
        }
    }
    printf("\n");
    auto t1 = std::chrono::steady_clock::now();
    auto showThreadMs = std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count();
    LOG_INFO("[perf] ShowThread: {} ms", showThreadMs);
    AddPhase("ShowThread", showThreadMs);
}

void HeapAnalyzer::ShowObject()
{
    auto t0 = std::chrono::steady_clock::now();
    struct ObjectInfo {
        unsigned count = 0;
        uint64_t size = 0;
        uint64_t retainedSize = 0;
    };
    const size_t n = m_ids.size();
    std::vector<uint32_t> stamp(n, 0);
    uint32_t curStamp = 0;
    auto selfRefChecker = [&](uint32_t i) {
        curStamp++;
        uint32_t cur = i;
        while ((m_inOffsets[cur + 1] - m_inOffsets[cur] == 1) && (stamp[cur] != curStamp)) {
            stamp[cur] = curStamp;
            cur = m_inEdges[m_inOffsets[cur]];
            if (m_nameIds[cur] == m_nameIds[i]) {
                return true;
            }
        }

        return false;
    };
    std::vector<ObjectInfo> objInfos(m_names.size());
    for (uint32_t i = 0; i < n; ++i) {
        uint32_t nid = m_nameIds[i];
        objInfos[nid].count++;
        objInfos[nid].size += m_sizes[i];
        if (!selfRefChecker(i) || (objInfos[nid].retainedSize == 0)) {
            objInfos[nid].retainedSize += m_retainedSizes.empty() ? 0 : m_retainedSizes[i];
        }
    }

    std::vector<std::pair<std::string, ObjectInfo>> sortedObjInfos;
    sortedObjInfos.reserve(m_names.size());
    for (uint32_t nid = 0; nid < m_names.size(); ++nid) {
        sortedObjInfos.emplace_back(m_names[nid], objInfos[nid]);
    }
    auto comp = [](const std::pair<std::string, ObjectInfo> &a, const std::pair<std::string, ObjectInfo> &b) {
        return a.second.retainedSize == b.second.retainedSize ?
            a.second.size == b.second.size ? a.first < b.first : a.second.size > b.second.size : a.second.retainedSize > b.second.retainedSize;
    };
    std::sort(sortedObjInfos.begin(), sortedObjInfos.end(), comp);

    printf("Object Type                                                       "
        "Objects        Shallow Heap   Retained Heap\n");
    printf("================================================================  "
        "=============  =============  =============\n");
    for (auto obj : sortedObjInfos) {
        if (obj.first.empty()) {
            /* not in heap, skip */
            continue;
        }

        printf("%-64s  %13u  %13llu  %13llu\n", obj.first.c_str(), obj.second.count,
            static_cast<unsigned long long>(obj.second.size),
            static_cast<unsigned long long>(obj.second.retainedSize));
    }
    printf("\n");
    auto t1 = std::chrono::steady_clock::now();
    auto showObjectMs = std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count();
    LOG_INFO("[perf] ShowObject: {} ms", showObjectMs);
    AddPhase("ShowObject", showObjectMs);
}

void HeapAnalyzer::ShowReference(const std::string &objNameList, int maxDepth, bool incoming)
{
    auto t0 = std::chrono::steady_clock::now();
    std::string str = objNameList;
    std::unordered_set<std::string> objNames;
    /* Separate names by ';'. */
    auto pos = str.find(';');
    while (pos != std::string::npos) {
        objNames.emplace(str.substr(0, pos));
        str = str.substr(pos + 1);
        pos = str.find(';');
    }

    if (!str.empty()) {
        objNames.emplace(str);
    }

    if (!objNames.empty()) {
        std::unordered_set<std::string> matchedNames;
        for (uint32_t i = 0; i < m_ids.size(); ++i) {
            const std::string &name = m_names[m_nameIds[i]];
            if (objNames.count(name) != 0) {
                matchedNames.insert(name);
            }
        }
        for (const auto& name : objNames) {
            if (matchedNames.find(name) == matchedNames.end()) {
                printf("No objects found matching: %s\n", name.c_str());
            }
        }
    }

    const auto& locals = m_hprof.GetLocalsRoots();
    const auto& globals = m_hprof.GetGlobalsRoots();
    const auto& unknown = m_hprof.GetUnknownRoots();

    printf("Objects with %s references:\n", incoming ? "incoming" : "outgoing");
    printf("Object Type                                                       Shallow Heap   Retained Heap\n");
    printf("================================================================  =============  =============\n");

    std::vector<uint8_t> marked(m_ids.size(), 0);
    std::function<void(uint32_t, int)> showOneRef =
    [&](uint32_t i, int depth) {
        if (m_nameIds[i] == m_emptyNameId) {
            /* not in heap, skip */
            return;
        }

        std::stringstream ss;
        ss << m_names[m_nameIds[i]] << " @ 0x" << std::hex << m_ids[i];
        if (locals.find(m_ids[i]) != locals.end()) {
            ss << " [ROOT LOCAL]";
        } else if (globals.find(m_ids[i]) != globals.end()) {
            ss << " [ROOT GLOBAL]";
        } else if (unknown.find(m_ids[i]) != unknown.end()) {
            ss << " [ROOT UNKNOWN]";
        }
        /* Reserve 64 characters for the object type name, indent by 2 spaces each depth. */
        printf("%*s%-*s  %13llu  %13llu\n", depth * 2, "", 64 - depth * 2, ss.str().c_str(),
            (unsigned long long)m_sizes[i],
            (unsigned long long)(m_retainedSizes.empty() ? 0 : m_retainedSizes[i]));

        const std::vector<uint32_t> &edges = incoming ? m_inEdges : m_outEdges;
        const std::vector<uint32_t> &offsets = incoming ? m_inOffsets : m_outOffsets;
        uint32_t degree = offsets[i + 1] - offsets[i];
        if (degree != 0 && ((depth >= maxDepth) || (marked[i] != 0))) {
            /* The maximum depth is exceeded, or cyclic reference is found, omitted, and indent by 2 spaces. */
            printf("%*s...\n", (depth + 1) * 2, "");
            return;
        }

        marked[i] = 1;
        for (uint32_t k = offsets[i]; k < offsets[i + 1]; ++k) {
            showOneRef(edges[k], depth + 1);
        }
        marked[i] = 0;
    };

    for (uint32_t i = 0; i < m_ids.size(); ++i) {
        /* An empty objNames indicates that all names needs to be displayed. */
        if ((objNames.count(m_names[m_nameIds[i]]) != 0) || objNames.empty()) {
            showOneRef(i, 0);
        }
    }

    printf("\n");
    auto t1 = std::chrono::steady_clock::now();
    auto showRefMs = std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count();
    LOG_INFO("[perf] ShowReference: {} ms", showRefMs);
    AddPhase("ShowReference", showRefMs);
}

void HeapAnalyzer::FilterPlaceholderObjects()
{
    std::vector<uint32_t> newPos(m_ids.size(), kNoIndex);
    uint32_t next = 0;
    for (uint32_t i = 0; i < newPos.size(); ++i) {
        if (m_nameIds[i] != m_emptyNameId) {
            newPos[i] = next++;
        }
    }
    if (next == static_cast<uint32_t>(newPos.size())) {
        return;
    }
    CompactObjects(newPos);
}

void HeapAnalyzer::AnalyzeObject()
{
    auto t0 = std::chrono::steady_clock::now();
    ResolveInstances();
    auto t1 = std::chrono::steady_clock::now();
    ResolveArrays();
    auto t2 = std::chrono::steady_clock::now();

    if (!m_deferHeapTablesRelease) {
        ReleaseParseTables();
    } else {
        std::vector<uint64_t>().swap(m_clsIds);
        std::vector<uint64_t>().swap(m_arrClsIds);
        std::vector<uint8_t>().swap(m_elemTypes);
    }
    auto t2r = std::chrono::steady_clock::now();

    if (!m_skipRetainedPropagation) {
        PropagateRetainedSizes();
    }
    auto t3 = std::chrono::steady_clock::now();

    SortObjects();
    auto t4 = std::chrono::steady_clock::now();

    auto resolveInstMs = std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count();
    auto resolveArrMs = std::chrono::duration_cast<std::chrono::milliseconds>(t2 - t1).count();
    auto releaseMs = std::chrono::duration_cast<std::chrono::milliseconds>(t2r - t2).count();
    auto retainedSizeMs = std::chrono::duration_cast<std::chrono::milliseconds>(t3 - t2r).count();
    auto sortMs = std::chrono::duration_cast<std::chrono::milliseconds>(t4 - t3).count();
    LOG_INFO("[perf]   ResolveInstances: {} ms", resolveInstMs);
    LOG_INFO("[perf]   ResolveArrays: {} ms", resolveArrMs);
    LOG_INFO("[perf]   ReleaseParseTables: {} ms", releaseMs);
    LOG_INFO("[perf]   RetainedSize propagation: {} ms", retainedSizeMs);
    LOG_INFO("[perf]   Sort objects: {} ms", sortMs);
    AddPhase("ResolveInstances", resolveInstMs);
    AddPhase("ResolveArrays", resolveArrMs);
    AddPhase("ReleaseParseTables", releaseMs);
    AddPhase("RetainedSize propagation", retainedSizeMs);
    AddPhase("Sort objects", sortMs);
}

// std.core:func => std.core::func
static std::string ReplaceTypeName(const std::string &mangled)
{
    std::string demangled = mangled;
    size_t pos = demangled.find(':');
    while (pos != std::string::npos) {
        if (pos + 1 == demangled.size() || demangled[pos + 1] != ':') {
            demangled.replace(pos, 1, "::");
        }
        pos = demangled.find(':', pos + 2);
    }
    return demangled;
}

static const std::unordered_map<Hprof::BasicType, std::string> kPrimitiveArrayNames = {
    { Hprof::BasicType::BOOLEAN, "RawArray<Byte>[]" },
    { Hprof::BasicType::SHORT,   "RawArray<Harf>[]" },
    { Hprof::BasicType::INT,     "RawArray<Word>[]" },
    { Hprof::BasicType::LONG,    "RawArray<DWord>[]" }
};

void HeapAnalyzer::ResolveInstances()
{
    const auto& strings = m_hprof.GetStrings();
    const auto& classes = m_hprof.GetClasses();
    const uint32_t n = static_cast<uint32_t>(m_ids.size());
    for (uint32_t idx = 0; idx < n; ++idx) {
        if ((m_objKind[idx] & kKindInstance) == 0) {
            continue;
        }
        auto cls = classes.at(m_clsIds[idx]);
        m_nameIds[idx] = InternName(ReplaceTypeName(GetStringSafe(strings, cls.name)));
        uint64_t size = Align(cls.size);
        m_sizes[idx] = size;
    }
}

void HeapAnalyzer::ResolveArrays()
{
    const auto& strings = m_hprof.GetStrings();
    const auto& classes = m_hprof.GetClasses();
    const auto& componentNums = m_hprof.GetComponentNums();
    const uint32_t n = static_cast<uint32_t>(m_ids.size());
    for (uint32_t idx = 0; idx < n; ++idx) {
        if ((m_objKind[idx] & kKindArray) == 0) {
            continue;
        }
        Hprof::BasicType type = static_cast<Hprof::BasicType>(m_elemTypes[idx]);
        uint64_t size = Hprof::Array{}.GetFixedSize();
        if (type != Hprof::BasicType::OBJECT) {
            auto nameIt = kPrimitiveArrayNames.find(type);
            if (nameIt != kPrimitiveArrayNames.end()) {
                m_nameIds[idx] = InternName(nameIt->second);
            }
            // 2, 4 and 8 are the element widths in bytes for SHORT, INT and LONG respectively.
            size += Align(uint64_t(type == Hprof::BasicType::BOOLEAN ? 1 :
                type == Hprof::BasicType::SHORT ? 2 :
                type == Hprof::BasicType::INT ? 4 :
                type == Hprof::BasicType::LONG ? 8 : 0) * m_arrayLens[idx]);
            m_sizes[idx] = size;
            continue;
        }

        auto cls = classes.at(m_arrClsIds[idx]);
        m_nameIds[idx] = InternName(ReplaceTypeName(GetStringSafe(strings, cls.name)));
        size += cls.size != 0 ?
            Align(uint64_t(cls.size) * (componentNums.find(m_ids[idx]) != componentNums.end() ?
                componentNums.at(m_ids[idx])
                : m_arrayLens[idx]))
            : sizeof(Hprof::ID) * m_arrayLens[idx];
        m_sizes[idx] = size;
    }
    BuildEdges();
}

void HeapAnalyzer::AnalyzeThread()
{
    const auto& strings = m_hprof.GetStrings();
    auto frames = m_hprof.GetFrames();
    std::map<Hprof::u4, std::vector<Frame>> stackTraces;
    for (auto stackTrace : m_hprof.GetStackTraces()) {
        for (auto frame : stackTrace.second.frames) {
            stackTraces[stackTrace.first].push_back(
                { GetStringSafe(strings, frames[frame].name),
                  GetStringSafe(strings, frames[frame].fileName),
                  int(frames[frame].line)
                }
            );
        }
    }

    std::map<Hprof::u4, Thread> threads;
    for (auto thread : m_hprof.GetThreads()) {
        threads[thread.second.idx] =
            { GetStringSafe(strings, thread.second.name), stackTraces[thread.second.stackTraceIdx] };
    }

    for (auto local : m_hprof.GetLocalsRoots()) {
        auto thread = local.second.thread;
        if (threads.find(thread) == threads.end()) {
            continue;
        }

        auto frame = local.second.frame;
        if (frame < threads[thread].frames.size()) {
            threads[thread].frames[frame].locals.push_back(ResolveLocal(local.first));
        }
    }

    for (auto thread : threads) {
        m_threads.push_back(thread.second);
    }

    /* Sorts threads in lexicographic order by thread name. */
    std::sort(m_threads.begin(), m_threads.end(), [](const Thread &a, const Thread &b) { return a.name < b.name; });
}

uint32_t HeapAnalyzer::InternName(const std::string& name)
{
    auto it = m_nameIntern.find(name);
    if (it != m_nameIntern.end()) {
        return it->second;
    }
    uint32_t nameId = static_cast<uint32_t>(m_names.size());
    m_names.emplace_back(name);
    m_nameIntern.emplace(name, nameId);
    return nameId;
}

void HeapAnalyzer::RehashIndexTable()
{
    std::vector<uint32_t> oldVals(std::move(m_indexVals));
    // 2 doubles the capacity on rehash; 16 is the minimum power-of-two slot count.
    size_t cap = oldVals.size() * 2;
    if (cap < 16) {
        cap = 16;
    }
    m_indexVals.assign(cap, kNoIndex);
    m_indexMask = cap - 1;
    for (size_t i = 0; i < oldVals.size(); ++i) {
        if (oldVals[i] == kNoIndex) {
            continue;
        }
        // 32 discards the low half of the product before masking the slot index.
        size_t pos = static_cast<size_t>((m_ids[oldVals[i]] * 0x9E3779B97F4A7C15ULL) >> 32) & m_indexMask;
        while (m_indexVals[pos] != kNoIndex) {
            pos = (pos + 1) & m_indexMask;
        }
        m_indexVals[pos] = oldVals[i];
    }
}

uint32_t HeapAnalyzer::GetOrCreateIndex(Hprof::ID id)
{
    // 10 is the load-factor denominator and 7 is its numerator: rehash at 70% occupancy.
    if ((m_indexCount + 1) * 10 >= (m_indexMask + 1) * 7) {
        RehashIndexTable();
    }
    size_t pos = static_cast<size_t>((id * 0x9E3779B97F4A7C15ULL) >> 32) & m_indexMask;
    while (m_indexVals[pos] != kNoIndex) {
        if (m_ids[m_indexVals[pos]] == id) {
            return m_indexVals[pos];
        }
        pos = (pos + 1) & m_indexMask;
    }
    uint32_t idx = static_cast<uint32_t>(m_ids.size());
    m_ids.emplace_back(id);
    m_nameIds.emplace_back(m_emptyNameId);
    m_sizes.emplace_back(0);
    m_categories.emplace_back(0);
    m_objKind.emplace_back(0);
    m_clsIds.emplace_back(0);
    m_arrClsIds.emplace_back(0);
    m_arrayLens.emplace_back(0);
    m_elemTypes.emplace_back(0);
    m_indexVals[pos] = idx;
    ++m_indexCount;
    return idx;
}

uint32_t HeapAnalyzer::FindIndex(Hprof::ID id) const
{
    if (m_indexMask == 0) {
        return kNoIndex;
    }
    size_t pos = static_cast<size_t>((id * 0x9E3779B97F4A7C15ULL) >> 32) & m_indexMask;
    while (m_indexVals[pos] != kNoIndex) {
        if (m_ids[m_indexVals[pos]] == id) {
            return m_indexVals[pos];
        }
        pos = (pos + 1) & m_indexMask;
    }
    return kNoIndex;
}

HeapAnalyzer::LocalRef HeapAnalyzer::ResolveLocal(Hprof::ID id)
{
    uint32_t idx = FindIndex(id);
    if (idx == kNoIndex) {
        return LocalRef{id, m_emptyNameId, 0, 0};
    }
    uint64_t retainedSize = m_retainedSizes.empty() ? 0 : m_retainedSizes[idx];
    return LocalRef{id, m_nameIds[idx], m_sizes[idx], retainedSize};
}

void HeapAnalyzer::BuildEdges()
{
    std::sort(m_edgePairs.begin(), m_edgePairs.end());
    m_edgePairs.erase(std::unique(m_edgePairs.begin(), m_edgePairs.end()), m_edgePairs.end());

    const uint32_t n = static_cast<uint32_t>(m_ids.size());
    m_outOffsets.assign(n + 1, 0);
    for (const auto& p : m_edgePairs) {
        ++m_outOffsets[p.first + 1];
    }
    for (uint32_t v = 0; v < n; ++v) {
        m_outOffsets[v + 1] += m_outOffsets[v];
    }
    m_outEdges.assign(m_edgePairs.size(), 0);
    std::vector<uint32_t> cursors(m_outOffsets.begin(), m_outOffsets.end() - 1);
    for (const auto& p : m_edgePairs) {
        m_outEdges[cursors[p.first]++] = p.second;
    }

    m_inOffsets.assign(n + 1, 0);
    for (const auto& p : m_edgePairs) {
        ++m_inOffsets[p.second + 1];
    }
    for (uint32_t v = 0; v < n; ++v) {
        m_inOffsets[v + 1] += m_inOffsets[v];
    }
    m_inEdges.assign(m_edgePairs.size(), 0);
    cursors.assign(m_inOffsets.begin(), m_inOffsets.end() - 1);
    for (const auto& p : m_edgePairs) {
        m_inEdges[cursors[p.second]++] = p.first;
    }

    for (uint32_t i = 0; i < n; ++i) {
        std::sort(m_outEdges.begin() + m_outOffsets[i], m_outEdges.begin() + m_outOffsets[i + 1],
            [&](uint32_t a, uint32_t b) { return m_ids[a] < m_ids[b]; });
        std::sort(m_inEdges.begin() + m_inOffsets[i], m_inEdges.begin() + m_inOffsets[i + 1],
            [&](uint32_t a, uint32_t b) { return m_ids[a] < m_ids[b]; });
    }

    m_edgePairs.clear();
    m_edgePairs.shrink_to_fit();
}

void HeapAnalyzer::PropagateRetainedSizes()
{
    const uint32_t n = static_cast<uint32_t>(m_ids.size());
    const auto& locals = m_hprof.GetLocalsRoots();
    const auto& globals = m_hprof.GetGlobalsRoots();
    const auto& unknown = m_hprof.GetUnknownRoots();
    std::vector<uint32_t> parent(n, kNoIndex);
    for (uint32_t i = 0; i < n; ++i) {
        const auto id = m_ids[i];
        // A GC root remains reachable independently of its heap referrer.
        if (m_inOffsets[i + 1] - m_inOffsets[i] == 1 &&
            locals.find(id) == locals.end() && globals.count(id) == 0 && unknown.count(id) == 0) {
            parent[i] = m_inEdges[m_inOffsets[i]];
        }
    }

    // State values: 0 is unvisited, 1 is on the current path, and 2 is fully processed.
    std::vector<uint8_t> state(n, 0);
    std::vector<uint32_t> path;
    for (uint32_t s = 0; s < n; ++s) {
        if (state[s] != 0) {
            continue;
        }
        path.clear();
        uint32_t v = s;
        while (v != kNoIndex && state[v] == 0) {
            state[v] = 1;
            path.push_back(v);
            v = parent[v];
        }
        if (v != kNoIndex && state[v] == 1) {
            size_t pos = 0;
            while (path[pos] != v) {
                ++pos;
            }
            for (size_t k = pos; k < path.size(); ++k) {
                parent[path[k]] = kNoIndex;
            }
        }
        for (uint32_t u : path) {
            state[u] = 2;
        }
    }

    std::vector<uint64_t> sum(n);
    for (uint32_t i = 0; i < n; ++i) {
        sum[i] = m_sizes[i];
    }
    std::vector<uint32_t> pending(n, 0);
    for (uint32_t i = 0; i < n; ++i) {
        if (parent[i] != kNoIndex) {
            ++pending[parent[i]];
        }
    }
    std::vector<uint32_t> stack;
    for (uint32_t i = 0; i < n; ++i) {
        if (pending[i] == 0) {
            stack.push_back(i);
        }
    }
    while (!stack.empty()) {
        uint32_t u = stack.back();
        stack.pop_back();
        uint32_t p = parent[u];
        if (p == kNoIndex) {
            continue;
        }
        sum[p] += sum[u];
        if (--pending[p] == 0) {
            stack.push_back(p);
        }
    }
    m_retainedSizes = std::move(sum);
}

void HeapAnalyzer::SortObjects()
{
    const uint32_t n = static_cast<uint32_t>(m_ids.size());
    const uint32_t nameCount = static_cast<uint32_t>(m_names.size());
    std::vector<uint32_t> nameOrder(nameCount);
    std::iota(nameOrder.begin(), nameOrder.end(), 0);
    std::sort(nameOrder.begin(), nameOrder.end(), [&](uint32_t a, uint32_t b) {
        return m_names[a] < m_names[b];
    });
    m_nameRanks.assign(nameCount, 0);
    for (uint32_t r = 0; r < nameCount; ++r) {
        m_nameRanks[nameOrder[r]] = r;
    }

    std::vector<uint32_t> objOrder(n);
    std::iota(objOrder.begin(), objOrder.end(), 0);
    std::sort(objOrder.begin(), objOrder.end(), [&](uint32_t a, uint32_t b) {
        uint32_t ra = m_nameRanks[m_nameIds[a]];
        uint32_t rb = m_nameRanks[m_nameIds[b]];
        return ra == rb ? m_ids[a] < m_ids[b] : ra < rb;
    });
    std::vector<uint32_t> newPos(n, kNoIndex);
    for (uint32_t pos = 0; pos < n; ++pos) {
        newPos[objOrder[pos]] = pos;
    }
    CompactObjects(newPos);
}

void HeapAnalyzer::CompactObjects(const std::vector<uint32_t>& newPos)
{
    const uint32_t oldN = static_cast<uint32_t>(m_ids.size());
    uint32_t newN = 0;
    for (uint32_t i = 0; i < oldN; ++i) {
        if (newPos[i] != kNoIndex && newPos[i] >= newN) {
            newN = newPos[i] + 1;
        }
    }

    std::vector<uint64_t> newIds(newN);
    std::vector<uint32_t> newNameIds(newN);
    std::vector<uint64_t> newSizes(newN);
    std::vector<uint64_t> newRetainedSizes(m_retainedSizes.empty() ? 0 : newN);
    std::vector<uint8_t> newCategories(newN);
    std::vector<uint8_t> newObjKind(m_objKind.empty() ? 0 : newN);
    std::vector<uint32_t> newArrayLens(m_arrayLens.empty() ? 0 : newN);
    for (uint32_t i = 0; i < oldN; ++i) {
        if (newPos[i] == kNoIndex) {
            continue;
        }
        newIds[newPos[i]] = m_ids[i];
        newNameIds[newPos[i]] = m_nameIds[i];
        newSizes[newPos[i]] = m_sizes[i];
        if (!newRetainedSizes.empty()) {
            newRetainedSizes[newPos[i]] = m_retainedSizes[i];
        }
        newCategories[newPos[i]] = m_categories[i];
        if (!newObjKind.empty()) {
            newObjKind[newPos[i]] = m_objKind[i];
            newArrayLens[newPos[i]] = m_arrayLens[i];
        }
    }

    std::vector<uint32_t> newOutOffsets(newN + 1, 0);
    std::vector<uint32_t> newInOffsets(newN + 1, 0);
    for (uint32_t i = 0; i < oldN; ++i) {
        if (newPos[i] == kNoIndex) {
            continue;
        }
        uint32_t outDegree = 0;
        for (uint32_t k = m_outOffsets[i]; k < m_outOffsets[i + 1]; ++k) {
            if (newPos[m_outEdges[k]] != kNoIndex) {
                ++outDegree;
            }
        }
        uint32_t inDegree = 0;
        for (uint32_t k = m_inOffsets[i]; k < m_inOffsets[i + 1]; ++k) {
            if (newPos[m_inEdges[k]] != kNoIndex) {
                ++inDegree;
            }
        }
        newOutOffsets[newPos[i] + 1] = outDegree;
        newInOffsets[newPos[i] + 1] = inDegree;
    }
    for (uint32_t v = 0; v < newN; ++v) {
        newOutOffsets[v + 1] += newOutOffsets[v];
        newInOffsets[v + 1] += newInOffsets[v];
    }
    std::vector<uint32_t> newOutEdges(newOutOffsets[newN], 0);
    std::vector<uint32_t> newInEdges(newInOffsets[newN], 0);
    std::vector<uint32_t> outCursors(newOutOffsets.begin(), newOutOffsets.end() - 1);
    std::vector<uint32_t> inCursors(newInOffsets.begin(), newInOffsets.end() - 1);
    for (uint32_t i = 0; i < oldN; ++i) {
        if (newPos[i] == kNoIndex) {
            continue;
        }
        uint32_t p = newPos[i];
        for (uint32_t k = m_outOffsets[i]; k < m_outOffsets[i + 1]; ++k) {
            uint32_t np = newPos[m_outEdges[k]];
            if (np == kNoIndex) {
                continue;
            }
            newOutEdges[outCursors[p]++] = np;
        }
        for (uint32_t k = m_inOffsets[i]; k < m_inOffsets[i + 1]; ++k) {
            uint32_t np = newPos[m_inEdges[k]];
            if (np == kNoIndex) {
                continue;
            }
            newInEdges[inCursors[p]++] = np;
        }
    }

    m_ids = std::move(newIds);
    m_nameIds = std::move(newNameIds);
    m_sizes = std::move(newSizes);
    m_retainedSizes = std::move(newRetainedSizes);
    m_categories = std::move(newCategories);
    m_objKind = std::move(newObjKind);
    m_arrayLens = std::move(newArrayLens);
    m_outOffsets = std::move(newOutOffsets);
    m_inOffsets = std::move(newInOffsets);
    m_outEdges = std::move(newOutEdges);
    m_inEdges = std::move(newInEdges);

    for (size_t slot = 0; slot < m_indexVals.size(); ++slot) {
        if (m_indexVals[slot] != kNoIndex) {
            m_indexVals[slot] = newPos[m_indexVals[slot]];
        }
    }
}

static uint64_t GetRawHeapNameIndex(
    RawHeapSnapshot& data, std::string& name, std::unordered_map<uint64_t, uint32_t>& nameIndexs)
{
    uint32_t nameIndex = 0;
    auto nameid = std::hash<std::string>()(name);
    auto pos = nameIndexs.find(nameid);
    if (pos == nameIndexs.end()) {
        nameIndex = data.strings.size();
        data.strings.emplace_back(name);
        nameIndexs.emplace(nameid, nameIndex);
    } else {
        nameIndex = nameIndexs.at(nameid);
    }
    return nameIndex;
}

static void GetRawHeapNodeType(
    RawHeapSnapshot::Node& node,
    const std::unordered_multimap<Hprof::ID, Hprof::Local>& locals,
    const std::unordered_set<Hprof::ID>& globals,
    const std::unordered_set<Hprof::ID>& unknown,
    const std::vector<uint8_t>& objKind,
    const std::vector<uint32_t>& arrayLens,
    uint32_t idx)
{
    if (idx < objKind.size() && (objKind[idx] & HeapAnalyzer::kKindArray) != 0) {
        node.type = RawHeapSnapshot::NodeType::ARRAY;
        node.arrayLen = arrayLens[idx];
    } else {
        node.type = RawHeapSnapshot::NodeType::OBJECT;
    }

    if (locals.find(node.id) != locals.end()) {
        node.rootType = RawHeapSnapshot::RootType::LOCAL;
        return;
    }

    if (globals.find(node.id) != globals.end()) {
        node.rootType = RawHeapSnapshot::RootType::GLOBAL;
        return;
    }

    if (unknown.find(node.id) != unknown.end()) {
        node.rootType = RawHeapSnapshot::RootType::UNKNOWN;
    }
}

RawHeapSnapshot HeapAnalyzer::GetRawHeapSnapshot()
{
    // hashid of obj name, name index in strings
    std::unordered_map<uint64_t, uint32_t> nameIndexs;
    // obj id, node index in nodes
    std::unordered_map<uint64_t, uint32_t> nodeIndexs;

    const auto& locals = m_hprof.GetLocalsRoots();
    const auto& globals = m_hprof.GetGlobalsRoots();
    const auto& unknown = m_hprof.GetUnknownRoots();

    RawHeapSnapshot data = {};
    const uint32_t n = static_cast<uint32_t>(m_ids.size());
    data.nodes.reserve(n);
    data.edges.reserve(m_outEdges.size());
    for (uint32_t i = 0; i < n; ++i) {
        RawHeapSnapshot::Node node = {};
        node.id = m_ids[i];
        GetRawHeapNodeType(node, locals, globals, unknown, m_objKind, m_arrayLens, i);
        node.isPinned = (m_categories[i] == static_cast<uint8_t>(ObjectCategory::PINNED_OBJECT));
        node.selfSize = static_cast<uint32_t>(m_sizes[i]);
        node.edgeCount = m_outOffsets[i + 1] - m_outOffsets[i];
        node.nameIndex = GetRawHeapNameIndex(data, m_names[m_nameIds[i]], nameIndexs);
        nodeIndexs.emplace(m_ids[i], data.nodes.size());
        node.nodeIndex = data.nodes.size();
        data.nodes.emplace_back(std::move(node));
    }

    for (uint32_t i = 0; i < n; ++i) {
        for (uint32_t k = m_outOffsets[i]; k < m_outOffsets[i + 1]; ++k) {
            RawHeapSnapshot::Edge edge = {};
            edge.toNode = m_outEdges[k];
            data.edges.emplace_back(std::move(edge));
        }
    }

    data.nodeCount = data.nodes.size();
    data.edgeCount = data.edges.size();
    data.startTime = m_hprof.GetFileTime();
    data.fileSize = m_fileSize;

    for (auto th : m_threads) {
        RawHeapSnapshot::Thread rawth;
        rawth.name = th.name;
        for (auto fr : th.frames) {
            RawHeapSnapshot::Frame rawfr;
            rawfr.funcName = GetRawHeapNameIndex(data, fr.name, nameIndexs);
            rawfr.fileName = GetRawHeapNameIndex(data, fr.fileName, nameIndexs);
            rawfr.line = fr.line;
            for (auto local : fr.locals) {
                auto it = nodeIndexs.find(local.id);
                if (it == nodeIndexs.end()) {
                    continue;
                }
                rawfr.locals.emplace_back(it->second);
            }
            rawth.frames.emplace_back(rawfr);
        }
        data.threads.emplace_back(rawth);
    }

    return data;
}

#include "Analyzer/Types.h"
#include "Analyzer/HttpContext.h"
#include "Analyzer/HttpServer.h"
#include "Analyzer/DatabaseCache.h"
#include "Cjprof.h"
#include <thread>
#include <chrono>

static uint64_t ComputeInstanceSize(const Hprof::Instance& inst,
                                    const std::unordered_map<Hprof::ID, Hprof::Class>& classes)
{
    auto it = classes.find(inst.cls);
    return (it != classes.end()) ? ((it->second.size + 7) & ~7ULL) : 0;
}

static uint64_t ComputeArraySize(Hprof::ID id, const Hprof::Array& arr,
                                 const std::unordered_map<Hprof::ID, Hprof::Class>& classes,
                                 const std::unordered_map<Hprof::ID, Hprof::u4>& componentNums)
{
    uint64_t size = arr.GetFixedSize();
    if (arr.type == Hprof::BasicType::OBJECT) {
        auto it = classes.find(arr.cls);
        if (it != classes.end() && it->second.size != 0) {
            uint64_t num = arr.num;
            auto compIt = componentNums.find(id);
            if (compIt != componentNums.end()) {
                num = compIt->second;
            }
            size += ((uint64_t(it->second.size) * num) + 7) & ~7ULL;
        } else {
            size += sizeof(Hprof::ID) * arr.num;
        }
    } else {
        int elemSize = 0;
        switch (arr.type) {
            case Hprof::BasicType::BOOLEAN: elemSize = 1; break;
            case Hprof::BasicType::SHORT:   elemSize = 2; break;
            case Hprof::BasicType::INT:     elemSize = 4; break;
            case Hprof::BasicType::LONG:    elemSize = 8; break;
            default: break;
        }
        if (elemSize > 0) {
            size += ((uint64_t(elemSize) * arr.num) + 7) & ~7ULL;
        }
    }
    return size;
}

static std::vector<cjprof::DominanceNode> BuildDominanceNodesFromHprof(const Hprof& hprof, const std::unordered_map<uint64_t, uint64_t>& objectSizes)
{
    using namespace cjprof;
    const auto& instances = hprof.GetInstances();
    const auto& arrays = hprof.GetArrays();
    const auto& classes = hprof.GetClasses();
    const auto& componentNums = hprof.GetComponentNums();
    const auto& locals = hprof.GetLocalsRoots();
    const auto& globals = hprof.GetGlobalsRoots();
    const auto& unknown = hprof.GetUnknownRoots();
    const auto& categories = hprof.GetObjectCategories();

    size_t n = instances.size() + arrays.size();
    if (n == 0) {
        return {};
    }

    // Step 1: Build id -> index mapping and size vector
    std::unordered_map<uint64_t, size_t> idToIndex;
    idToIndex.reserve(n * 2);
    std::vector<uint64_t> sizes;
    sizes.reserve(n);
    for (const auto& inst : instances) {
        idToIndex[inst.first] = sizes.size();
        sizes.push_back(objectSizes.at(inst.first));
    }

    for (const auto& arr : arrays) {
        idToIndex[arr.first] = sizes.size();
        sizes.push_back(objectSizes.at(arr.first));
    }

    // Step 2: Build succs/preds from raw references
    std::vector<std::vector<size_t>> succs(n);
    std::vector<std::vector<size_t>> preds(n);

    size_t totalRefs = 0;
    size_t validRefs = 0;
    for (const auto& inst : instances) {
        auto itFrom = idToIndex.find(inst.first);
        if (itFrom == idToIndex.end()) continue;
        size_t from = itFrom->second;
        for (auto refId : inst.second.fields) {
            totalRefs++;
            if (refId == 0) continue;
            auto itTo = idToIndex.find(refId);
            if (itTo != idToIndex.end()) {
                size_t to = itTo->second;
                succs[from].push_back(to);
                preds[to].push_back(from);
                validRefs++;
            }
        }
    }

    for (const auto& arr : arrays) {
        if (arr.second.type != Hprof::BasicType::OBJECT) continue;
        auto itFrom = idToIndex.find(arr.first);
        if (itFrom == idToIndex.end()) continue;
        size_t from = itFrom->second;
        for (auto element : arr.second.elements) {
            totalRefs++;
            if (element == 0) continue;
            auto itTo = idToIndex.find(element);
            if (itTo != idToIndex.end()) {
                size_t to = itTo->second;
                succs[from].push_back(to);
                preds[to].push_back(from);
                validRefs++;
            }
        }
    }

    LOG_INFO("Reference graph: {} total refs, {} valid refs (target in idToIndex)", totalRefs, validRefs);

    // Count nodes with preds
    size_t nodesWithPreds = 0;
    for (size_t i = 0; i < n; ++i) {
        if (!preds[i].empty()) nodesWithPreds++;
    }
    LOG_INFO("Reference graph: {} nodes have preds (are referenced), {} nodes have no preds (potential roots)",
             nodesWithPreds, n - nodesWithPreds);

    // Step 3: Identify GC Roots
    std::vector<size_t> gcRoots;
    for (size_t i = 0; i < n; ++i) {
        if (preds[i].empty()) {
            gcRoots.push_back(i);
        }
    }
    // Also add explicit roots from hprof
    for (auto local = locals.begin(); local != locals.end(); local = locals.equal_range(local->first).second) {
        auto it = idToIndex.find(local->first);
        if (it != idToIndex.end() && std::find(gcRoots.begin(), gcRoots.end(), it->second) == gcRoots.end()) {
            gcRoots.push_back(it->second);
        }
    }
    for (auto global : globals) {
        auto it = idToIndex.find(global);
        if (it != idToIndex.end() && std::find(gcRoots.begin(), gcRoots.end(), it->second) == gcRoots.end()) {
            gcRoots.push_back(it->second);
        }
    }
    for (auto unk : unknown) {
        auto it = idToIndex.find(unk);
        if (it != idToIndex.end() && std::find(gcRoots.begin(), gcRoots.end(), it->second) == gcRoots.end()) {
            gcRoots.push_back(it->second);
        }
    }
    for (const auto& inst : instances) {
        auto catIt = categories.find(inst.first);
        if (catIt != categories.end() && catIt->second == ObjectCategory::PINNED_OBJECT) {
            auto it = idToIndex.find(inst.first);
            if (it != idToIndex.end() && std::find(gcRoots.begin(), gcRoots.end(), it->second) == gcRoots.end()) {
                gcRoots.push_back(it->second);
            }
        }
    }

    if (gcRoots.empty()) {
        return {};
    }

    // Step 4: Compute dominance tree
    auto result = Cjprof::ComputeDominanceTree(n, succs, preds, gcRoots);
    const auto& dom = result.dom;
    const auto& domTree = result.domTree;
    size_t entry = 0;

    // Debug: check dominance tree structure
    size_t rootCount = 0;
    for (size_t v = 1; v <= n; ++v) {
        if (dom[v] == entry) rootCount++;
    }
    LOG_INFO("Dominance tree: {} nodes, {} roots (dom[v]==entry), {} children of entry in domTree",
             n, rootCount, domTree[entry].size());

    // Step 5: Compute retainedSize recursively
    std::vector<uint64_t> retainedSizes(n, 0);
    std::function<uint64_t(size_t)> computeRetainedSize = [&](size_t node) -> uint64_t {
        size_t originalIdx = node - 1;
        uint64_t size = sizes[originalIdx];
        for (size_t child : domTree[node]) {
            size += computeRetainedSize(child);
        }
        retainedSizes[originalIdx] = size;
        return size;
    };
    for (size_t v = 1; v <= n; ++v) {
        if (dom[v] == entry) {
            computeRetainedSize(v);
        }
    }

    // unreachable nodes: retained = shallow
    for (size_t i = 0; i < n; ++i) {
        if (dom[i + 1] == result.noEntry) {
            retainedSizes[i] = sizes[i];
        }
    }

    // Step 6: Compute depth via BFS from roots
    std::vector<uint32_t> depth(n, UINT32_MAX);
    std::queue<size_t> bfs;
    for (size_t i = 0; i < n; ++i) {
        if (dom[i + 1] == entry) {
            depth[i] = 0;
            bfs.push(i);
        }
    }
    while (!bfs.empty()) {
        size_t idx = bfs.front();
        bfs.pop();
        for (size_t childOrdinal : domTree[idx + 1]) {
            size_t childIdx = childOrdinal - 1;
            if (depth[childIdx] == UINT32_MAX || depth[childIdx] > depth[idx] + 1) {
                depth[childIdx] = depth[idx] + 1;
                bfs.push(childIdx);
            }
        }
    }

    // Step 7: Build DominanceNode array
    // Need a vector of IDs in index order
    std::vector<uint64_t> ids(n);
    for (const auto& inst : instances) {
        ids[idToIndex[inst.first]] = inst.first;
    }
    for (const auto& arr : arrays) {
        ids[idToIndex[arr.first]] = arr.first;
    }

    std::vector<DominanceNode> nodes;
    nodes.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        DominanceNode dn;
        dn.object_id = ids[i];
        dn.shallow_size = sizes[i];
        dn.retained_size = retainedSizes[i];
        dn.depth = depth[i] == UINT32_MAX ? 0 : depth[i];
        size_t parentOrdinal = dom[i + 1];
        if (parentOrdinal == result.noEntry) {
            dn.parent_id = 0;
        } else {
            dn.parent_id = (parentOrdinal > 0 && parentOrdinal <= n) ? ids[parentOrdinal - 1] : 0;
        }
        dn.instance_count = 1;
        dn.is_class_clustered = false;
        nodes.push_back(dn);
    }

    return nodes;
}

std::chrono::steady_clock::time_point g_startTime;

void HeapAnalyzer::SetProgramStartTime()
{
    g_startTime = std::chrono::steady_clock::now();
    g_phaseBreakdown.clear();
}

std::atomic<bool> g_covServerRunning{true};
namespace cjprof { class HttpServer; }
cjprof::HttpServer* g_covServerPtr = nullptr;

bool HeapAnalyzer::StartReportServer(int port)
{
    using namespace cjprof;
    auto t_total = std::chrono::steady_clock::now();
    initLogger();

    std::vector<HeapObject> heapObjects;
    std::vector<ClassInfo> classInfos;
    std::vector<GcRoot> gcRoots;
    std::vector<DominanceNode> dominanceNodes;
    SnapshotInfo snapshotInfo;
    std::unordered_map<uint64_t, std::string> stringTable;

    // Check for cached database (Section 9.1: Persistent cache)
    bool cacheLoaded = false;
    auto t0 = std::chrono::steady_clock::now();
    auto initMs = std::chrono::duration_cast<std::chrono::milliseconds>(t0 - t_total).count();
    LOG_INFO("[perf] StartReportServer init: {} ms", initMs);
    AddPhase("StartReportServer init", initMs);

    if (m_sourceFpValid && DatabaseCache::isCacheValid(m_filePath)) {
        auto t1 = std::chrono::steady_clock::now();
        LOG_DEBUG("Cache found: {}.cjprof.db, loading...", m_filePath);
        if (DatabaseCache::load(m_filePath, m_sourceFp, snapshotInfo, classInfos, heapObjects, gcRoots,
                                dominanceNodes, stringTable)) {
            cacheLoaded = true;
            auto t2 = std::chrono::steady_clock::now();
            LOG_DEBUG("Cache loaded successfully (objects={}, roots={}, dominance_nodes={})",
                     heapObjects.size(), gcRoots.size(), dominanceNodes.size());
            auto isValidMs = std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count();
            auto loadMs = std::chrono::duration_cast<std::chrono::milliseconds>(t2 - t1).count();
            LOG_INFO("[perf] DatabaseCache::isCacheValid: {} ms", isValidMs);
            LOG_INFO("[perf] DatabaseCache::load: {} ms", loadMs);
            AddPhase("DatabaseCache::isCacheValid", isValidMs);
            AddPhase("DatabaseCache::load", loadMs);
        } else {
            LOG_WARN("Cache load failed, falling back to full parse");
        }
    }

    if (!cacheLoaded) {
        LOG_DEBUG("No cache found, parsing heap file...");

        const auto& hprofClasses = m_hprof.GetClasses();
        const auto& hprofStrings = m_hprof.GetStrings();
        const auto& locals = m_hprof.GetLocalsRoots();
        const auto& globals = m_hprof.GetGlobalsRoots();
        const auto& unknown = m_hprof.GetUnknownRoots();
        const auto& categories = m_hprof.GetObjectCategories();
        const auto& componentNums = m_hprof.GetComponentNums();
        const auto& instances = m_hprof.GetInstances();
        const auto& arrays = m_hprof.GetArrays();

        if (instances.empty() && arrays.empty()) {
            LOG_DEBUG("No parsed data available, skip building HTTP context");
            if (!g_phaseBreakdown.empty() && g_phaseBreakdown.back().first == "StartReportServer init") {
                g_phaseBreakdown.pop_back();
            }
            return false;
        }

        // Build HeapObject list directly from m_hprof (skip m_objects intermediary)
        auto t1 = std::chrono::steady_clock::now();
        std::unordered_map<uint64_t, uint64_t> objectSizes;
        objectSizes.reserve(instances.size() + arrays.size());
        heapObjects.reserve(instances.size() + arrays.size());
        uint64_t totalUsedSize = 0;
        for (const auto& inst : instances) {
            HeapObject ho;
            ho.object_id = inst.first;
            auto it = hprofClasses.find(inst.second.cls);
            if (it != hprofClasses.end()) {
                ho.class_id = inst.second.cls;
                auto nameIt = hprofStrings.find(it->second.name);
                if (nameIt != hprofStrings.end()) {
                    ho.name = ReplaceTypeName(nameIt->second);
                }
            }
            for (auto id : inst.second.fields) {
                if (id != 0) ho.refs.push_back(id);
            }
            auto catIt = categories.find(inst.first);
            if (catIt != categories.end()) {
                ho.category = static_cast<ObjectCategory>(catIt->second);
            }
            uint64_t size = ComputeInstanceSize(inst.second, hprofClasses);
            ho.size = size;
            objectSizes[inst.first] = size;
            totalUsedSize += size;
            heapObjects.push_back(ho);
        }
        for (const auto& arr : arrays) {
            HeapObject ho;
            ho.object_id = arr.first;
            if (arr.second.type == Hprof::BasicType::OBJECT) {
                auto it = hprofClasses.find(arr.second.cls);
                if (it != hprofClasses.end()) {
                    ho.class_id = arr.second.cls;
                    auto nameIt = hprofStrings.find(it->second.name);
                    if (nameIt != hprofStrings.end()) {
                        ho.name = ReplaceTypeName(nameIt->second);
                    }
                }
                for (auto element : arr.second.elements) {
                    if (element != 0) ho.refs.push_back(element);
                }
            } else {
                // Primitive array: set name
                auto nameIt = kPrimitiveArrayNames.find(arr.second.type);
                if (nameIt != kPrimitiveArrayNames.end()) {
                    ho.name = nameIt->second;
                }
            }
            auto catIt = categories.find(arr.first);
            if (catIt != categories.end()) {
                ho.category = static_cast<ObjectCategory>(catIt->second);
            }
            uint64_t size = ComputeArraySize(arr.first, arr.second, hprofClasses, componentNums);
            ho.size = size;
            objectSizes[arr.first] = size;
            totalUsedSize += size;
            heapObjects.push_back(ho);
        }
        auto t2 = std::chrono::steady_clock::now();

        // Build ClassInfo list
        for (auto& cls : hprofClasses) {
            ClassInfo ci;
            ci.class_id = cls.first;
            ci.name_id = cls.second.name;
            auto it = hprofStrings.find(cls.second.name);
            if (it != hprofStrings.end()) {
                ci.class_name = ReplaceTypeName(it->second);
            }
            ci.size = cls.second.size;
            classInfos.push_back(ci);
        }
        auto t3 = std::chrono::steady_clock::now();

        // Build GcRoot list
        for (auto& local : locals) {
            GcRoot root;
            root.object_id = local.first;
            root.type = RootType::LOCAL;
            root.thread_idx = local.second.thread;
            root.frame_idx = local.second.frame;
            gcRoots.push_back(root);
        }
        for (auto& global : globals) {
            GcRoot root;
            root.object_id = global;
            root.type = RootType::GLOBAL;
            gcRoots.push_back(root);
        }
        for (auto& unk : unknown) {
            GcRoot root;
            root.object_id = unk;
            root.type = RootType::UNKNOWN;
            gcRoots.push_back(root);
        }
        auto t4 = std::chrono::steady_clock::now();

        // Build SnapshotInfo
        snapshotInfo.object_count = instances.size() + arrays.size();
        snapshotInfo.gc_root_count = gcRoots.size();
        snapshotInfo.heap_total_size = 512ULL * 1024 * 1024;
        // Calculate address range from object IDs (hprof IDs are object addresses)
        uint64_t minAddr = UINT64_MAX;
        uint64_t maxAddr = 0;
        for (const auto& inst : instances) {
            if (inst.first != 0) {
                minAddr = std::min(minAddr, inst.first);
                maxAddr = std::max(maxAddr, inst.first);
            }
        }
        for (const auto& arr : arrays) {
            if (arr.first != 0) {
                minAddr = std::min(minAddr, arr.first);
                maxAddr = std::max(maxAddr, arr.first);
            }
        }
        if (minAddr != UINT64_MAX) {
            snapshotInfo.address_range_start = minAddr;
            snapshotInfo.address_range_end = maxAddr;
        }
        auto t5 = std::chrono::steady_clock::now();

        // Build dominance tree directly from m_hprof (skip RawHeapSnapshot intermediary)
        dominanceNodes = BuildDominanceNodesFromHprof(m_hprof, objectSizes);
        snapshotInfo.used_size = totalUsedSize;
        auto t6 = std::chrono::steady_clock::now();

        // Build string table
        for (auto& s : hprofStrings) {
            stringTable[s.first] = s.second;
        }
        auto t7 = std::chrono::steady_clock::now();

        auto buildHeapMs = std::chrono::duration_cast<std::chrono::milliseconds>(t2 - t1).count();
        auto buildClassMs = std::chrono::duration_cast<std::chrono::milliseconds>(t3 - t2).count();
        auto buildGcRootMs = std::chrono::duration_cast<std::chrono::milliseconds>(t4 - t3).count();
        auto buildSnapshotMs = std::chrono::duration_cast<std::chrono::milliseconds>(t5 - t4).count();
        auto buildDomMs = std::chrono::duration_cast<std::chrono::milliseconds>(t6 - t5).count();
        auto buildStringMs = std::chrono::duration_cast<std::chrono::milliseconds>(t7 - t6).count();
        LOG_INFO("[perf] Build HeapObjects: {} ms", buildHeapMs);
        LOG_INFO("[perf] Build ClassInfos: {} ms", buildClassMs);
        LOG_INFO("[perf] Build GcRoots: {} ms", buildGcRootMs);
        LOG_INFO("[perf] Build SnapshotInfo: {} ms", buildSnapshotMs);
        LOG_INFO("[perf] BuildDominanceNodes: {} ms", buildDomMs);
        LOG_INFO("[perf] Build stringTable: {} ms", buildStringMs);
        AddPhase("Build HeapObjects", buildHeapMs);
        AddPhase("Build ClassInfos", buildClassMs);
        AddPhase("Build GcRoots", buildGcRootMs);
        AddPhase("Build SnapshotInfo", buildSnapshotMs);
        AddPhase("BuildDominanceNodes", buildDomMs);
        AddPhase("Build stringTable", buildStringMs);

        ReleaseParseTables();
    }

    auto t_after_build = std::chrono::steady_clock::now();

    // Move data to heap to extend lifetime for async background save
    auto sharedHeapObjects = std::make_shared<std::vector<HeapObject>>(std::move(heapObjects));
    auto sharedClassInfos = std::make_shared<std::vector<ClassInfo>>(std::move(classInfos));
    auto sharedGcRoots = std::make_shared<std::vector<GcRoot>>(std::move(gcRoots));
    auto sharedDominanceNodes = std::make_shared<std::vector<DominanceNode>>(std::move(dominanceNodes));
    auto sharedSnapshotInfo = std::make_shared<SnapshotInfo>(std::move(snapshotInfo));

    // Create HttpContext
    auto context = std::make_shared<HttpContext>();
    context->classes = sharedClassInfos.get();
    context->objects = sharedHeapObjects.get();
    context->gcRoots = sharedGcRoots.get();
    context->dominanceNodes = sharedDominanceNodes.get();
    context->snapshotInfo = sharedSnapshotInfo.get();
    context->stringTable = &stringTable;

    // Build indexes for O(1)/O(children) lookup in handlers (one-time O(N) cost)
    auto t_index_start = std::chrono::steady_clock::now();
    for (const auto& node : *context->dominanceNodes) {
        context->objectIdToRetainedSize[node.object_id] = node.retained_size;
        context->objectIdToDominanceNode[node.object_id] = &node;
        if (node.parent_id != 0) {
            context->childrenByParentId[node.parent_id].push_back(&node);
        }
    }
    // Build object_id -> class_name index inline (ctx.objectIdToClassName),
    // and className -> DominanceNode* index for by-type handlers.
    {
        std::unordered_map<uint64_t, std::string> classIdToNameMap;
        if (context->classes) {
            for (const auto& cls : *context->classes) {
                if (!cls.class_name.empty()) {
                    classIdToNameMap[cls.class_id] = cls.class_name;
                }
            }
        }
        if (context->objects) {
            for (const auto& obj : *context->objects) {
                std::string className;
                if (!obj.name.empty()) {
                    className = obj.name;
                } else if (obj.class_id == 0) {
                    switch (obj.category) {
                        case ObjectCategory::PRIMITIVE_ARRAY: className = "PRIMITIVE_ARRAY"; break;
                        case ObjectCategory::OBJECT_ARRAY: className = "OBJECT_ARRAY"; break;
                        case ObjectCategory::STRUCT_ARRAY: className = "STRUCT_ARRAY"; break;
                        case ObjectCategory::PINNED_OBJECT: className = "PINNED_OBJECT"; break;
                        case ObjectCategory::LARGE_OBJECT: className = "LARGE_OBJECT"; break;
                        case ObjectCategory::UNMOVABLE_OBJECT: className = "UNMOVABLE_OBJECT"; break;
                        default: className = "unknown"; break;
                    }
                } else {
                    auto it = classIdToNameMap.find(obj.class_id);
                    className = (it != classIdToNameMap.end()) ? it->second : "unknown";
                }
                context->objectIdToClassName[obj.object_id] = className;
                // Build className -> DominanceNode* index (only for objects in dominance tree)
                if (className != "unknown") {
                    auto dnIt = context->objectIdToDominanceNode.find(obj.object_id);
                    if (dnIt != context->objectIdToDominanceNode.end()) {
                        context->classNameToDominanceNodes[className].push_back(dnIt->second);
                    }
                }
            }
        }
    }
    auto t_index_end = std::chrono::steady_clock::now();
    auto indexMs = std::chrono::duration_cast<std::chrono::milliseconds>(t_index_end - t_index_start).count();
    LOG_INFO("[perf] Build indexes: {} ms", indexMs);
    AddPhase("Build indexes", indexMs);

    // Find available port
    int actualPort = port;
    for (int attempt = 0; attempt < 100; attempt++) {
        if (!HttpServer::isPortInUse(actualPort)) {
            break;
        }
        actualPort++;
    }

    // Start server
    HttpServer server(actualPort);
    server.setContext(context);
    if (!server.start()) {
        LOG_ERROR("Failed to start HTTP report server on port {}", actualPort);
        return false;
    }
    g_covServerPtr = &server;

    // Background cache save (does not block ready time)
    if (!cacheLoaded && m_sourceFpValid) {
        std::thread([filePath = m_filePath,
                     sourceFp = m_sourceFp,
                     sharedSnapshotInfo,
                     sharedClassInfos,
                     sharedHeapObjects,
                     sharedGcRoots,
                     sharedDominanceNodes]() {
            LOG_INFO("[perf] Background cache save started...");
            auto t0 = std::chrono::steady_clock::now();
            bool ok = DatabaseCache::save(filePath,
                sourceFp,
                *sharedSnapshotInfo,
                *sharedClassInfos,
                *sharedHeapObjects,
                *sharedGcRoots,
                *sharedDominanceNodes);
            auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - t0).count();
            if (ok) {
                LOG_INFO("[perf] Background cache save done: {} ms", elapsed);
            } else {
                LOG_WARN("Background cache save failed");
            }
        }).detach();
    }

    auto t_ready = std::chrono::steady_clock::now();
    auto finalizeMs = std::chrono::duration_cast<std::chrono::milliseconds>(t_ready - t_after_build).count();
    LOG_INFO("[perf] StartReportServer finalize: {} ms", finalizeMs);
    AddPhase("StartReportServer finalize", finalizeMs);

    auto elapsed = t_ready - g_startTime;
    auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count();
    LOG_INFO("[perf] Total elapsed from program start to ready: {} ms", elapsedMs);
    LOG_INFO("cjprof ready! (elapsed {} ms)", elapsedMs);
    LOG_INFO("Access URL: http://localhost:{}", actualPort);
    LOG_INFO("Press Ctrl+C to stop");
    PrintPhaseBreakdown(elapsedMs);

    while (g_covServerRunning.load(std::memory_order_relaxed)) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
    }
    LOG_INFO("Shutting down HTTP server...");
    g_covServerPtr->stop();

    return true;
}

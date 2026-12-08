// Copyright (c) Huawei Technologies Co., Ltd. 2025-2026. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0 
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#ifndef HEAP_ANALYZER_H
#define HEAP_ANALYZER_H

#include <cstdint>
#include <string>
#include <vector>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include "Utility/Singleton.h"
#include "Data/Hprof.h"
#include "Analyzer/DatabaseCache.h"

/**
 * Information of RawHeapSnapshot
 * nodeCount: number of nodes
 * edgeCount: number of edges
 * nodes: the set of nodes
 * edges: the set of edges
 * strings: full string content in heap memory snapshots, STRING
 * startTime: sampling time
 * threads: the set of threads
 */
class RawHeapSnapshot {
public:
    enum NodeType : uint16_t {
        HIDDEN = 0,
        ARRAY = 1,
        STRING = 2,
        OBJECT = 3,
        CODE,
        CLOSURE,
        REGEXP,
        NUMBER,
        NATIVE,
        SYNTHETIC,
        CONCATENATED_STRING,
        SLICED_STRING,
        SYMBOL,
        BIGINT,
        UNKNOWN_TYPE
    };
    enum RootType : uint16_t {
        HYPHEN = 0, // -
        GLOBAL = 1,
        LOCAL = 2,
        UNKNOWN = 3
    };
    /**
     * Information of the heap node
     * type: heap node type
     * nameIndex: heap node type name
     * id: heap node id
     * selfSize: shallow size of heap node
     * edgeCount: number of out edges
     */
    struct Node {
        uint16_t type;
        uint16_t rootType;
        uint32_t nameIndex;
        uint64_t id;
        uint32_t selfSize;
        uint32_t edgeCount;
        uint32_t nodeIndex;
        uint32_t arrayLen;
        bool isPinned = false;
        bool IsRootGlobal() const {
            return rootType == RootType::GLOBAL;
        }
        bool IsRootLocal() const {
            return rootType == RootType::LOCAL;
        }
        bool IsRootUnknown() const {
            return rootType == RootType::UNKNOWN;
        }
        bool IsRoot() const {
            return rootType != RootType::HYPHEN;
        }
        std::string TypeString() const {
            const char* nodeTypeNames[NodeType::UNKNOWN_TYPE] = {
                "hidden", "array", "string", "object", "code",
                "closure", "regexp", "number", "native", "synthetic",
                "concatenated string", "sliced string", "symbol", "bigint"
            };
            if (type >= NodeType::UNKNOWN_TYPE) return "[unknown]";
            return "[" + std::string(nodeTypeNames[type]) + "]";
        }
        std::string RootString() const {
            if (IsRootGlobal()) {
                return "[ROOT GLOBAL]";
            }
            if (IsRootLocal()) {
                return "[ROOT LOCAL]";
            }
            if (IsRootUnknown()) {
                return "[ROOT UNKNOWN]";
            }
            return "[-]";
        }
    };
    /**
     * Information of the Edge
     * type: type of the node at the start point of the edge
     * nameOrIndex: name of the node referenced by this edge
     * toNode: index of the node referenced by this edge in the nodes
     */
    struct Edge {
        uint32_t type;
        uint32_t nameOrIndex;
        uint32_t toNode;
    };
    /**
     * Information of the stack frame
     * funcName: Function name corresponding to the stack frame
     * fileName: Source file name corresponding to the stack frame
     * line: Source code line number corresponding to the stack frame
     * locals: The set of local node objects corresponding to the stack frame
     * id: Frame id
     */
    struct Frame {
        uint32_t funcName;
        uint32_t fileName;
        int line;
        std::vector<uint32_t> locals;
    };
    /**
     * Information of the thread
     * name: Cangjie thread name
     * frames: The set of stack frames for this thread
     * id: Thread id
     */
    struct Thread {
        std::string name;
        std::vector<Frame> frames;
    };
    uint32_t nodeCount;
    uint32_t edgeCount;
    std::vector<Node> nodes;
    std::vector<Edge> edges;
    std::vector<std::string> strings;
    uint64_t startTime;
    uint64_t hashid;
    std::string filePath;
    std::vector<Thread> threads;
    uint32_t fileSize;
};

class HeapAnalyzer : public Singleton<HeapAnalyzer> {
public:
    HeapAnalyzer() = default;
    bool SetData(const std::string &file);
    bool Analyze(bool verbose);
    void ShowThread();
    void ShowObject();
    void ShowReference(const std::string &objNameList, int maxDepth, bool incoming = false);
    RawHeapSnapshot GetRawHeapSnapshot();
    bool StartReportServer(int port = 8080);
    static void SetProgramStartTime();
    void SetDumpReport(bool dump) { m_dumpReport = dump; }
    void SetDeferHeapTablesRelease(bool defer) { m_deferHeapTablesRelease = defer; }
    void SetSkipRetainedPropagation(bool skip) { m_skipRetainedPropagation = skip; }
    void ReleaseParseTables();
    void ReleaseSnapshotMetadata();

    static constexpr uint8_t kKindInstance = 1;
    static constexpr uint8_t kKindArray = 2;

private:
    static constexpr uint32_t kNoIndex = UINT32_MAX;

    bool m_dumpReport = false;
    bool m_deferHeapTablesRelease = false;
    bool m_skipRetainedPropagation = false;

    friend class HeapSinkParserV1;
    friend class HeapSinkParserV2;
    friend void SinkPrimitiveArrayDump(HprofParserBase& parser, HeapAnalyzer& analyzer,
                                       bool verbose, ObjectCategory category);

    struct LocalRef {
        Hprof::ID id = 0;
        uint32_t nameId = 0;
        uint64_t size = 0;
        uint64_t retainedSize = 0;
    };

    struct Frame {
        std::string name;
        std::string fileName;
        int line;
        std::vector<LocalRef> locals;
    };

    struct Thread {
        std::string name;
        std::vector<Frame> frames;
    };

    void AnalyzeObject();
    void ResolveInstances();
    void ResolveArrays();
    void AnalyzeThread();
    void FilterPlaceholderObjects();
    void BuildEdges();
    void PropagateRetainedSizes();
    void SortObjects();
    void CompactObjects(const std::vector<uint32_t>& newPos);
    void RehashIndexTable();
    uint32_t InternName(const std::string& name);
    uint32_t GetOrCreateIndex(Hprof::ID id);
    uint32_t FindIndex(Hprof::ID id) const;
    LocalRef ResolveLocal(Hprof::ID id);

    inline uint64_t Align(uint64_t size)
    {
        /* Align size to 8 bytes. */
        return (size + 7) & ~(0x7ULL);
    }

    std::string m_data;
    Hprof m_hprof;
    std::vector<Thread> m_threads;
    uint32_t m_fileSize;
    std::string m_filePath;
    cjprof::SourceFingerprint m_sourceFp = {};
    bool m_sourceFpValid = false;

    std::vector<uint64_t> m_ids;
    std::vector<uint32_t> m_nameIds;
    std::vector<uint64_t> m_sizes;
    std::vector<uint64_t> m_retainedSizes;
    std::vector<uint8_t> m_categories;
    std::vector<std::string> m_names;
    std::vector<uint32_t> m_nameRanks;
    uint32_t m_emptyNameId = 0;
    std::vector<uint32_t> m_outEdges;
    std::vector<uint32_t> m_outOffsets;
    std::vector<uint32_t> m_inEdges;
    std::vector<uint32_t> m_inOffsets;
    std::vector<std::pair<uint32_t, uint32_t>> m_edgePairs;
    std::vector<uint8_t> m_objKind;
    std::vector<uint64_t> m_clsIds;
    std::vector<uint64_t> m_arrClsIds;
    std::vector<uint32_t> m_arrayLens;
    std::vector<uint8_t> m_elemTypes;
    std::vector<uint32_t> m_indexVals;
    size_t m_indexMask = 0;
    size_t m_indexCount = 0;
    bool m_analyzed = false;
    std::unordered_map<std::string, uint32_t> m_nameIntern;
};

#endif // HEAP_ANALYZER_H

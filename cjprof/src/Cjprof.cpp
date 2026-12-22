// Copyright (c) Huawei Technologies Co., Ltd. 2025-2026. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0 
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include "Cjprof.h"
#include <algorithm>
#include "Analyzer/HeapAnalyzer.h"
#include <utility>
#include <functional>
#include <list>
#include <queue>
#ifdef USE_CXX17_FEATURES
#include <filesystem>
namespace fs = std::filesystem;
#else
#include <experimental/filesystem>
namespace fs = std::experimental::filesystem;
#endif

namespace Cjprof {

static size_t intersect(const std::vector<size_t>& idom, size_t p1, size_t p2)
{
    while (p2 != p1) {
        while (p2 < p1) {
            p2 = idom[p2];
        }
        while (p1 < p2) {
            p1 = idom[p1];
        }
    }
    return p1;
}

static void dfs(size_t node,
                const std::vector<std::vector<size_t>>& graph,
                std::vector<size_t>& visited,
                std::vector<size_t>& reversePostOrder) {
    visited[node] = 1;
    for (size_t succ : graph[node]) {
        if (!visited[succ]) {
            dfs(succ, graph, visited, reversePostOrder);
        }
    }
    reversePostOrder.push_back(node);
}

struct PostOrderMaps {
    const std::unordered_map<size_t, size_t>& postOrderIndex2Index;
    const std::unordered_map<size_t, size_t>& index2PostOrderIndex;
};

static bool tryUpdateNewDom(
    const std::vector<size_t>& idom,
    size_t noEntry,
    size_t entryPostOrderedIndex,
    size_t retainerPostOrderIndex,
    size_t& newDom)
{
    if (idom[retainerPostOrderIndex] == noEntry) {
        return false;
    }
    if (newDom == noEntry) {
        newDom = retainerPostOrderIndex;
    } else {
        newDom = intersect(idom, newDom, retainerPostOrderIndex);
    }
    return newDom == entryPostOrderedIndex;
}

static std::vector<size_t> computeIdom(
    size_t entryPostOrderedIndex,
    size_t noEntry,
    const std::vector<std::vector<size_t>>& predList,
    const std::vector<std::vector<size_t>>& graph,
    const PostOrderMaps& maps)
{
    std::vector<size_t> idom(maps.postOrderIndex2Index.size(), noEntry);
    idom[entryPostOrderedIndex] = entryPostOrderedIndex;

    std::vector<bool> affected(maps.postOrderIndex2Index.size(), false);
    for (auto succ : graph[0]) {
        auto it = maps.index2PostOrderIndex.find(succ);
        if (it != maps.index2PostOrderIndex.end()) {
            affected[it->second] = true;
        }
    }

    bool changed = true;
    while (changed) {
        changed = false;
        for (auto postOrderIndex = entryPostOrderedIndex; postOrderIndex-- > 0;) {
            if (!affected[postOrderIndex]) {
                continue;
            }
            affected[postOrderIndex] = false;
            if (idom[postOrderIndex] == entryPostOrderedIndex) {
                continue;
            }
            auto newDom = noEntry;
            for (auto p : predList[maps.postOrderIndex2Index.at(postOrderIndex)]) {
                auto it = maps.index2PostOrderIndex.find(p);
                if (it == maps.index2PostOrderIndex.end()) {
                    continue; // skip unreachable predecessor
                }
                auto retainerPostOrderIndex = it->second;
                if (tryUpdateNewDom(idom, noEntry, entryPostOrderedIndex,
                                    retainerPostOrderIndex, newDom)) {
                    break;
                }
            }
            if (newDom != noEntry && idom[postOrderIndex] != newDom) {
                idom[postOrderIndex] = newDom;
                changed = true;
                for (auto succ : graph[maps.postOrderIndex2Index.at(postOrderIndex)]) {
                    auto it = maps.index2PostOrderIndex.find(succ);
                    if (it != maps.index2PostOrderIndex.end()) {
                        affected[it->second] = true;
                    }
                }
            }
        }
    }
    return idom;
}

DominanceTreeResult ComputeDominanceTree(
    size_t n,
    const std::vector<std::vector<size_t>>& succs,
    const std::vector<std::vector<size_t>>& preds,
    const std::vector<size_t>& gcRoots)
{
    size_t entry = 0;
    size_t totalNodes = n + 1;
    std::vector<std::vector<size_t>> graph(totalNodes);
    std::vector<std::vector<size_t>> predList(totalNodes);

    for (size_t i = 0; i < n; ++i) {
        size_t src = i + 1;
        for (size_t succ : succs[i]) {
            size_t dst = succ + 1;
            graph[src].push_back(dst);
            predList[dst].push_back(src);
        }
    }

    for (size_t root : gcRoots) {
        size_t rootIdx = root + 1;
        graph[entry].push_back(rootIdx);
        predList[rootIdx].push_back(entry);
    }

    std::vector<size_t> visited(totalNodes, 0);
    std::vector<size_t> postOrder;
    dfs(entry, graph, visited, postOrder);

    std::unordered_map<size_t, size_t> postOrderIndex2Index;
    std::unordered_map<size_t, size_t> index2PostOrderIndex;
    for (size_t i = 0; i < postOrder.size(); ++i) {
        auto idx = postOrder[i];
        postOrderIndex2Index[i] = idx;
        index2PostOrderIndex[idx] = i;
    }

    // Cooper et al. Algorithm
    auto entryPostOrderedIndex = postOrder.size() - 1;
    auto noEntry = postOrder.size();
    PostOrderMaps maps{postOrderIndex2Index, index2PostOrderIndex};
    auto idom = computeIdom(entryPostOrderedIndex, noEntry, predList, graph, maps);

    std::vector<size_t> dom(totalNodes, noEntry);
    for (size_t postOrderIndex = 0; postOrderIndex < postOrder.size(); ++postOrderIndex) {
        auto idx = postOrderIndex2Index[postOrderIndex];
        dom[idx] = postOrderIndex2Index[idom[postOrderIndex]];
    }

    std::vector<std::vector<size_t>> domTree(totalNodes);
    for (size_t v = 1; v <= n; ++v) {
        if (dom[v] != noEntry) {
            domTree[dom[v]].push_back(v);
        }
    }

    return {dom, domTree, noEntry};
}

class RawHeapSnapshotData {
public:
    static constexpr uint32_t kNoIndex = 0xFFFFFFFFu;

    RawHeapSnapshot rhs;
    std::vector<uint64_t> insIds;
    std::vector<uint32_t> insDistances;
    std::vector<uint32_t> insShallowSizes;
    std::vector<uint32_t> insRetainedSizes;
    std::vector<uint32_t> insNameIdxs;
    std::vector<uint16_t> insTypes;
    std::vector<uint16_t> insRootTypes;
    std::vector<uint32_t> insArrayLens;
    std::vector<uint8_t> insIsRoot;
    std::vector<uint8_t> insIsPinned;
    std::vector<uint32_t> childOffsets;
    std::vector<uint32_t> childEdges;
    std::vector<uint32_t> refOffsets;
    std::vector<uint32_t> refEdges;
    std::vector<uint64_t> conIds;
    std::vector<uint32_t> conDistances;
    std::vector<uint32_t> conShallowSizes;
    std::vector<uint32_t> conRetainedSizes;
    std::vector<uint32_t> conNameIdxs;
    std::vector<uint32_t> conChildOffsets;
    std::vector<uint32_t> conChildEdges;
    std::vector<uint32_t> idIndexSlots;
    size_t idIndexMask = 0;
    uint32_t totalSize = 0;
    uint32_t totalInstanceCount = 0;

    uint32_t FindInsIndex(uint64_t id) const
    {
        if (idIndexMask == 0) {
            return kNoIndex;
        }
        size_t pos = static_cast<size_t>((id * 0x9E3779B97F4A7C15ULL) >> 32) & idIndexMask;
        while (idIndexSlots[pos] != kNoIndex) {
            if (insIds[idIndexSlots[pos]] == id) {
                return idIndexSlots[pos];
            }
            pos = (pos + 1) & idIndexMask;
        }
        return kNoIndex;
    }

    void BuildIdIndex()
    {
        size_t n = insIds.size();
        size_t cap = 16;
        // Keep the load factor at most 7/10 (70%) to limit linear-probing collisions.
        // Reserve room for n + 1 entries; cross-multiplication avoids floating-point division.
        while (cap * 7 < (n + 1) * 10) {
            cap <<= 1;
        }
        idIndexSlots.assign(cap, kNoIndex);
        idIndexMask = cap - 1;
        for (size_t i = 0; i < n; ++i) {
            size_t pos = static_cast<size_t>((insIds[i] * 0x9E3779B97F4A7C15ULL) >> 32) & idIndexMask;
            while (idIndexSlots[pos] != kNoIndex) {
                if (insIds[idIndexSlots[pos]] == insIds[i]) {
                    break;
                }
                pos = (pos + 1) & idIndexMask;
            }
            if (idIndexSlots[pos] == kNoIndex) {
                idIndexSlots[pos] = static_cast<uint32_t>(i);
            }
        }
    }

    void CalculateRetainedSize()
    {
        const size_t n = insIds.size();
        if (n == 0) {
            return;
        }

        std::vector<size_t> gcRoots;
        for (size_t i = 0; i < n; ++i) {
            if (refOffsets[i] == refOffsets[i + 1] || insIsRoot[i] != 0 || insIsPinned[i] != 0) {
                gcRoots.push_back(i);
            }
        }

        if (gcRoots.empty()) {
            return;
        }

        const size_t totalNodes = n + 1;
        std::vector<uint8_t> visited(totalNodes, 0);
        std::vector<size_t> postOrder;
        postOrder.reserve(totalNodes);
        std::vector<std::pair<uint32_t, uint32_t>> stack;
        visited[0] = 1;
        stack.emplace_back(0u, 0u);
        while (!stack.empty()) {
            uint32_t v = stack.back().first;
            size_t cnt = (v == 0) ? gcRoots.size()
                : static_cast<size_t>(childOffsets[v] - childOffsets[v - 1]);
            if (stack.back().second < cnt) {
                size_t k = stack.back().second;
                ++stack.back().second;
                size_t succ = (v == 0) ? (gcRoots[k] + 1)
                    : (static_cast<size_t>(childEdges[childOffsets[v - 1] + k]) + 1);
                if (succ < totalNodes && !visited[succ]) {
                    visited[succ] = 1;
                    stack.emplace_back(static_cast<uint32_t>(succ), 0u);
                }
            } else {
                postOrder.push_back(v);
                stack.pop_back();
            }
        }

        const size_t poSize = postOrder.size();
        const size_t noEntry = poSize;
        const size_t entryPO = poSize - 1;
        std::vector<size_t> index2PO(totalNodes, noEntry);
        for (size_t i = 0; i < poSize; ++i) {
            index2PO[postOrder[i]] = i;
        }

        std::vector<size_t> idom(poSize, noEntry);
        idom[entryPO] = entryPO;
        std::vector<uint8_t> affected(poSize, 0);
        for (size_t r : gcRoots) {
            size_t po = index2PO[r + 1];
            if (po != noEntry) {
                affected[po] = 1;
            }
        }
        std::vector<uint8_t> isGCRoot(totalNodes, 0);
        for (size_t r : gcRoots) {
            isGCRoot[r + 1] = 1;
        }

        bool changed = true;
        while (changed) {
            changed = false;
            for (size_t po = entryPO; po-- > 0;) {
                if (!affected[po]) {
                    continue;
                }
                affected[po] = false;
                if (idom[po] == entryPO) {
                    continue;
                }
                uint32_t v = postOrder[po];
                size_t u = v - 1;
                auto newDom = noEntry;
                for (size_t k = refOffsets[u]; k < refOffsets[u + 1]; ++k) {
                    size_t ppo = index2PO[static_cast<size_t>(refEdges[k]) + 1];
                    if (ppo == noEntry) {
                        continue;
                    }
                    if (tryUpdateNewDom(idom, noEntry, entryPO, ppo, newDom)) {
                        break;
                    }
                }
                if (isGCRoot[v] != 0) {
                    tryUpdateNewDom(idom, noEntry, entryPO, entryPO, newDom);
                }
                if (newDom != noEntry && idom[po] != newDom) {
                    idom[po] = newDom;
                    changed = true;
                    for (size_t k2 = childOffsets[u]; k2 < childOffsets[u + 1]; ++k2) {
                        size_t spo = index2PO[static_cast<size_t>(childEdges[k2]) + 1];
                        if (spo != noEntry) {
                            affected[spo] = 1;
                        }
                    }
                }
            }
        }

        for (size_t po = 0; po < poSize; ++po) {
            if (po == entryPO) {
                continue;
            }
            uint32_t v = postOrder[po];
            size_t u = v - 1;
            insRetainedSizes[u] += insShallowSizes[u];
            if (idom[po] != entryPO) {
                uint32_t parent = static_cast<uint32_t>(postOrder[idom[po]]);
                if (parent != 0) {
                    insRetainedSizes[parent - 1] += insRetainedSizes[u];
                }
            }
        }

        for (size_t ci = 0; ci < conIds.size(); ++ci) {
            uint32_t totalShallowSize = 0;
            uint32_t totalRetainedSize = 0;

            for (size_t k = conChildOffsets[ci]; k < conChildOffsets[ci + 1]; ++k) {
                uint32_t child = conChildEdges[k];
                totalShallowSize += insShallowSizes[child];
                totalRetainedSize += insRetainedSizes[child];
            }

            conShallowSizes[ci] = totalShallowSize;
            conRetainedSizes[ci] = totalRetainedSize;
        }
    }

    // DFS Recursively Searches for All Paths (index List)
    void DfsFindAllPaths(uint32_t currNodeIdx,
                        std::vector<uint32_t>& currentPath,
                        std::unordered_set<uint32_t>& visitedNodes,
                        std::vector<std::vector<uint32_t>>& allPaths) {
        if (visitedNodes.count(currNodeIdx)) {
            return;
        }

        visitedNodes.insert(currNodeIdx);
        currentPath.push_back(currNodeIdx);

        if (insIsRoot[currNodeIdx] != 0) {
            allPaths.push_back(currentPath);
        }
        for (size_t k = refOffsets[currNodeIdx]; k < refOffsets[currNodeIdx + 1]; ++k) {
            DfsFindAllPaths(refEdges[k], currentPath, visitedNodes, allPaths);
        }

        currentPath.pop_back();
        visitedNodes.erase(currNodeIdx);
    }

    // Get all paths from a specified node to the root node.
    std::vector<std::vector<uint32_t>> GetAllPathsToRoot(uint32_t nodeIdx)
    {
        std::vector<std::vector<uint32_t>> allPaths;
        std::vector<uint32_t> currentPath;
        std::unordered_set<uint32_t> visitedNodes;
        DfsFindAllPaths(nodeIdx, currentPath, visitedNodes, allPaths);
        return allPaths;
    }

    void CalculateDistance()
    {
        const size_t n = insIds.size();
        std::queue<uint32_t> bfsQueue;
        for (size_t i = 0; i < n; ++i) {
            insDistances[i] = 0;
            if (insIsRoot[i] != 0) {
                insDistances[i] = 1;
                bfsQueue.push(static_cast<uint32_t>(i));
            }
        }

        while (!bfsQueue.empty()) {
            uint32_t currIdx = bfsQueue.front();
            bfsQueue.pop();
            for (size_t k = childOffsets[currIdx]; k < childOffsets[currIdx + 1]; ++k) {
                uint32_t childIdx = childEdges[k];
                if (insDistances[childIdx] == 0) {
                    insDistances[childIdx] = insDistances[currIdx] + 1;
                    bfsQueue.push(childIdx);
                }
            }
        }

        for (size_t ci = 0; ci < conIds.size(); ++ci) {
            for (size_t k = conChildOffsets[ci]; k < conChildOffsets[ci + 1]; ++k) {
                uint32_t child = conChildEdges[k];
                if (conDistances[ci] == 0) {
                    conDistances[ci] = insDistances[child];
                    continue;
                }
                if (insDistances[child] < conDistances[ci]) {
                    conDistances[ci] = insDistances[child];
                }
            }
        }
    }

    void CalculateRawHeapSnapshot()
    {
        auto& rhs = this->rhs;
        this->totalInstanceCount = rhs.nodeCount;
        const size_t n = rhs.nodes.size();

        std::unordered_map<uint32_t, uint32_t> nameOrderMap;

        insIds.resize(n);
        insShallowSizes.resize(n);
        insRetainedSizes.assign(n, 0);
        insNameIdxs.resize(n);
        insTypes.resize(n);
        insRootTypes.resize(n);
        insArrayLens.resize(n);
        insIsRoot.resize(n);
        insIsPinned.resize(n);
        insDistances.assign(n, 0);
        childOffsets.assign(n + 1, 0);
        refOffsets.assign(n + 1, 0);
        childEdges.reserve(rhs.edges.size());

        size_t edgeIndex = 0;
        for (size_t nodeIdx = 0; nodeIdx < n; ++nodeIdx) {
            const auto& node = rhs.nodes[nodeIdx];
            ++nameOrderMap[node.nameIndex];
            insIds[nodeIdx] = node.id;
            insNameIdxs[nodeIdx] = node.nameIndex;
            insShallowSizes[nodeIdx] = node.selfSize;
            insTypes[nodeIdx] = node.type;
            insRootTypes[nodeIdx] = node.rootType;
            insArrayLens[nodeIdx] = node.arrayLen;
            insIsRoot[nodeIdx] = node.IsRoot() ? 1 : 0;
            insIsPinned[nodeIdx] = node.isPinned ? 1 : 0;
            uint32_t validChildren = 0;
            for (uint32_t i = 0; i < node.edgeCount; i++) {
                if (edgeIndex + i >= rhs.edges.size()) break;
                auto toNodeIndex = rhs.edges[edgeIndex + i].toNode;
                if (toNodeIndex >= n) {
                    continue;
                }
                ++validChildren;
                ++refOffsets[toNodeIndex + 1];
            }
            childOffsets[nodeIdx + 1] = validChildren;
            edgeIndex += node.edgeCount;
            if (this->totalSize >= UINT32_MAX - node.selfSize) {
                this->totalSize = UINT32_MAX;
            } else {
                this->totalSize += node.selfSize;
            }
        }

        for (size_t v = 0; v < n; ++v) {
            childOffsets[v + 1] += childOffsets[v];
        }
        for (size_t v = 0; v < n; ++v) {
            refOffsets[v + 1] += refOffsets[v];
        }
        childEdges.resize(childOffsets[n]);
        refEdges.resize(refOffsets[n]);
        std::vector<uint32_t> childCursors(childOffsets.begin(), childOffsets.end() - 1);
        std::vector<uint32_t> refCursors(refOffsets.begin(), refOffsets.end() - 1);

        const size_t classCount = nameOrderMap.size();
        conIds.resize(classCount);
        conDistances.assign(classCount, 0);
        conShallowSizes.assign(classCount, 0);
        conRetainedSizes.assign(classCount, 0);
        conNameIdxs.resize(classCount);
        conChildOffsets.assign(classCount + 1, 0);
        conChildEdges.resize(n);

        uint32_t rank = 0;
        for (auto& entry : nameOrderMap) {
            conIds[rank] = std::hash<std::string>()(rhs.strings[entry.first]);
            conNameIdxs[rank] = entry.first;
            conChildOffsets[rank + 1] = entry.second;
            entry.second = rank;
            ++rank;
        }
        for (size_t c = 0; c < classCount; ++c) {
            conChildOffsets[c + 1] += conChildOffsets[c];
        }
        std::vector<uint32_t> conCursors(conChildOffsets.begin(), conChildOffsets.end() - 1);

        edgeIndex = 0;
        for (size_t nodeIdx = 0; nodeIdx < n; ++nodeIdx) {
            const auto& node = rhs.nodes[nodeIdx];
            uint32_t clsRank = nameOrderMap[node.nameIndex];
            conChildEdges[conCursors[clsRank]++] = static_cast<uint32_t>(nodeIdx);
            for (uint32_t i = 0; i < node.edgeCount; i++) {
                if (edgeIndex + i >= rhs.edges.size()) break;
                auto toNodeIndex = rhs.edges[edgeIndex + i].toNode;
                if (toNodeIndex >= n) {
                    continue;
                }
                childEdges[childCursors[nodeIdx]++] = toNodeIndex;
                refEdges[refCursors[toNodeIndex]++] = static_cast<uint32_t>(nodeIdx);
            }
            edgeIndex += node.edgeCount;
        }

        BuildIdIndex();
        CalculateRetainedSize();
        CalculateDistance();
        std::vector<RawHeapSnapshot::Node>().swap(rhs.nodes);
        std::vector<RawHeapSnapshot::Edge>().swap(rhs.edges);
    }

    InstanceNode CreateInstanceNode(uint32_t index)
    {
        auto insNode = InstanceNode();
        insNode.className = this->rhs.strings[insNameIdxs[index]];
        insNode.id = insIds[index];
        insNode.nodeIndex = index;
        insNode.shallowSize = insShallowSizes[index];
        insNode.retainedSize = insRetainedSizes[index];
        insNode.totalSize = this->totalSize;
        insNode.shallowSizePercent = (this->totalSize > 0) ? 100.0 * insNode.shallowSize / this->totalSize : 0.0;
        insNode.retainedSizePercent = (this->totalSize > 0) ? 100.0 * insNode.retainedSize / this->totalSize : 0.0;
        insNode.distance = insDistances[index];
        RawHeapSnapshot::Node typeNode = {};
        typeNode.type = insTypes[index];
        typeNode.rootType = insRootTypes[index];
        insNode.type = typeNode.TypeString();
        insNode.rootType = typeNode.RootString();
        insNode.arrayLength = insArrayLens[index];
        insNode.childrenCount = childOffsets[index + 1] - childOffsets[index];
        insNode.retainerCount = refOffsets[index + 1] - refOffsets[index];
        return insNode;
    }

    ConstructorNode CreateConstructorNode(size_t ci)
    {
        auto conNode = ConstructorNode();
        conNode.className = this->rhs.strings[conNameIdxs[ci]];
        conNode.childrenCount = conChildOffsets[ci + 1] - conChildOffsets[ci];
        conNode.id = conIds[ci];
        conNode.distance = conDistances[ci];
        conNode.shallowSize = conShallowSizes[ci];
        conNode.retainedSize = conRetainedSizes[ci];
        conNode.totalSize = this->totalSize;
        conNode.shallowSizePercent = (this->totalSize > 0) ? 100.0 * conNode.shallowSize / this->totalSize : 0.0;
        conNode.retainedSizePercent = (this->totalSize > 0) ? 100.0 * conNode.retainedSize / this->totalSize : 0.0;
        conNode.totalInstanceCountPercent =
            (this->totalInstanceCount > 0) ? 100.0 * conNode.childrenCount / this->totalInstanceCount : 0.0;
        return conNode;
    }

    std::vector<ConstructorNode> GetAllConstructorNodes() {
        std::vector<ConstructorNode> conNodes;
        for (size_t ci = 0; ci < conIds.size(); ++ci) {
            conNodes.emplace_back(CreateConstructorNode(ci));
        }
        return conNodes;
    }

    std::vector<std::vector<InstanceNode>> GetNodeRootpaths(uint64_t nodeId, int32_t pathNum) {
        if (pathNum < -1) {
            return {};
        }
        uint32_t idx = FindInsIndex(nodeId);
        if (idx == kNoIndex) {
            return {};
        }
        auto pathList = GetAllPathsToRoot(idx);
        // sort pathList in descending order by retainedSize
        std::sort(pathList.begin(), pathList.end(),
            [this](const std::vector<uint32_t>& a, const std::vector<uint32_t>& b) {
                if (a.empty() || b.empty()) {
                    return false;
                }
                uint32_t aRet = insRetainedSizes[a.back()];
                uint32_t bRet = insRetainedSizes[b.back()];
                if (aRet != bRet) {
                    return aRet > bRet;
                }
                if (a.size() != b.size()) {
                    return a.size() < b.size();
                }
                return false;
            }
        );

        // if pathNum is -1, get all path lists.
        unsigned long num = pathList.size();
        if (pathNum >= 0) {
            unsigned long unsigned_pathNum = static_cast<unsigned long>(pathNum);
            if (unsigned_pathNum < num) {
                num = unsigned_pathNum;
            }
        }
        if (num <= 0) {
            return {};
        }

        // Insert the first n elements.
        std::vector<std::vector<InstanceNode>> result;
        result.reserve(num);
        for (unsigned long i = 0; i < num; ++i) {
            const auto& nodePath = pathList[i];
            std::vector<InstanceNode> insNodePath;
            insNodePath.reserve(nodePath.size());
            for (uint32_t index : nodePath) {
                insNodePath.emplace_back(CreateInstanceNode(index));
            }
            result.push_back(std::move(insNodePath));
        }
        return result;
    }

    std::vector<ConstructorNode> GetRootNodes(std::set<uint8_t>& rootTypes) {
        std::vector<ConstructorNode> conNodes;
        for (size_t ci = 0; ci < conIds.size(); ++ci) {
            auto conNode = CreateConstructorNode(ci);
            for (size_t k = conChildOffsets[ci]; k < conChildOffsets[ci + 1]; ++k) {
                uint32_t index = conChildEdges[k];
                auto it = std::find(rootTypes.begin(), rootTypes.end(), insRootTypes[index]);
                if (it == rootTypes.end()) {
                    continue;
                }
                auto insNode = CreateInstanceNode(index);
                conNode.children.emplace_back(insNode);
            }
            conNode.childrenCount = conNode.children.size();
            if (conNode.childrenCount <= 0) {
                continue;
            }
            conNodes.emplace_back(conNode);
        }
        return conNodes;
    }

    ConstructorNode GetConstructorNode(uint64_t nodeId, uint32_t startIndex, uint32_t length)
    {
        for (size_t ci = 0; ci < conIds.size(); ++ci) {
            if (conIds[ci] != nodeId) {
                continue;
            }
            auto conNode = CreateConstructorNode(ci);
            if (conNode.childrenCount <=0 || length <= 0) {
                return conNode;
            }
            conNode.startPosition = startIndex;
            conNode.endPosition = startIndex + length - 1;
            auto endIndex = conNode.endPosition;
            auto childrenCount = conNode.childrenCount;
            if (endIndex >= childrenCount) {
                endIndex = childrenCount - 1;
            }
            for (uint32_t i = startIndex; i <= endIndex; i++) {
                auto index = conChildEdges[conChildOffsets[ci] + i];
                auto insNode = CreateInstanceNode(index);
                conNode.children.emplace_back(insNode);
            }
            return conNode;
        }
        return ConstructorNode();
    }

    std::vector<ThreadInfo> GetThreadInfos() {
        std::vector<ThreadInfo> threads;
        for (auto& th : rhs.threads) {
            ThreadInfo thread;
            thread.name = th.name;
            thread.id = std::hash<std::string>()(thread.name);
            for (auto& fr : th.frames) {
                ThreadInfo::Frame frame;
                frame.funcName = rhs.strings[fr.funcName];
                frame.id = std::hash<std::string>()(frame.funcName);
                frame.fileName = (fr.fileName < rhs.strings.size()) ? rhs.strings[fr.fileName] : "";
                frame.line = fr.line;
                for (auto index : fr.locals) {
                    frame.locals.emplace_back(CreateInstanceNode(index));
                }
                thread.frames.emplace_back(frame);
            }
            threads.emplace_back(thread);
        }
        return threads;
    }
};

// heapSnapshotID, RawHeapSnapshotData
std::unordered_map<uint64_t, RawHeapSnapshotData> RawHeapSnapshotDatas;

struct PairHash {
    size_t operator()(const std::pair<uint64_t, uint64_t>& key) const {
        size_t h1 = std::hash<uint64_t>{}(key.first);
        size_t h2 = std::hash<uint64_t>{}(key.second);
        return h1 ^ (h2 + 0x9e3779b9 + (h1 << 6) + (h1 >> 2));
    }
};

class ConstructorDiffData {
public:
    uint32_t addedCount;
    uint32_t removedCount;
    uint32_t addedSize;
    uint32_t removedSize;
};

using AllConstructorDiffData = std::unordered_map<std::string, ConstructorDiffData>;

// baseSnapshotId, targetSnapshotId -> AllConstructorDiffData
std::unordered_map<std::pair<uint64_t, uint64_t>, AllConstructorDiffData, PairHash> SnapshotDiffs;

// baseSnapshotId, targetSnapshotId -> std::vector<ConstructorDiffNode>
std::unordered_map<std::pair<uint64_t, uint64_t>, std::vector<ConstructorDiffNode>, PairHash> SnapshotComparison;

bool ParseHeapSnapshotFile(std::string& filePath)
{
    if (!fs::exists(filePath)) {
        return false;
    }
    std::string canonPath = fs::canonical(filePath).generic_string();
    RawHeapSnapshot rhs = {};
    {
        HeapAnalyzer analyzer;
        if (!analyzer.SetData(canonPath)) {
            return false;
        }
        analyzer.SetDeferHeapTablesRelease(true);
        analyzer.SetSkipRetainedPropagation(true);
        if (!analyzer.Analyze(false)) {
            return false;
        }

        // HeapAnalyzer -> RawHeapSnapshot
        rhs = analyzer.GetRawHeapSnapshot();
        analyzer.ReleaseParseTables();
        analyzer.ReleaseSnapshotMetadata();
    }
    if (rhs.nodeCount == 0) {
        return false;
    }
    if (rhs.nodes.size() > UINT32_MAX || rhs.edges.size() > UINT32_MAX) {
        fprintf(stderr, "error: Snapshot '%s' exceeds supported object or reference count.\n",
            canonPath.c_str());
        return false;
    }
    auto hashid = std::hash<std::string>()(canonPath); // fullname
    rhs.hashid = hashid;
    rhs.filePath = canonPath;

    RawHeapSnapshotData rhsd = {};
    rhsd.rhs = std::move(rhs);
    rhsd.CalculateRawHeapSnapshot();
    const bool inserted = RawHeapSnapshotDatas.insert_or_assign(hashid, std::move(rhsd)).second;
    if (!inserted) {
        auto invalidate = [hashid](auto &cache) {
            for (auto it = cache.begin(); it != cache.end();) {
                if (it->first.first == hashid || it->first.second == hashid) {
                    it = cache.erase(it);
                } else {
                    ++it;
                }
            }
        };
        invalidate(SnapshotComparison);
        invalidate(SnapshotDiffs);
    }
    return true;
}

bool ParseHeapSnapshotFiles(std::vector<std::string>& filePaths)
{
    for (auto& fp : filePaths) {
        if (!ParseHeapSnapshotFile(fp)) {
            return false;
        }
    }
    return true;
}

void CleanHeapSnapshotFiles(std::vector<uint64_t> ids)
{
    SnapshotComparison.clear();
    SnapshotDiffs.clear();
    if (ids.empty()) {
        return;
    }

    std::unordered_set<uint64_t> idSet(ids.begin(), ids.end());
    for (auto it = RawHeapSnapshotDatas.begin(); it != RawHeapSnapshotDatas.end(); ) {
        if (idSet.count(it->first)) {
            // erase returns the next valid iterator.
            it = RawHeapSnapshotDatas.erase(it);
        } else {
            ++it;
        }
    }
}

std::vector<HeapSnapshot> QueryAllHeapSnapshot()
{
    std::vector<HeapSnapshot> heapSnapshots;
    for (auto& [id, rhsd] : RawHeapSnapshotDatas) {
        heapSnapshots.emplace_back(HeapSnapshot{rhsd.rhs.hashid, rhsd.rhs.fileSize, rhsd.rhs.filePath});
    }
    return heapSnapshots;
}

uint64_t GetSnapshotIDByFilePath(std::string filePath)
{
    if (!fs::exists(filePath)) {
        return 0;
    }
    std::string canonPath = fs::canonical(filePath).generic_string();
    for (auto& [hashid, rhsd] : RawHeapSnapshotDatas) {
        if (canonPath == rhsd.rhs.filePath) {
            return hashid;
        }
    }
    return std::hash<std::string>()(canonPath);
}

std::vector<ConstructorNode> GetConstructorNodesBySnapshotID(uint64_t id)
{
    auto it = RawHeapSnapshotDatas.find(id);
    if (it == RawHeapSnapshotDatas.end()) {
        return {};
    }

    return it->second.GetAllConstructorNodes();
}

std::vector<std::vector<InstanceNode>> GetNodeRootpaths(uint64_t snapshotId, uint64_t nodeId, int32_t pathNum)
{
    auto it = RawHeapSnapshotDatas.find(snapshotId);
    if (it == RawHeapSnapshotDatas.end()) {
        return {};
    }

    return it->second.GetNodeRootpaths(nodeId, pathNum);
}

/**
 * @brief      Checks if a string contains a keyword
 *
 * @param[in]  name             Class name
 * @param[in]  keyword          Keyword
 * @param[in]  isIgnoreCase     Whether to ignore case
 * @return     true if keyword is contained in name; false otherwise
 */
static bool IsKeywordContained(const std::string& name, const std::string& keyword, bool isIgnoreCase)
{
    if (keyword.empty()) return true;
    if (keyword.size() > name.size()) return false;

    if (!isIgnoreCase) {
        return name.find(keyword) != std::string::npos;
    } else {
        auto caseInsensitiveCharCompare = [](char a, char b) {
            return std::tolower(static_cast<unsigned char>(a)) ==
                   std::tolower(static_cast<unsigned char>(b));
        };

        auto it = std::search(name.begin(), name.end(),
                              keyword.begin(), keyword.end(),
                              caseInsensitiveCharCompare);

        return it != name.end();
    }
}

/**
 * @brief      Query the number of InstanceNodes in a memory snapshot by keyword
 *
 * @param[in]  keyword          Keyword
 * @param[in]  isIgnoreCase     Whether to ignore case
 * @param[in]  snapshotId       ID of snapshot
 * @return     Number of InstanceNodes
 */
uint32_t QuerySnapshotCountOfResults(std::string keyword, bool isIgnoreCase, uint64_t snapshotId)
{
    std::vector<ConstructorNode> constructorNodes = GetConstructorNodesBySnapshotID(snapshotId);

    uint32_t res = 0;
    for (auto& constructorNode : constructorNodes) {
        if (IsKeywordContained(constructorNode.className, keyword, isIgnoreCase)) {
            res += constructorNode.childrenCount;
        }
    }

    return res;
}

/**
 * @brief      Query the number of InstanceDiffNodes in difference between two memory snapshots by keyword
 *
 * @param[in]  keyword          Keyword
 * @param[in]  isIgnoreCase     Whether to ignore case
 * @param[in]  baseId           ID of base snapshot
 * @param[in]  targetId         ID of target snapshot
 * @return     Number of InstanceDiffNodes
 */
uint32_t QueryComparisonCountOfResults(std::string keyword, bool isIgnoreCase, uint64_t baseId, uint64_t targetId)
{
    std::vector<ConstructorDiffNode> constructorDiffNodes = QuerySnapshotComparison(baseId, targetId);

    uint32_t res = 0;
    for (auto& constructorDiffNode : constructorDiffNodes) {
        if (!IsKeywordContained(constructorDiffNode.className, keyword, isIgnoreCase)) {
            continue;
        }
        if (constructorDiffNode.addedCount == 0) {
            res += constructorDiffNode.removedCount;
        } else if (constructorDiffNode.removedCount == 0) {
            res += constructorDiffNode.addedCount;
        } else {
            auto expanded = ExpandConstructorDiffNode(
                baseId, targetId, constructorDiffNode.id, 0,
                constructorDiffNode.addedCount + constructorDiffNode.removedCount);
            res += expanded.childrenCount;
        }
    }

    return res;
}

/**
 * @brief      Query ConstructorNode corresponding to the index in QuerySnapshotCountOfResults
 *
 * @param[in]  keyword          Keyword
 * @param[in]  isIgnoreCase     Whether to ignore case
 * @param[in]  snapshotId       ID of snapshot
 * @param[in]  length           Max length of children list for each ConstructorNode
 * @param[in]  index            Count of InstanceNode
 * @return     ConstructorNode which contains searched InstanceNode
 */
ConstructorNode QuerySnapshotNodeByIndex(std::string keyword, bool isIgnoreCase,
    uint64_t snapshotId, uint32_t length, uint32_t index)
{
    if (index == 0) {
        return ConstructorNode();
    }
    std::vector<ConstructorNode> constructorNodes = GetConstructorNodesBySnapshotID(snapshotId);

    auto curIndex = index - 1;
    for (auto& constructorNode : constructorNodes) {
        if (IsKeywordContained(constructorNode.className, keyword, isIgnoreCase)) {
            if (curIndex < constructorNode.childrenCount) {
                return ExpandConstructorNode(snapshotId, constructorNode.id, curIndex, length);
            }
            curIndex -= constructorNode.childrenCount;
        }
    }

    return ConstructorNode();
}

/**
 * @brief      Query ConstructorDiffNode corresponding to the index in QueryComparisonCountOfResults
 *
 * @param[in]  keyword          Keyword
 * @param[in]  isIgnoreCase     Whether to ignore case
 * @param[in]  baseId           ID of base snapshot
 * @param[in]  targetId         ID of target snapshot
 * @param[in]  length           Max length of children list for each ConstructorDiffNode
 * @param[in]  index            Count of InstanceDiffNode
 * @return     ConstructorDiffNode which contains searched InstanceDiffNode
 */
ConstructorDiffNode QueryComparisonNodeByIndex(std::string keyword, bool isIgnoreCase,
    uint64_t baseId, uint64_t targetId, uint32_t length, uint32_t index)
{
    if (index == 0) {
        return ConstructorDiffNode();
    }
    std::vector<ConstructorDiffNode> constructorDiffNodes = QuerySnapshotComparison(baseId, targetId);

    auto curIndex = index - 1;
    for (auto& constructorDiffNode : constructorDiffNodes) {
        if (!IsKeywordContained(constructorDiffNode.className, keyword, isIgnoreCase)) {
            continue;
        }

        if (constructorDiffNode.addedCount == 0) {
            if (curIndex < constructorDiffNode.removedCount) {
                return ExpandConstructorDiffNode(baseId, targetId, constructorDiffNode.id, curIndex, length);
            }
            curIndex -= constructorDiffNode.removedCount;
        } else if (constructorDiffNode.removedCount == 0) {
            if (curIndex < constructorDiffNode.addedCount) {
                return ExpandConstructorDiffNode(baseId, targetId, constructorDiffNode.id, curIndex, length);
            }
            curIndex -= constructorDiffNode.addedCount;
        } else {
            auto expanded = ExpandConstructorDiffNode(baseId, targetId, constructorDiffNode.id, curIndex, length);
            if (curIndex < expanded.childrenCount) {
                return expanded;
            }
            curIndex -= expanded.childrenCount;
        }
    }

    return ConstructorDiffNode();
}

ConstructorNode ExpandConstructorNode(
    uint64_t snapshotId, uint64_t nodeId, uint32_t startIndex, uint32_t length)
{
    auto it = RawHeapSnapshotDatas.find(snapshotId);
    if (it == RawHeapSnapshotDatas.end()) {
        return {};
    }

    return it->second.GetConstructorNode(nodeId, startIndex, length);
}

void resetSnapshotDiffs(uint64_t baseId, uint64_t targetId)
{
    SnapshotDiffs.clear();
    SnapshotDiffs[{baseId, targetId}] = AllConstructorDiffData();
    SnapshotDiffs[{targetId, baseId}] = AllConstructorDiffData();
}

void updateComparisonCache(const uint64_t baseId, const uint64_t targetId,
    const std::vector<ConstructorDiffNode>& constructorDiffNodes)
{
    const auto keyBaseTarget = std::make_pair(baseId, targetId);
    const auto keyTargetBase = std::make_pair(targetId, baseId);
    if (!SnapshotDiffs.count(keyBaseTarget)) {
        resetSnapshotDiffs(baseId, targetId);
    }
    auto& diffBaseTarget = SnapshotDiffs[keyBaseTarget];
    auto& diffTargetBase = SnapshotDiffs[keyTargetBase];
    for (auto &diffNode: constructorDiffNodes) {
        diffBaseTarget[diffNode.className] = {
            diffNode.addedCount, diffNode.removedCount, diffNode.addedSize, diffNode.removedSize};
        diffTargetBase[diffNode.className] = {
            diffNode.removedCount, diffNode.addedCount, diffNode.removedSize, diffNode.addedSize};
    }
    SnapshotComparison.clear();
    SnapshotComparison[keyBaseTarget] = constructorDiffNodes;
}

bool isSameConstructorNode(const uint64_t baseId, const uint64_t targetId,
    const ConstructorNode& baseNode, const ConstructorNode& targetNode)
{
    bool isSameNode = baseNode.childrenCount == targetNode.childrenCount
        && baseNode.shallowSize == targetNode.shallowSize
        && baseNode.retainedSize == targetNode.retainedSize;
    if (isSameNode) {
        auto baseChildren = ExpandConstructorNode(baseId, baseNode.id, 0, baseNode.childrenCount).children;
        auto targetChildren = ExpandConstructorNode(targetId, targetNode.id, 0, targetNode.childrenCount).children;
        std::unordered_set<uint64_t> childIds;
        for (const auto& child : baseChildren) {
            childIds.emplace(child.id);
        }
        for (const auto& child : targetChildren) {
            if (childIds.find(child.id) == childIds.end()) {
                isSameNode = false;
                break;
            }
        }
    }
    return isSameNode;
}

std::vector<ConstructorDiffNode> QuerySnapshotComparison(uint64_t baseId, uint64_t targetId)
{
    if (auto it = SnapshotComparison.find({baseId, targetId}); it != SnapshotComparison.end()) {
        return it->second;
    }
    std::unordered_set<std::string> allClassNames;
    std::unordered_map<std::string, ConstructorNode> baseConsNodes;
    uint32_t baseTotalSize = 0;
    uint32_t targetTotalSize = 0;
    for (auto& conNode : GetConstructorNodesBySnapshotID(baseId)) {
        baseConsNodes.emplace(conNode.className, conNode);
        allClassNames.emplace(conNode.className);
        baseTotalSize = conNode.totalSize;
    }
    std::unordered_map<std::string, ConstructorNode> targetConsNodes;
    for (auto& conNode : GetConstructorNodesBySnapshotID(targetId)) {
        targetConsNodes.emplace(conNode.className, conNode);
        allClassNames.emplace(conNode.className);
        targetTotalSize = conNode.totalSize;
    }
    std::vector<ConstructorDiffNode> res;
    for (auto& className : allClassNames) {
        auto baseRes = baseConsNodes.find(className);
        auto targetRes = targetConsNodes.find(className);
        if (baseRes != baseConsNodes.end() && targetRes != targetConsNodes.end()) {
            const auto& baseNode = baseRes->second;
            const auto& targetNode = targetRes->second;
            bool isSameNode = isSameConstructorNode(baseId, targetId, baseNode, targetNode);
            if (!isSameNode) {
                ConstructorDiffNode diffNode(baseNode, baseNode.childrenCount, targetNode.childrenCount,
                    baseNode.shallowSize, targetNode.shallowSize, baseTotalSize, targetTotalSize);
                res.emplace_back(diffNode);
            }
        } else if (baseRes != baseConsNodes.end()) {
            auto baseNode = baseRes->second;
            ConstructorDiffNode diffNode(baseNode, baseNode.childrenCount, 0,
                baseNode.shallowSize, 0, baseTotalSize, targetTotalSize);
            res.emplace_back(diffNode);
        } else {
            auto targetNode = targetRes->second;
            ConstructorDiffNode diffNode(targetNode, 0, targetNode.childrenCount,
                0, targetNode.shallowSize, baseTotalSize, targetTotalSize);
            res.emplace_back(diffNode);
        }
    }
    updateComparisonCache(baseId, targetId, res);
    return res;
}

template <typename T>
std::vector<T> getSubRange(const std::vector<T>& vec, size_t index, size_t length)
{
    size_t start = std::min(index, vec.size());
    size_t validLen = std::min(length, vec.size() - start);
    return {vec.begin() + start, vec.begin() + start + validLen};
}

static std::tuple<std::vector<InstanceNode>, std::vector<bool>, uint32_t> buildDiffChildrenAndStates(
    const std::vector<InstanceNode>& baseChildren,
    const std::vector<InstanceNode>& targetChildren,
    uint32_t startIndex, uint32_t length)
{
    std::unordered_set<uint64_t> baseChildIds;
    std::unordered_set<uint64_t> targetChildIds;
    for (auto& child : baseChildren) baseChildIds.emplace(child.id);
    for (auto& child : targetChildren) targetChildIds.emplace(child.id);

    std::vector<InstanceNode> diffNodes;
    std::vector<bool> states;
    for (const auto& node : baseChildren) {
        if (!targetChildIds.count(node.id)) {
            diffNodes.emplace_back(node);
            states.push_back(true);
        }
    }
    for (const auto& node : targetChildren) {
        if (!baseChildIds.count(node.id)) {
            diffNodes.emplace_back(node);
            states.push_back(false);
        }
    }

    return {
        getSubRange(diffNodes, startIndex, length),
        getSubRange(states, startIndex, length),
        static_cast<uint32_t>(diffNodes.size())
    };
}

ConstructorDiffNode ExpandConstructorDiffNode(
    uint64_t baseSnapshotId, uint64_t targetSnapshotId, uint64_t nodeId, uint32_t startIndex, uint32_t length)
{
    ConstructorNode baseNode = ConstructorNode();
    ConstructorNode targetNode = ConstructorNode();
    uint32_t baseTotalSize = 0;
    uint32_t targetTotalSize = 0;
    for (auto& conNode : GetConstructorNodesBySnapshotID(baseSnapshotId)) {
        baseTotalSize = conNode.totalSize;
        if (conNode.id == nodeId) {
            baseNode = conNode;
            break;
        }
    }
    for (auto& conNode : GetConstructorNodesBySnapshotID(targetSnapshotId)) {
        targetTotalSize = conNode.totalSize;
        if (conNode.id == nodeId) {
            targetNode = conNode;
            break;
        }
    }

    bool isBaseValid = (baseNode.id == nodeId);
    bool isTargetValid = (targetNode.id == nodeId);

    uint32_t baseChildrenCount = isBaseValid ? baseNode.childrenCount : 0;
    uint32_t targetChildrenCount = isTargetValid ? targetNode.childrenCount : 0;
    uint32_t baseShallowSize = isBaseValid ? baseNode.shallowSize : 0;
    uint32_t targetShallowSize = isTargetValid ? targetNode.shallowSize : 0;

    std::vector<InstanceNode> children;
    std::vector<bool> childAddedStates;
    uint32_t childrenCount = 0;
    if (isBaseValid && isTargetValid) {
        auto baseChildren = ExpandConstructorNode(
            baseSnapshotId, baseNode.id, 0, baseNode.childrenCount).children;
        auto targetChildren = ExpandConstructorNode(
            targetSnapshotId, targetNode.id, 0, targetNode.childrenCount).children;
        std::tie(children, childAddedStates, childrenCount) = buildDiffChildrenAndStates(
            baseChildren, targetChildren, startIndex, length);
    } else if (isTargetValid) {
        childrenCount = targetNode.childrenCount;
        auto targetChildren = ExpandConstructorNode(
            targetSnapshotId, targetNode.id, 0, targetNode.childrenCount).children;
        children = getSubRange(targetChildren, startIndex, length);
        std::vector<bool> states(targetChildren.size(), false);
        childAddedStates = getSubRange(states, startIndex, length);
    } else {
        childrenCount = baseNode.childrenCount;
        auto baseChildren = ExpandConstructorNode(
            baseSnapshotId, baseNode.id, 0, baseNode.childrenCount).children;
        children = getSubRange(baseChildren, startIndex, length);
        std::vector<bool> states(baseChildren.size(), true);
        childAddedStates = getSubRange(states, startIndex, length);
    }

    ConstructorDiffNode diffNode(
        isBaseValid ? baseNode : targetNode,
        baseChildrenCount,
        targetChildrenCount,
        baseShallowSize,
        targetShallowSize,
        baseTotalSize,
        targetTotalSize
    );
    diffNode.children = children;
    diffNode.childAddedStates = childAddedStates;
    diffNode.childrenCount = childrenCount;
    diffNode.startPosition = startIndex;
    diffNode.endPosition = startIndex + length - 1;
    return diffNode;
}

enum class ExpandDiffType : uint64_t {
    ExpandInstanceDiffNode = 1,
    ExpandDetailDiffNode = 2
};

InstanceDiffNode ExpandDiffNode(
    uint64_t baseSnapshotId, uint64_t targetSnapshotId, uint64_t nodeId,
    uint32_t startIndex, uint32_t length, bool isReference, ExpandDiffType expendDiffType)
{
    bool added = true;
    auto baseSnapshotRes = RawHeapSnapshotDatas.find(baseSnapshotId);
    auto targetSnapshotRes = RawHeapSnapshotDatas.find(targetSnapshotId);
    if (baseSnapshotRes == RawHeapSnapshotDatas.end() || targetSnapshotRes == RawHeapSnapshotDatas.end()) {
        return InstanceDiffNode();
    }
    const auto& baseSnapshot = baseSnapshotRes->second;
    const auto& targetSnapshot = targetSnapshotRes->second;
    if (targetSnapshot.FindInsIndex(nodeId) != RawHeapSnapshotData::kNoIndex) {
        added = false;
    }
    uint32_t addedCount = 0;
    uint32_t removedCount = 0;
    uint32_t addedSize = 0;
    uint32_t removedSize = 0;
    InstanceNode insNode = InstanceNode();
    if (expendDiffType == ExpandDiffType::ExpandInstanceDiffNode) {
        insNode = ExpandInstanceNode(added? baseSnapshotId: targetSnapshotId, nodeId, startIndex, length);
    } else if (expendDiffType == ExpandDiffType::ExpandDetailDiffNode) {
        insNode = ExpandDetailNode(added? baseSnapshotId: targetSnapshotId, nodeId, isReference, startIndex, length);
    }
    bool found = false;
    if (auto item = SnapshotDiffs.find({baseSnapshotId, targetSnapshotId}); item != SnapshotDiffs.end()) {
        auto allConstructorDiffData = item->second;
        if (auto entry = allConstructorDiffData.find(insNode.className); entry != allConstructorDiffData.end()) {
            found = true;
            auto constructorDiffData = entry->second;
            addedCount = constructorDiffData.addedCount;
            removedCount = constructorDiffData.removedCount;
            addedSize = constructorDiffData.addedSize;
            removedSize = constructorDiffData.removedSize;
        }
    } else {
        resetSnapshotDiffs(baseSnapshotId, targetSnapshotId);
    }
    if (!found) {
        for (auto &diffNode : QuerySnapshotComparison(baseSnapshotId, targetSnapshotId)) {
            if (diffNode.className == insNode.className) {
                found = true;
                addedCount = diffNode.addedCount;
                removedCount = diffNode.removedCount;
                addedSize = diffNode.addedSize;
                removedSize = diffNode.removedSize;
                break;
            }
        }
        if (found) {
            SnapshotDiffs[{baseSnapshotId, targetSnapshotId}][insNode.className] =
                {addedCount, removedCount, addedSize, removedSize};
            SnapshotDiffs[{targetSnapshotId, baseSnapshotId}][insNode.className] =
                {removedCount, addedCount, removedSize, addedSize};
        }
    }
    InstanceDiffNode diffNode(insNode, addedCount, removedCount, addedSize, removedSize, added);
    return diffNode;
}

InstanceNode ExpandInstanceNode(
    uint64_t snapshotId, uint64_t nodeId, uint32_t startIndex, uint32_t length, bool needFields, bool needReference)
{
    if (auto item = RawHeapSnapshotDatas.find(snapshotId); item != RawHeapSnapshotDatas.end()) {
        auto& snapshot = item->second;
        uint32_t idx = snapshot.FindInsIndex(nodeId);
        if (idx == RawHeapSnapshotData::kNoIndex) {
            return InstanceNode();
        }
        auto res = snapshot.CreateInstanceNode(idx);
        res.startPosition = startIndex;
        res.endPosition = startIndex + length - 1;
        if (needFields) {
            size_t size = static_cast<size_t>(snapshot.childOffsets[idx + 1]) - snapshot.childOffsets[idx];
            size_t start = std::min<size_t>(startIndex, size);
            size_t validLen = std::min<size_t>(length, size - start);
            for (size_t k = start; k < start + validLen; ++k) {
                uint32_t id = snapshot.childEdges[snapshot.childOffsets[idx] + k];
                if (id >= snapshot.insIds.size()) {
                    continue;
                }
                res.children.emplace_back(ExpandDetailNode(snapshotId, snapshot.insIds[id], false, 0, 0));
            }
        }
        if (needReference) {
            size_t size = static_cast<size_t>(snapshot.refOffsets[idx + 1]) - snapshot.refOffsets[idx];
            size_t start = std::min<size_t>(startIndex, size);
            size_t validLen = std::min<size_t>(length, size - start);
            for (size_t k = start; k < start + validLen; ++k) {
                uint32_t id = snapshot.refEdges[snapshot.refOffsets[idx] + k];
                if (id >= snapshot.insIds.size()) {
                    continue;
                }
                res.retainerNodes.emplace_back(ExpandDetailNode(snapshotId, snapshot.insIds[id], false, 0, 0));
            }
        }
        return res;
    }
    return InstanceNode();
}

InstanceNode ExpandInstanceNode(
    uint64_t snapshotId, uint64_t nodeId, uint32_t startIndex, uint32_t length)
{
    return ExpandInstanceNode(snapshotId, nodeId, startIndex, length, true, true);
}

InstanceDiffNode ExpandInstanceDiffNode(
    uint64_t baseSnapshotId, uint64_t targetSnapshotId, uint64_t nodeId, uint32_t startIndex, uint32_t length)
{
    return ExpandDiffNode(baseSnapshotId, targetSnapshotId, nodeId,
        startIndex, length, false, ExpandDiffType::ExpandInstanceDiffNode);
}

InstanceNode ExpandDetailNode(
    uint64_t snapshotId, uint64_t nodeId, bool isReference, uint32_t startIndex, uint32_t length)
{
    return ExpandInstanceNode(snapshotId, nodeId, startIndex, length, !isReference, isReference);
}

InstanceDiffNode ExpandDetailDiffNode(
    uint64_t baseSnapshotId, uint64_t targetSnapshotId, uint64_t nodeId,
    bool isReference, uint32_t startIndex, uint32_t length)
{
    return ExpandDiffNode(baseSnapshotId, targetSnapshotId, nodeId,
        startIndex, length, isReference, ExpandDiffType::ExpandDetailDiffNode);
}

std::vector<ConstructorNode> GetRootNodesBySnapshotID(uint64_t id, std::set<uint8_t> rootTypes)
{
    if (rootTypes.empty()) {
        return {};
    }

    auto it = RawHeapSnapshotDatas.find(id);
    if (it == RawHeapSnapshotDatas.end()) {
        return {};
    }

    return it->second.GetRootNodes(rootTypes);
}

std::vector<ConstructorDiffNode> GetRootDiffNodesBySnapshotID(
    uint64_t baseSnapshotId, uint64_t targetSnapshotId, std::set<uint8_t> rootTypes)
{
    std::unordered_map<uint64_t, ConstructorDiffNode> allDiffNodes;
    for (auto& conNode : QuerySnapshotComparison(baseSnapshotId, targetSnapshotId)) {
        allDiffNodes.emplace(conNode.id, conNode);
    }
    auto baseRoots = GetRootNodesBySnapshotID(baseSnapshotId, rootTypes);
    auto targetRoots = GetRootNodesBySnapshotID(targetSnapshotId, rootTypes);
    std::vector<ConstructorDiffNode> res;
    std::unordered_map<uint64_t, ConstructorNode> baseRootMap;
    std::unordered_map<uint64_t, ConstructorNode> targetRootMap;
    for (auto& node : baseRoots) baseRootMap.emplace(node.id, node);
    for (auto& node : targetRoots) targetRootMap.emplace(node.id, node);
    for (auto& conNode : baseRoots) {
        if (allDiffNodes.count(conNode.id)) {
            auto node = allDiffNodes.find(conNode.id)->second;
            node.childrenCount += conNode.childrenCount;
            node.children = conNode.children;
            if (targetRootMap.count(conNode.id)) {
                auto targetNode = targetRootMap.find(conNode.id)->second;
                node.children.insert(node.children.end(),
                    make_move_iterator(targetNode.children.begin()),
                    make_move_iterator(targetNode.children.end()));
                node.childrenCount += targetNode.childrenCount;
            }
            res.emplace_back(node);
        }
    }
    for (auto& conNode : targetRoots) {
        if (allDiffNodes.count(conNode.id) && !baseRootMap.count(conNode.id)) {
            auto node = allDiffNodes.find(conNode.id)->second;
            node.childrenCount += conNode.childrenCount;
            node.children = conNode.children;
            res.emplace_back(node);
        }
    }
    return res;
}

std::vector<ThreadInfo> GetThreadInfos(uint64_t snapshotId)
{
    auto it = RawHeapSnapshotDatas.find(snapshotId);
    if (it == RawHeapSnapshotDatas.end()) {
        return {};
    }

    return it->second.GetThreadInfos();
}

} // namespace Cjprof

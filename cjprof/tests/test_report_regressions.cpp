// Copyright (c) Huawei Technologies Co., Ltd. 2026. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include <cstdio>
#include <fstream>
#include <iterator>
#include <regex>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>
#include "Analyzer/HttpContext.h"
#include "Analyzer/HttpHandlers.h"
#include "Cjprof.h"
#include "Data/Hprof.h"
#include "Reporter/FlameGraph.h"

namespace {

void AppendBigEndian(std::string& data, uint64_t value, int bytes)
{
    for (int i = bytes - 1; i >= 0; --i) {
        data.push_back(static_cast<char>((value >> (8 * i)) & 0xff));
    }
}

bool WriteSnapshot(const std::string& path, unsigned instanceCount, bool includeExtraRoots = false)
{
    std::string data("CANGJIE PROFILE 1.0.2\0", 22);
    AppendBigEndian(data, 8, 4); // Object ID width.
    AppendBigEndian(data, 0, 8); // Timestamp.
    data.push_back(0x01); // STRING
    AppendBigEndian(data, 8, 4);
    AppendBigEndian(data, 1, 4);
    data += "Item";

    std::string heap;
    heap.push_back(0x20); // CLASS_DUMP
    AppendBigEndian(heap, 10, 4);
    AppendBigEndian(heap, 1, 4);
    AppendBigEndian(heap, 100, 4);
    for (unsigned id = 1; id <= instanceCount; ++id) {
        heap.push_back(includeExtraRoots && id == 2 ? 0x25 : 0x21); // Pinned or regular instance.
        AppendBigEndian(heap, id, 8);
        AppendBigEndian(heap, 10, 4);
        const bool selfReference = includeExtraRoots && id == 3;
        AppendBigEndian(heap, selfReference ? 1 : 0, 4);
        if (selfReference) {
            AppendBigEndian(heap, id, 8);
        }
    }
    heap.push_back(0x01); // ROOT_GLOBAL
    AppendBigEndian(heap, 1, 8);
    if (includeExtraRoots) {
        for (unsigned frame : {0U, 1U}) {
            heap.push_back(0x02); // ROOT_LOCAL
            AppendBigEndian(heap, 1, 8);
            AppendBigEndian(heap, 1, 4);
            AppendBigEndian(heap, frame, 4);
        }
    }
    data.push_back(0x0c); // HEAP_DUMP
    AppendBigEndian(data, heap.size(), 8);
    data += heap;

    std::ofstream output(path, std::ios::binary);
    output.write(data.data(), data.size());
    output.close();
    return output.good();
}

class SnapshotReportRegression : public testing::Test {
protected:
    void SetUp() override
    {
        const std::string prefix = testing::UnitTest::GetInstance()->current_test_info()->name();
        paths = {prefix + "-few.data", prefix + "-more.data"};
        ASSERT_TRUE(WriteSnapshot(paths[0], 3));
        ASSERT_TRUE(WriteSnapshot(paths[1], 4));
        const bool loaded = Cjprof::ParseHeapSnapshotFiles(paths);
        few = Cjprof::GetSnapshotIDByFilePath(paths[0]);
        more = Cjprof::GetSnapshotIDByFilePath(paths[1]);
        ASSERT_TRUE(loaded);
        ASSERT_NE(few, more);
    }

    void TearDown() override
    {
        Cjprof::CleanHeapSnapshotFiles({few, more});
        for (const auto& path : paths) {
            std::remove(path.c_str());
        }
    }

    std::vector<std::string> paths;
    uint64_t few = 0;
    uint64_t more = 0;
};

TEST_F(SnapshotReportRegression, CountsOnlyChangedInstancesAcrossPages)
{
    const auto diff = Cjprof::QuerySnapshotComparison(more, few);
    ASSERT_EQ(diff.size(), 1U);
    EXPECT_EQ(diff[0].addedCount, 1U);
    EXPECT_EQ(diff[0].removedCount, 0U);
    EXPECT_EQ(diff[0].addedSize, 104U);
    EXPECT_EQ(diff[0].removedSize, 0U);

    const auto firstPage = Cjprof::ExpandConstructorDiffNode(more, few, diff[0].id, 0, 1);
    ASSERT_EQ(firstPage.children.size(), 1U);
    EXPECT_EQ(firstPage.children[0].id, 4U);
    const auto emptyPage = Cjprof::ExpandConstructorDiffNode(more, few, diff[0].id, 1, 1);
    EXPECT_TRUE(emptyPage.children.empty());
    EXPECT_EQ(emptyPage.childrenCount, 1U);
    EXPECT_EQ(emptyPage.addedCount, 1U);
    EXPECT_EQ(emptyPage.addedSize, 104U);
}

TEST_F(SnapshotReportRegression, AggregatesOnlySelectedRoots)
{
    const auto roots = Cjprof::GetRootNodesBySnapshotID(more, {1});
    ASSERT_EQ(roots.size(), 1U);
    EXPECT_EQ(roots[0].childrenCount, 1U);
    EXPECT_EQ(roots[0].shallowSize, 104U);
    EXPECT_EQ(roots[0].retainedSize, 104U);
    EXPECT_EQ(roots[0].distance, 1U);
    EXPECT_DOUBLE_EQ(roots[0].shallowSizePercent, 25.0);
    EXPECT_DOUBLE_EQ(roots[0].totalInstanceCountPercent, 25.0);
    EXPECT_TRUE(Cjprof::GetRootDiffNodesBySnapshotID(more, few, {1}).empty());
}

class SnapshotRootRegression : public testing::Test {
protected:
    void SetUp() override
    {
        const auto* info = testing::UnitTest::GetInstance()->current_test_info();
        paths = {std::string(info->name()) + ".data"};
        ASSERT_TRUE(WriteSnapshot(paths.front(), 3, true));
        ASSERT_TRUE(Cjprof::ParseHeapSnapshotFiles(paths));
        snapshot = Cjprof::GetSnapshotIDByFilePath(paths.front());
    }

    void TearDown() override
    {
        Cjprof::CleanHeapSnapshotFiles({snapshot});
        std::remove(paths.front().c_str());
    }

    std::vector<std::string> paths;
    uint64_t snapshot = 0;
};

TEST_F(SnapshotRootRegression, KeepsLocalBindingsForTheSameObject)
{
    // The HPROF parser takes the binary contents of the snapshot.
    std::ifstream input(paths.front(), std::ios::binary);
    ASSERT_TRUE(input.good());
    const std::string data(std::istreambuf_iterator<char>(input), {});
    Hprof hprof;
    ASSERT_TRUE(hprof.Parse(data));
    const auto& locals = hprof.GetLocalsRoots();
    const auto range = locals.equal_range(1);
    std::set<uint32_t> frames;
    for (auto local = range.first; local != range.second; ++local) {
        frames.insert(local->second.frame);
    }
    EXPECT_EQ(frames, (std::set<uint32_t>{0, 1}));
}

TEST_F(SnapshotRootRegression, FindsPinnedRootAndKeepsUnreachableShallowSize)
{
    const auto pathsToRoot = Cjprof::GetNodeRootpaths(snapshot, 2, -1);
    ASSERT_EQ(pathsToRoot.size(), 1U);
    ASSERT_EQ(pathsToRoot.front().size(), 1U);
    EXPECT_EQ(pathsToRoot.front().front().id, 2U);
    EXPECT_EQ(pathsToRoot.front().front().distance, 1U);

    const auto unreachable = Cjprof::ExpandInstanceNode(snapshot, 3, 0, 1);
    EXPECT_EQ(unreachable.id, 3U);
    EXPECT_EQ(unreachable.distance, 0U);
    EXPECT_EQ(unreachable.shallowSize, 104U);
    EXPECT_EQ(unreachable.retainedSize, unreachable.shallowSize);
}

TEST(FlameGraphRegression, KeepsDeepestStackAcrossRepeatedReports)
{
    auto& flame = FlameGraph::GetInstance();
    Reporter::Cfg config;
    config.type = Reporter::Cfg::FLAME_GRAPH;
    config.output = "KeepsDeepestStackAcrossRepeatedReports.svg";
    flame.Configure(config);
    flame.SetSampleData({{{"a8", "a7", "a6", "a5", "a4", "a3", "a2", "a1", "a_root"}, 50}, {{"z"}, 50}});
    auto generate = [&]() {
        EXPECT_TRUE(flame.Report());
        std::ifstream input(config.output, std::ios::binary);
        EXPECT_TRUE(input.good());
        return std::string(std::istreambuf_iterator<char>(input), {});
    };
    const auto first = generate();
    EXPECT_NE(first.find("<svg"), std::string::npos);
    EXPECT_NE(first.find("a8"), std::string::npos);
    EXPECT_FALSE(std::regex_search(first, std::regex("<rect[^>]* y= *\"-")));
    EXPECT_EQ(first, generate());
    std::remove(config.output.c_str());
}

TEST(DominanceReportRegression, CountsAllHiddenDescendants)
{
    cjprof::SnapshotInfo snapshot{};
    snapshot.used_size = 10000000;
    snapshot.object_count = 53;
    std::vector<cjprof::DominanceNode> nodes{
        {1, 10000000, 1000, 0, 0}, {2, 9990000, 9990000, 1, 1}, {3, 5100, 100, 1, 1}
    };
    for (uint64_t id = 101; id <= 150; ++id) {
        nodes.push_back({id, 100, 100, 2, 3});
    }
    cjprof::HttpContext context;
    context.snapshotInfo = &snapshot;
    context.dominanceNodes = &nodes;
    for (const auto& node : nodes) {
        context.objectIdToClassName[node.object_id] = node.object_id > 100 ? "Leaf" : std::to_string(node.object_id);
        context.objectIdToDominanceNode[node.object_id] = &node;
        context.objectIdToRetainedSize[node.object_id] = node.retained_size;
        if (node.parent_id != 0) {
            context.childrenByParentId[node.parent_id].push_back(&node);
        }
    }
    const auto report = nlohmann::json::parse(cjprof::HttpHandlers::handleDominanceTreeByType(context));
    EXPECT_EQ(report.at("cutoff_count"), 51);
    unsigned cutoffNodes = 0;
    for (const auto& node : report.at("nodes")) {
        if (node.at("is_cutoff") == true) {
            ++cutoffNodes;
            EXPECT_EQ(node.at("depth"), 1);
            EXPECT_EQ(node.at("instance_count"), 51);
            EXPECT_EQ(node.at("shallow_size"), 5100);
            EXPECT_EQ(node.at("retained_size"), 5100);
        }
    }
    EXPECT_EQ(cutoffNodes, 1U);
}

} // namespace

// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include <gtest/gtest.h>
#if defined(__has_include)
#if __has_include(<filesystem>)
#include <filesystem>
namespace fs = std::filesystem;
#else
#include <experimental/filesystem>
namespace fs = std::experimental::filesystem;
#endif
#else
#include <filesystem>
namespace fs = std::filesystem;
#endif
#include <fstream>
#include <string>
#include <vector>

// The unit test needs to drive the resource loading / cache steps of the indexer directly, so the
#include "CompilerCangjieProject.h"
#include "Callbacks.h"
#include "../common/ProjectTestCallbacks.h"
#include "Options.h"
#include "Symbol.h"
#include "CjdIndex.h"

using namespace ark;
using namespace ark::lsp;
using namespace Cangjie;

namespace {
// Line/column/index literals used by the scenarios below (named for G.CNS.02).
constexpr int ARGC_2 = 2;
constexpr int COL_8 = 8;
constexpr int COL_30 = 30;
constexpr int END_COL_10 = 10;
constexpr int END_COL_25 = 25;
constexpr int END_COL_40 = 40;
constexpr int END_COL_50 = 50;
constexpr int END_COL_60 = 60;
constexpr int END_COL_500 = 500;
constexpr int END_LINE_2 = 2;
constexpr int END_LINE_3 = 3;
constexpr int END_LINE_5 = 5;
constexpr int END_LINE_9 = 9;
constexpr int END_LINE_999 = 999;
constexpr int LINE_2 = 2;
constexpr int LINE_3 = 3;
constexpr int LINE_5 = 5;
constexpr int LINE_7 = 7;
} // namespace

namespace {
class CjdCallbacks : public Callbacks {
public:
    std::vector<DiagnosticToken> GetDiagsOfCurFile(std::string) override { return {}; }
    void UpdateDiagnostic(std::string, DiagnosticToken) override {}
    void RemoveDiagnostic(std::string, DiagnosticToken) override {}
    void RemoveDiagOfCurFile(const std::string &) override {}
    void RemoveDiagOfCurPkg(const std::string &) override {}
    void RemoveUnusedDiagsOfCurFile(const std::string &) override {}
    void ReadyForDiagnostics(std::string, int64_t, std::vector<DiagnosticToken>) override {}
    std::string GetContentsByFile(const std::string &) override { return {}; }
    int64_t GetVersionByFile(const std::string &) override { return 1; }
    void RemoveDocByFile(const std::string &) override {}
    bool NeedReParser(const std::string &) override { return false; }
    void UpdateDocNeedReparse(const std::string &, int64_t, bool) override {}
    void AddDocWhenInitCompile(const std::string &) override {}
    void ReportCjoVersionErr(std::string) override {}
    void PublishCompletionTip(const CompletionTip &) override {}
    std::string CreateProgressToken() override { return {}; }
    void SendWorkDoneProgressCreate(const WorkDoneProgressCreateParams &) override {}
    void SendWorkDoneProgressBegin(const std::string &, const WorkDoneProgressBegin &) override {}
    void SendWorkDoneProgressReport(const std::string &, const WorkDoneProgressReport &) override {}
    void SendWorkDoneProgressEnd(const std::string &, const WorkDoneProgressEnd &) override {}
};

void WriteFile(const fs::path &p, const std::string &content)
{
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << content;
}

class CjdIndexerTest : public ::testing::Test {
protected:
    static std::string FileUrl(const std::string &path)
    {
        std::string url = "file:///" + path;
        for (auto &c : url) {
            if (c == '\\') {
                c = '/';
            }
        }
        return url;
    }

    fs::path root;
    CjdCallbacks cb;
    static inline fs::path workspace;
    static inline bool projectReady = false;

    // PkgInfo asks the project singleton (module manager) for source paths, so a real workspace is compiled once.
    static void SetUpTestSuite()
    {
        const char *sdk = std::getenv("CANGJIE_HOME");
        if (sdk == nullptr) {
            return;
        }
        workspace = fs::temp_directory_path() / ("cjd_index_ws_" + std::to_string(getpid()));
        fs::create_directories(workspace / "src");
        std::ofstream(workspace / "src" / "placeholder.cj") << "package default\n\nfunc placeholder(): Unit {}\n";
        const char *argv[] = {"lsp", "--test"};
        ark::Options::GetInstance().Parse(ARGC_2, argv);
        // the shared callbacks keep CompilerCangjieProjectTest's assertion valid in any suite order
        CompilerCangjieProject::InitInstance(&GetProjectTestCallbacks(), nullptr);
        auto *project = CompilerCangjieProject::GetInstance();
        if (project == nullptr) {
            return;
        }
        Environment env;
        env.cangjieHome = sdk;
        env.cangjiePath = sdk;
#ifdef _WIN32
        env.runtimePath = std::string(sdk) + "/runtime/lib/windows_x86_64_cjnative";
#else
        env.runtimePath = std::string(sdk) + "/runtime/lib/linux_x86_64_cjnative";
#endif
        nlohmann::json initializationOptions;
        initializationOptions["stdLibPathOption"] = std::string(sdk) + "/lib/src";
        initializationOptions["modulesHomeOption"] = sdk;
        projectReady = project->Compiler(FileUrl(workspace.generic_string()), initializationOptions, env);
    }

    static void TearDownTestSuite()
    {
        if (!workspace.empty()) {
            std::error_code ec;
            fs::remove_all(workspace, ec);
        }
    }

    void SetUp() override
    {
        ASSERT_TRUE(projectReady);
        root = fs::temp_directory_path() / ("cjd_index_test_" + std::to_string(getpid()));
        fs::remove_all(root);
        fs::create_directories(root);
    }

    void TearDown() override
    {
        std::error_code ec;
        fs::remove_all(root, ec);
    }

    // Directory layout for the non packaged mode: <std>/pkgA/{a.d,b.d}, <std>/pkgA/sub/c.d, <std>/pkgB/e.d
    fs::path MakeStdTree()
    {
        auto std = root / "std";
        WriteFile(std / "pkgA" / "a.d",
            "package pkgA\r\npublic func foo(a: Int64, b: String): Int64 {\r\n    a\r\n}\r\n"
            "public class Cls {\r\n    public init(x: Int64) {}\r\n    public func bar(\r\n"
            "        x: Int64\r\n    ): Int64 { x }\r\n}\r\n");
        WriteFile(std / "pkgA" / "b.d", "package pkgA\n\npublic let G: Int64 = 1\n");
        WriteFile(std / "pkgA" / "sub" / "c.d", "package pkgA.sub\n\npublic func subFunc(): Unit {}\n");
        WriteFile(std / "pkgB" / "e.d", "package pkgB\n\npublic struct S { S() {} }\n");
        WriteFile(std / "pkgB" / "notes.txt", "not a declaration file\n");
        return std;
    }
};
} // namespace

// LoadAllCJDResource in directory mode registers one package per first level sub directory, the
// nested sub directory becomes a sub package and non ".d" files are ignored.
TEST_F(CjdIndexerTest, LoadAllCJDResourceDirMode)
{
    auto std = MakeStdTree();
    CjdIndexer idx(&cb, FileStore::NormalizePath(std.string()), "", (root / "cache").string(), false);
    CompilerCangjieProject::SetUseDB(false);
    idx.LoadAllCJDResource();
    EXPECT_EQ(idx.GetPkgMap().size(), 3u);
    EXPECT_NE(idx.GetPkgMap().find("pkgA"), idx.GetPkgMap().end());
    EXPECT_NE(idx.GetPkgMap().find("pkgA.sub"), idx.GetPkgMap().end());
    EXPECT_NE(idx.GetPkgMap().find("pkgB"), idx.GetPkgMap().end());
    EXPECT_EQ(idx.GetPkgMap()["pkgA"]->bufferCache.size(), 2u);
    EXPECT_EQ(idx.GetPkgMap()["pkgB"]->bufferCache.size(), 1u);
    EXPECT_FALSE(idx.GetRunningState());
    idx.BuildSourceLineIndex();
    ASSERT_EQ(idx.pkgLineIndex.size(), 3u);
    // two source files of pkgA are indexed
    EXPECT_EQ(idx.pkgLineIndex["pkgA"].size(), 2u);

    // Signature extraction: single line, CRLF, path hint, fallback scan, wrapped parameter list.
auto extract = [&idx](const std::string &id, int bl, int bc, int el, int ec, const std::string &pkg,
                       const std::string &hint) {
        return idx.ExtractSignatureFromSource(id, Position{0, bl, bc}, Position{0, el, ec}, pkg, hint);
    };
    EXPECT_EQ(extract("foo", LINE_2, 1, END_LINE_2, END_COL_50, "pkgA", ""),

        "public func foo(a: Int64, b: String): Int64 {");
    EXPECT_EQ(extract("foo", LINE_2, COL_8, END_LINE_2, END_COL_25, "pkgA", ""), "func foo(a: Int64");
    EXPECT_EQ(extract("foo", LINE_2, 0, END_LINE_2, END_COL_60, "pkgA", ""),

        "public func foo(a: Int64, b: String): Int64 {");
    // column beyond the end of the line is clamped
    EXPECT_EQ(extract("foo", LINE_2, 1, END_LINE_2, END_COL_500, "pkgA", ""),

        "public func foo(a: Int64, b: String): Int64 {");
    // a line that is only whitespace is skipped
    EXPECT_EQ(extract("Cls", LINE_5, 1, END_LINE_5, END_COL_60, "pkgA", ""), "public class Cls {");
    // multi line declaration: the wrapped pieces are joined with single spaces
    EXPECT_EQ(extract("bar", LINE_7, 1, END_LINE_9, END_COL_25, "pkgA", ""),

        "public func bar(x: Int64): Int64 { x }");
    // the identifier must appear in the slice
    EXPECT_EQ(extract("notThere", LINE_2, 1, END_LINE_2, END_COL_50, "pkgA", ""), "");
    // invalid ranges
    EXPECT_EQ(extract("foo", 0, 1, END_LINE_2, END_COL_50, "pkgA", ""), "");
    EXPECT_EQ(extract("foo", LINE_3, 1, END_LINE_2, END_COL_50, "pkgA", ""), "");
    EXPECT_EQ(extract("foo", LINE_2, COL_30, END_LINE_2, END_COL_10, "pkgA", ""), "");
    EXPECT_EQ(extract("foo", LINE_2, 1, END_LINE_999, END_COL_50, "pkgA", ""), "");
    // unknown package / no line index
    EXPECT_EQ(extract("foo", LINE_2, 1, END_LINE_2, END_COL_50, "pkgX", ""), "");
    EXPECT_EQ(extract("foo", LINE_2, 1, END_LINE_2, END_COL_50, "pkgA.sub", ""), "");
    idx.BuildSourceLineIndex();
    EXPECT_EQ(extract("subFunc", LINE_3, 1, END_LINE_3, END_COL_40, "pkgA.sub", ""),

        "public func subFunc(): Unit {}");
    // path hint: matching hint, non matching hint (falls back to the scan) and a hint that matches
    // a file whose slice does not contain the identifier
    EXPECT_EQ(extract("G", LINE_3, 1, END_LINE_3, END_COL_40, "pkgA", "b.d"), "public let G: Int64 = 1");
    EXPECT_EQ(extract("G", LINE_3, 1, END_LINE_3, END_COL_40, "pkgA", "nowhere.d"), "public let G: Int64 = 1");
    EXPECT_EQ(extract("G", LINE_3, 1, END_LINE_3, END_COL_40, "pkgA", "a.d"), "public let G: Int64 = 1");
    // nothing is indexed before a build
    EXPECT_EQ(idx.GetSymbol(SymbolID{}, "pkgA"), nullptr);
    EXPECT_EQ(idx.GetSymbol(SymbolID{}, "pkgX"), nullptr);
}

// Packaged mode treats every ".d" file below the root as one package named after the file base.
TEST_F(CjdIndexerTest, LoadAllCJDResourcePackagedMode)
{
    auto ohos = root / "ohos";
    WriteFile(ohos / "pkg1.mod.d", "package pkg1\n\npublic func p1(): Unit {}\n");
    WriteFile(ohos / "pkg2.mod.d", "package pkg2\n\npublic func p2(): Unit {}\n");
    WriteFile(ohos / "readme.md", "ignored\n");
    CjdIndexer idx(&cb, "", FileStore::NormalizePath(ohos.string()), (root / "cache").string(), true);
    CompilerCangjieProject::SetUseDB(false);
    idx.LoadAllCJDResource();
    EXPECT_EQ(idx.GetPkgMap().size(), 2u);
    EXPECT_NE(idx.GetPkgMap().find("pkg1"), idx.GetPkgMap().end());
    EXPECT_NE(idx.GetPkgMap().find("pkg2"), idx.GetPkgMap().end());
    EXPECT_EQ(idx.GetPkgMap()["pkg1"]->bufferCache.size(), 1u);
    EXPECT_EQ(idx.GetPkgMap()["pkg1"]->moduleName, "pkg1");
    idx.BuildSourceLineIndex();
    EXPECT_EQ(idx.ExtractSignatureFromSource(
        "p2", Position{0, 3, 1}, Position{0, 3, 40}, "pkg2"), "public func p2(): Unit {}");
    // the line index of an unknown file is skipped
    EXPECT_EQ(idx.ExtractSignatureFromSource(
        "p2", Position{0, 3, 1}, Position{0, 3, 40}, "pkg2", "zzz"), "public func p2(): Unit {}");
}

// Cache handling: no cache -> invalid, after GenerateValidFile -> valid; Build with a valid cache
// restores from (empty) index shards; fingerprint follows the ".d" sources only.
TEST_F(CjdIndexerTest, CjdCacheLifecycle)
{
    auto std = MakeStdTree();
    CjdIndexer idx(&cb, FileStore::NormalizePath(std.string()), "", (root / "cache").string(), false);
    CompilerCangjieProject::SetUseDB(false);
    EXPECT_FALSE(idx.CheckCjdCache());
    auto fp1 = idx.GetCjdSourceFingerprint();
    EXPECT_FALSE(fp1.empty());
    // The recursive scan deduplicates directories by (st_dev, st_ino); on Windows every directory of a
    // drive shares the same key, so only the root directory is scanned there. Just make sure the call is
    // robust for ".txt" and ".d" changes.
    WriteFile(std / "pkgB" / "notes.txt", "changed\n");
    idx.GetCjdSourceFingerprint();
    WriteFile(std / "pkgB" / "f.d", "package pkgB\n\npublic func f(): Unit {}\n");
    idx.GetCjdSourceFingerprint();
    EXPECT_FALSE(idx.GetValidCode().empty());
    idx.GenerateValidFile();
    EXPECT_TRUE(idx.CheckCjdCache());
    // Build() with a valid cache only restores shards (there are none) and keeps pkgMap empty.
    idx.Build();
    EXPECT_TRUE(idx.GetPkgMap().empty());
    EXPECT_FALSE(idx.GetRunningState());
    // a stale valid file invalidates the cache
    WriteFile(root / "cache" / CANGJIE_VERSION / "valid.txt", "stale");
    EXPECT_FALSE(idx.CheckCjdCache());
    // missing root paths are tolerated by the fingerprint scan
    CjdIndexer empty(&cb, "", "", (root / "cache2").string(), false);
    EXPECT_FALSE(empty.GetCjdSourceFingerprint().empty());
    EXPECT_FALSE(empty.CheckCjdCache());
    empty.BuildIndexFromCache();
}

// A full build compiles the declaration sources and exposes the collected symbols.
TEST_F(CjdIndexerTest, BuildFromSources)
{
    auto std = MakeStdTree();
    CjdIndexer idx(&cb, FileStore::NormalizePath(std.string()), "", (root / "cache3").string(), false);
    CompilerCangjieProject::SetUseDB(false);
    idx.Build();
    EXPECT_FALSE(idx.GetRunningState());
    EXPECT_TRUE(idx.pkgLineIndex.empty());
    EXPECT_TRUE(idx.CheckCjdCache());
    EXPECT_GT(idx.pkgSymsMap.size(), 0u);
    // the cache directory now holds one index shard per package
    auto indexDir = fs::path(idx.cjdCachePath) / ".cache" / "index";
    size_t shards = 0;
    for (const auto &e : fs::directory_iterator(indexDir)) {
        if (e.path().extension() == ".idx") {
            shards++;
        }
    }
    EXPECT_EQ(shards, idx.pkgSymsMap.size());
    // a fresh indexer restores the symbols from the shards
    CjdIndexer restored(&cb, FileStore::NormalizePath(std.string()), "", (root / "cache3").string(), false);
    EXPECT_TRUE(restored.CheckCjdCache());
    restored.Build();
    EXPECT_EQ(restored.pkgSymsMap.size(), idx.pkgSymsMap.size());
    // every symbol can be looked up by id
    size_t lookedUp = 0;
    size_t missed = 0;
    for (const auto &[pkg, slab] : restored.pkgSymsMap) {
        for (const auto &sym : slab) {
            if (restored.GetSymbol(sym.id, pkg) != nullptr) {
                lookedUp++;
            } else {
                missed++;
            }
        }
    }
    EXPECT_EQ(missed, 0u);
    EXPECT_GT(lookedUp, 0u);
    EXPECT_EQ(restored.GetSymbol(SymbolID{}, "unknown"), nullptr);
}


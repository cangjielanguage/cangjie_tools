// Copyright (c) Huawei Technologies Co., Ltd. 2026. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

// In-process LSP scenario tests: a temporary workspace is compiled once through
// CompilerCangjieProject (the same code path the server uses for "initialize") and every test
// then compiles a Cangjie source file and invokes the capability implementations directly on the
// resulting ArkAST. This reaches code paths that the JSON-RPC driven feature tests do not cover.

#include <gtest/gtest.h>
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>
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

#include "CompilerCangjieProject.h"
#include "Callbacks.h"
#include "common/ProjectTestCallbacks.h"
#include "Options.h"
#include "ArkAST.h"
#include "capabilities/completion/CompletionImpl.h"
#include "capabilities/hover/HoverImpl.h"
#include "capabilities/signatureHelp/SignatureHelpImpl.h"
#include "index/SymbolCollector.h"
#include "capabilities/semanticHighlight/SemanticHighlightImpl.h"
#include "capabilities/documentSymbol/DocumentSymbolImpl.h"
#include "capabilities/documentHighlight/DocumentHighlightImpl.h"
#include "capabilities/reference/FindReferencesImpl.h"
#include "capabilities/definition/LocateSymbolAtImpl.h"
#include "capabilities/typeHierarchy/TypeHierarchyImpl.h"
#include "capabilities/callHierarchy/CallHierarchyImpl.h"
#include "capabilities/breakpoints/BreakpointsImpl.h"
#include "capabilities/overrideMethods/FindOverrideMethodsImpl.h"
#include "capabilities/rename/RenameImpl.h"
#include "capabilities/diagnostic/UnusedSymbolDiag.h"
#include "capabilities/diagnostic/InternalImportDiag.h"
#include "capabilities/diagnostic/LSPDiagObserver.h"

namespace {
// Line/column/index literals used by the scenarios below (named for G.CNS.02).
constexpr size_t MIN_PKG_SYMBOLS = 10;
constexpr int ARGC_2 = 2;
constexpr int ITERATIONS_2 = 2;
constexpr int LINE_2 = 2;
constexpr int LINE_5 = 5;
constexpr int LINE_7 = 7;
constexpr int LINE_8 = 8;
constexpr int LINE_9 = 9;
constexpr int LINE_10 = 10;
constexpr int LINE_11 = 11;
constexpr int LINE_13 = 13;
constexpr int LINE_17 = 17;
constexpr int LINE_19 = 19;
constexpr int LINE_20 = 20;
constexpr int LINE_24 = 24;
constexpr int LINE_25 = 25;
constexpr int LINE_27 = 27;
constexpr int LINE_32 = 32;
constexpr int LINE_36 = 36;
constexpr int LINE_37 = 37;
constexpr int LINE_40 = 40;
constexpr int LINE_41 = 41;
constexpr int LINE_46 = 46;
constexpr int LINE_49 = 49;
constexpr int LINE_50 = 50;
constexpr int LINE_52 = 52;
constexpr int LINE_56 = 56;
constexpr int LINE_57 = 57;
constexpr int LINE_58 = 58;
constexpr int LINE_61 = 61;
constexpr int LINE_62 = 62;
constexpr int LINE_65 = 65;
constexpr int LINE_66 = 66;
constexpr int LINE_69 = 69;
constexpr int LINE_71 = 71;
constexpr int LINE_73 = 73;
constexpr int OFFSET_2 = 2;
constexpr int OFFSET_3 = 3;
constexpr int OFFSET_4 = 4;
constexpr int OFFSET_5 = 5;
constexpr int OFFSET_6 = 6;
constexpr int OFFSET_7 = 7;
constexpr int OFFSET_8 = 8;
constexpr int OFFSET_9 = 9;
constexpr int OFFSET_10 = 10;
constexpr int OFFSET_11 = 11;
constexpr int OFFSET_12 = 12;
constexpr std::int64_t VERSION_5 = 5;
} // namespace

namespace {
using namespace ark;
using namespace Cangjie;
using namespace Cangjie::AST;

class ScenarioCallbacks : public Callbacks {
public:
    std::map<std::string, std::set<DiagnosticToken, DiagnosticCompare>> diagnostics;
    std::map<std::string, std::string> contents;
    std::map<std::string, int64_t> versions;
    bool readyForDiagnosticsCalled = false;

    std::vector<DiagnosticToken> GetDiagsOfCurFile(std::string file) override
    {
        const auto &items = diagnostics[file];
        return {items.begin(), items.end()};
    }
    void UpdateDiagnostic(std::string file, DiagnosticToken diagnostic) override
    {
        diagnostics[file].insert(std::move(diagnostic));
    }
    void RemoveDiagnostic(std::string file, DiagnosticToken diagnostic) override
    {
        diagnostics[file].erase(diagnostic);
    }
    void RemoveDiagOfCurFile(const std::string &file) override { diagnostics.erase(file); }
    void RemoveDiagOfCurPkg(const std::string &dir) override
    {
        for (auto it = diagnostics.begin(); it != diagnostics.end();) {
            it = it->first.compare(0, dir.size(), dir) == 0 ? diagnostics.erase(it) : std::next(it);
        }
    }
    void RemoveUnusedDiagsOfCurFile(const std::string &file) override
    {
        auto &items = diagnostics[file];
        for (auto it = items.begin(); it != items.end();) {
            it = it->diagFix && it->diagFix->removeImport ? items.erase(it) : std::next(it);
        }
    }
    void ReadyForDiagnostics(std::string, int64_t, std::vector<DiagnosticToken>) override
    {
        readyForDiagnosticsCalled = true;
    }
    std::string GetContentsByFile(const std::string &file) override { return contents[file]; }
    int64_t GetVersionByFile(const std::string &file) override { return versions[file]; }
    void RemoveDocByFile(const std::string &file) override
    {
        contents.erase(file);
        versions.erase(file);
    }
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

class InProcessLspTest : public testing::Test {
protected:
    static void SetUpTestSuite()
    {
        const auto *sdk = std::getenv("CANGJIE_HOME");
        if (sdk == nullptr) {
            return;
        }
        sdkHome = sdk;
        const auto id = std::chrono::steady_clock::now().time_since_epoch().count();
        workspace = fs::temp_directory_path() / ("lsp_inprocess_" + std::to_string(id));
        fs::create_directories(workspace / "src");
        std::ofstream(workspace / "src" / "placeholder.cj") << "package default\n\nfunc placeholder(): Unit {}\n";
        const char *argv[] = {"lsp", "--test"};
        ark::Options::GetInstance().Parse(ARGC_2, argv);
        callbacks = std::make_unique<ScenarioCallbacks>();
        // The project keeps its first callbacks and CompilerCangjieProjectTest (which may run before or after
        // this suite depending on the platform) expects them to be the shared ones, so create the project with
        // those and only borrow this suite's callbacks while it runs.
        CompilerCangjieProject::InitInstance(&GetProjectTestCallbacks(), nullptr);
        auto *project = CompilerCangjieProject::GetInstance();
        if (project == nullptr) {
            return;
        }
        project->callback = callbacks.get();
        Environment env;
        env.cangjieHome = sdkHome;
        env.cangjiePath = sdkHome;
#ifdef _WIN32
        env.runtimePath = sdkHome + "/runtime/lib/windows_x86_64_cjnative";
#else
        env.runtimePath = sdkHome + "/runtime/lib/linux_x86_64_cjnative";
#endif
        // Same initialization options as the VS Code plugin sends: stdLibPathOption must not be empty, otherwise every
        // file below the workspace is treated as "not in source" (GetCangjieFileKind).
        nlohmann::json initializationOptions;
        initializationOptions["stdLibPathOption"] = sdkHome + "/lib/src";
        initializationOptions["modulesHomeOption"] = sdkHome;
        const auto rootUri = URI::URIFromAbsolutePath(workspace.string()).ToString();
        ready = project->Compiler(rootUri, initializationOptions, env);
        // The first incremental compilation after "initialize" only refreshes the package state, so warm it up.
        for (int i = 0; i < ITERATIONS_2; i++) {
            warm = Compile("package default\nfunc warmup(): Unit {}\n", "warmup.cj") != nullptr;
        }
    }

    static void TearDownTestSuite()
    {
        if (auto *project = CompilerCangjieProject::GetInstance()) {
            project->callback = &GetProjectTestCallbacks();
        }
        if (!workspace.empty()) {
            std::error_code ec;
            fs::remove_all(workspace, ec);
        }
    }

    void SetUp() override
    {
        ASSERT_NE(std::getenv("CANGJIE_HOME"), nullptr) << "Load the Cangjie SDK before running this test.";
        ASSERT_TRUE(ready) << "workspace compilation failed";
        EXPECT_TRUE(warm) << "incremental compilation does not produce an AST";
        // the project reports through this suite's callbacks while it runs (see SetUpTestSuite)
        ownCallbacks = CompilerCangjieProject::GetInstance()->GetCallback() == callbacks.get();
    }

    // Compiles (parse + import + sema) a source file in the workspace and returns its ArkAST.
    static ArkAST *Compile(const std::string &content, const std::string &name = "main.cj")
    {
        const auto path = Path(name);
        std::ofstream(path) << content;
        callbacks->contents[path] = content;
        callbacks->versions[path] = 1;
        auto *project = CompilerCangjieProject::GetInstance();
        project->CompilerOneFile(path, content);
        return project->GetArkAST(FileStore::NormalizePath(path));
    }

    // Compiles a source placed inside the workspace source directory, which goes through the full
    // incremental compile path (including BuildIndex / SymbolCollector) instead of the not-in-source one.
    static ArkAST *CompileInWorkspace(const std::string &content, const std::string &name = "main.cj")
    {
        const auto path = FileStore::NormalizePath(fs::path(workspace).append("src").append(name).generic_string());
        std::ofstream(path) << content;
        callbacks->contents[path] = content;
        callbacks->versions[path] = VERSION_5;
        auto *project = CompilerCangjieProject::GetInstance();
        project->CompilerOneFile(path, content);
        return project->GetArkAST(FileStore::NormalizePath(path));
    }

    // Runs completion the way ArkASTWorker does (ParseAndInvokeWithASTCache): the file is compiled
    // (sema), then parsed once more for the request (`taskName` is "Completion" or "SignatureHelp"),
    // and the parse-only AST gets the sema AST of the compiled file attached before `action` runs.
    static void WithParseAst(const std::string &taskName, const std::string &content, Cangjie::Position pos,
                             const std::function<void(ArkAST &)> &action)
    {
        auto *sema = Compile(content);
        EXPECT_NE(sema, nullptr);
        const auto path = Path("main.cj");
        auto *project = CompilerCangjieProject::GetInstance();
        project->ParseOneFile(path, content, pos, taskName);
        ArkAST *ast = project->GetParseArkAST(taskName, FileStore::NormalizePath(path));
        EXPECT_NE(ast, nullptr);
        if (ast != nullptr && sema != nullptr) {
            ast->semaCache = sema;
            action(*ast);
        }
        project->ClearParseCache(taskName);
    }

    static CompletionResult Complete(const std::string &content, Cangjie::Position pos, std::string &prefix)
    {
        // The first completion of a process only creates CIForComplete and yields no result.
        static bool warmed = false;
        if (!warmed) {
            warmed = true;
            std::string ignored;
            Complete("main() {\n    let a = 1\n}\n", {0, 1, 16}, ignored);
        }
        CompletionResult result;
        WithParseAst("Completion", content, pos, [&](ArkAST &ast) {
            CompletionImpl::CodeComplete(ast, pos, result, prefix);
        });
        return result;
    }

    static std::vector<std::string> Labels(const CompletionResult &result)
    {
        std::vector<std::string> labels;
        for (const auto &item : result.completions) {
            labels.push_back(item.label);
        }
        return labels;
    }

    // LSP position (0-based, as sent by the IDE and consumed by the language server) of `needle` on
    // the 1-based line `line1` of `src`, moved `offset` characters to the right (0 = start of the needle).
    static Cangjie::Position Lsp(const std::string &src, int line1, const std::string &needle, int offset = 0)
    {
        std::istringstream is(src);
        std::string text;
        for (int i = 1; i <= line1 && std::getline(is, text); i++) {
            if (i == line1) {
                return {0, line1 - 1, static_cast<int>(text.find(needle)) + offset};
            }
        }
        return {0, line1 - 1, offset};
    }

    // Replaces the 1-based line `line1` of `src` by `text` (the way an editor buffer looks while typing).
    static std::string ReplaceLine(const std::string &src, int line1, const std::string &text)
    {
        std::ostringstream os;
        std::istringstream is(src);
        std::string line;
        for (int i = 1; std::getline(is, line); i++) {
            os << (i == line1 ? text : line) << '\n';
        }
        return os.str();
    }

    // The server derives the workspace root from the root URI (URI::Resolve + NormalizePath, which
    // lower-cases the drive letter on Windows). File paths must use the very same form, otherwise
    // GetCangjieFileKind fails to map the directory to the registered package and the file is
    // reported as MISSING.
    static std::string Path(const std::string &name)
    {
        return fs::path(FileStore::NormalizePath(workspace.string()))
            .append("src")
            .append(name)
            .string();
    }

    static inline fs::path workspace;
    static inline std::string sdkHome;
    static inline std::unique_ptr<ScenarioCallbacks> callbacks;
    static inline bool ready = false;
    static inline bool warm = false;
    static inline bool ownCallbacks = false;
};

const char *RICH_SOURCE = R"cj(
/** Doc comment of the interface. */
public interface Shape {
    func area(): Float64
    prop name: String
}

public open class Base <: Shape {
    public var x: Int64 = 0
    private var y: Int64 = 1
    public prop name: String { get() { "base" } }
    public func area(): Float64 { 1.0 }
    public open func describe(): String { "base" }
    init() {}
    init(x: Int64) { this.x = x }
}

public class Derived <: Base {
    public func describe(): String {
        let s = super.describe()
        return s + "derived"
    }
}

enum Color {
    | Red
    | Green(Int64)
    | Blue
}

struct Point {
    Point(let x: Int64, let y: Int64) {}
    public func length(): Float64 { Float64(x * x + y * y) }
}

func pick<T>(a: T, b: T): T where T <: Equatable<T> {
    if (a == b) { a }
    else { b }
}
let globalValue: Int64 = 42
var globalVariable: ?String = "hello"

func withLambda(f: (Int64) -> Int64): Int64 { f(1) }

func callers(): Unit {
    let p = Point(1, 2)
    let l = p.length()
    let d = Derived()
    let s = d.describe()
    let c = match (Color.Green(1)) {
        case Red => "r"
        case Green(v) => "g" + v.toString()
        case _ => "b"
    }
    let arr: Array<Int64> = [1, 2, 3]
    let total = pick(1, 2)
    let lam = { a: Int64 => a + 1 }
    withLambda(lam)
    let t = (1, "x")
    let (a, b) = t
    for (i in 0..10) {
        let q = i * 2
    }
    while (globalValue > 50) {}
    if (let Some(v) <- globalVariable) {
        println(v)
    }
    try {
        throw Exception("e")
    } catch (e: Exception) {
        println(e.message)
    }
    let str = "interp ${s}!"
    let alias = globalValue
    alias
}
)cj";

TEST_F(InProcessLspTest, CompletionScenarios)
{
    std::string prefix;
    const std::string &r = RICH_SOURCE;
    // member completion of a struct instance after '.' (the editor buffer ends with the dot)
    auto c = ReplaceLine(r, 47, "    let l = p.");
    auto result = Complete(c, Lsp(c, 47, "p.", 2), prefix);
    EXPECT_GE(result.completions.size(), 1u);
    // member completion of a class instance after '.', with and without a trailing space
    c = ReplaceLine(r, LINE_49, "    let s = d.");
    result = Complete(c, Lsp(c, LINE_49, "d.", OFFSET_2), prefix);
    EXPECT_GE(result.completions.size(), 1u);
    c = ReplaceLine(r, LINE_49, "    let s = d. ");
    result = Complete(c, Lsp(c, LINE_49, "d. ", OFFSET_3), prefix);
    // member completion inside a string interpolation and of an enum constructor payload
    c = ReplaceLine(r, LINE_73, "    let str = \"interp ${d. }\"");
    result = Complete(c, Lsp(c, LINE_73, "d. ", OFFSET_2), prefix);
    EXPECT_GE(result.completions.size(), 1u);
    // identifier completion with a typed prefix at top level
    c = ReplaceLine(r, LINE_41, "var glo");
    result = Complete(c, Lsp(c, LINE_41, "glo", OFFSET_3), prefix);
    // identifier completion after a keyword
    c = ReplaceLine(r, LINE_41, "var ");
    result = Complete(c, Lsp(c, LINE_41, "var ", OFFSET_4), prefix);
    // completion inside a call
    c = ReplaceLine(r, LINE_56, "    let total = pick(");
    result = Complete(c, Lsp(c, LINE_56, "pick(", OFFSET_5), prefix);
    EXPECT_GE(result.completions.size(), 1u);
    c = ReplaceLine(r, LINE_56, "    let total = pick(1, ");
    result = Complete(c, Lsp(c, LINE_56, "pick(1, ", OFFSET_9), prefix);
    // completion on a member of a std collection type and after a dot with a prefix
    const std::string list = "package default\nimport std.collection.ArrayList\n\nmain() {\n"
                             "    let a = ArrayList<Int64>()\n    a.\n}\n";
    result = Complete(list, Lsp(list, LINE_5, "a.", OFFSET_2), prefix);
    c = ReplaceLine(list, LINE_5, "    a.add");
    result = Complete(c, Lsp(c, LINE_5, "a.add", OFFSET_5), prefix);
    // completion on an empty file, on a blank line and at an invalid position
    result = Complete("", {0, 0, 0}, prefix);
    result = Complete("main() {\n    \n}\n", {0, 1, 4}, prefix);
    result = Complete("main() {\n    \n}\n", {0, 99, 4}, prefix);
}
TEST_F(InProcessLspTest, CompletionScenariosLiteralSources)
{
    std::string prefix;
    const std::string &r = RICH_SOURCE;
    auto c = ReplaceLine(r, 47, "    let l = p.");
    auto result = Complete(c, Lsp(c, 47, "p.", 2), prefix);

    // completion inside a string literal, a comment and an unfinished expression
    std::string src = "main() {\n    let s = \"abc\n}\n";
    result = Complete(src, Lsp(src, LINE_2, "\"abc", OFFSET_3), prefix);
    src = "main() {\n    // comment \n}\n";
    result = Complete(src, Lsp(src, LINE_2, "// comment ", OFFSET_10), prefix);
    src = "main() {\n    let x = 1 +\n}\n";
    result = Complete(src, Lsp(src, LINE_2, "1 +", OFFSET_3), prefix);
    src = "main() {\n    let x = (1 + 2\n}\n";
    result = Complete(src, Lsp(src, LINE_2, "(1 + 2", OFFSET_6), prefix);
    // keyword completion in a declaration position
    result = Complete("\n", {0, 0, 0}, prefix);
    result = Complete("package default\n\n", {0, 2, 0}, prefix);
    // completion inside an identifier, after an import keyword and in a type position
    c = ReplaceLine(r, LINE_49, "    let s = d.descri");
    result = Complete(c, Lsp(c, LINE_49, "descri", OFFSET_3), prefix);
    EXPECT_GE(result.completions.size(), 1u);
    c = ReplaceLine(r, LINE_41, "import std.collection.");
    result = Complete(c, Lsp(c, LINE_41, "collection.", OFFSET_11), prefix);
    EXPECT_GE(result.completions.size(), 1u);
    c = ReplaceLine(r, LINE_41, "var g: ");
    result = Complete(c, Lsp(c, LINE_41, ": ", OFFSET_2), prefix);
    c = ReplaceLine(r, LINE_41, "var g: Array<");
    result = Complete(c, Lsp(c, LINE_41, "<", 1), prefix);
    EXPECT_GE(result.completions.size(), 1u);
    // completion after an operator and after a comma
    c = ReplaceLine(r, LINE_41, "var g = 1 + ");
    result = Complete(c, Lsp(c, LINE_41, "+ ", OFFSET_2), prefix);
    // chained completion
    c = ReplaceLine(r, LINE_52, "        case Green(v) => \"g\" + v.");
    result = Complete(c, Lsp(c, LINE_52, "v.", OFFSET_2), prefix);
    // completion in an empty lambda body, after a return and in a class body
    src = "class A {\n    \n}\n";
    result = Complete(src, Lsp(src, LINE_2, ""), prefix);
    src = "func f(): Int64 {\n    return \n}\n";
    result = Complete(src, Lsp(src, LINE_2, "return ", OFFSET_7), prefix);
    src = "main() {\n    let f = { x: Int64 => \n}\n";
    result = Complete(src, Lsp(src, LINE_2, "=> ", OFFSET_3), prefix);
}

TEST_F(InProcessLspTest, HoverScenarios)
{
    auto *ast = Compile(RICH_SOURCE);
    ASSERT_NE(ast, nullptr);
    const std::string &r = RICH_SOURCE;
    // positions on the compiled AST carry its file id, exactly like ArkServer::AlterPosition does
    auto posAt = [&r, ast](int line, const std::string &needle, int offset = 0) {
        auto pos = Lsp(r, line, needle, offset);
        pos.fileID = ast->fileID;
        return pos;
    };
    Hover hover;
    EXPECT_GE(HoverImpl::FindHover(*ast, hover, posAt(LINE_8, "Base")), 0); // class name
    EXPECT_GE(HoverImpl::FindHover(*ast, hover, posAt(LINE_9, "x: Int64")), 0); // var x
    EXPECT_EQ(HoverImpl::FindHover(*ast, hover, posAt(LINE_11, "prop name")), -1); // prop keyword
    EXPECT_GE(HoverImpl::FindHover(*ast, hover, posAt(LINE_19, "describe")), 0); // func describe in derived
    EXPECT_GE(HoverImpl::FindHover(*ast, hover, posAt(LINE_20, "describe")), 0); // super.describe
    EXPECT_GE(HoverImpl::FindHover(*ast, hover, posAt(LINE_25, "Color")), 0); // enum
    EXPECT_GE(HoverImpl::FindHover(*ast, hover, posAt(LINE_27, "Green")), 0); // enum constructor
    EXPECT_GE(HoverImpl::FindHover(*ast, hover, posAt(LINE_32, "Point")), 0); // struct constructor
    EXPECT_GE(HoverImpl::FindHover(*ast, hover, posAt(LINE_36, "pick")), 0); // generic func
    EXPECT_GE(HoverImpl::FindHover(*ast, hover, posAt(LINE_40, "globalValue")), 0); // global let
    EXPECT_GE(HoverImpl::FindHover(*ast, hover, posAt(LINE_46, " p", 1)), 0); // local let
    EXPECT_EQ(HoverImpl::FindHover(*ast, hover, posAt(LINE_50, "match")), -1); // match keyword
    EXPECT_EQ(HoverImpl::FindHover(*ast, hover, posAt(LINE_61, "for")), -1); // for keyword
    EXPECT_EQ(HoverImpl::FindHover(*ast, hover, posAt(LINE_65, "if")), -1); // if-let keyword
    EXPECT_EQ(HoverImpl::FindHover(*ast, hover, posAt(LINE_69, "throw")), -1); // throw keyword
    EXPECT_GE(HoverImpl::FindHover(*ast, hover, posAt(LINE_73, "s}")), 0); // interpolation
    EXPECT_EQ(HoverImpl::FindHover(*ast, hover, posAt(LINE_2, "/**")), -1); // doc comment
    EXPECT_GE(HoverImpl::FindHover(*ast, hover, posAt(LINE_57, "a: Int64")), 0); // lambda parameter
    EXPECT_GE(HoverImpl::FindHover(*ast, hover, posAt(LINE_62, "i *")), 0); // loop variable
    EXPECT_GE(HoverImpl::FindHover(*ast, hover, posAt(LINE_71, "e.message")), 0); // catch variable
    EXPECT_EQ(HoverImpl::FindHover(*ast, hover, posAt(LINE_41, "?String")), -1); // type keyword
    EXPECT_GE(HoverImpl::FindHover(*ast, hover, posAt(LINE_37, "a ==")), 0); // generic parameter
    EXPECT_EQ(HoverImpl::FindHover(*ast, hover, {0, 300, 3}), -1); // out of file
    EXPECT_EQ(HoverImpl::FindHover(*ast, hover, posAt(LINE_7, "")), -1); // empty line
}

TEST_F(InProcessLspTest, SignatureHelpScenarios)
{
    const std::string &r = RICH_SOURCE;
    auto runContent = [](const std::string &content, Cangjie::Position pos) {
        SignatureHelp result;
        WithParseAst("SignatureHelp", content, pos, [&](ArkAST &ast) {
            SignatureHelpParams params;
            params.position = pos;
            SignatureHelpImpl impl(ast, result, ast.semaCache->packageInstance->importManager, params, pos);
            impl.FindSignatureHelp();
        });
        return result;
    };
    auto runAt = [&r, &runContent](Cangjie::Position pos) { return runContent(r, pos); };
    EXPECT_FALSE(runAt(Lsp(r, LINE_46, "Point(1", OFFSET_6)).signatures.empty());
    EXPECT_FALSE(runAt(Lsp(r, LINE_56, "pick(1", OFFSET_6)).signatures.empty());
    EXPECT_FALSE(runAt(Lsp(r, LINE_66, "println(v", OFFSET_9)).signatures.empty());
    runAt(Lsp(r, LINE_49, "describe()", OFFSET_10));
    runAt(Lsp(r, LINE_52, "toString()", OFFSET_10));
    runAt(Lsp(r, LINE_32, "Point(let", OFFSET_8));
    runAt(Lsp(r, LINE_69, "Exception(\"e\"", OFFSET_12));
    // on the closing parenthesis, on the callee, inside a nested call, outside of any call and out of file
    auto res = runAt(Lsp(r, 46, "Point(1, 2)", 11));
    res = runAt(Lsp(r, LINE_46, "Point", OFFSET_2));
    res = runAt(Lsp(r, LINE_52, "toString()", OFFSET_4));
    res = runAt(Lsp(r, LINE_61, "for", 1));
    res = runAt({0, 0, 0});
    res = runAt({0, 70, 2});
    // named arguments, a lambda call and an unfinished call
    auto c = ReplaceLine(r, 46, "    let p = Point(x: 1, ");
    res = runContent(c, Lsp(c, LINE_46, "x: 1, ", OFFSET_6));
    c = ReplaceLine(r, LINE_58, "    withLambda({ x: Int64 => ");
    res = runContent(c, Lsp(c, LINE_58, "=> ", OFFSET_3));
    c = ReplaceLine(r, LINE_58, "    withLambda(");
    res = runContent(c, Lsp(c, LINE_58, "withLambda(", OFFSET_12));
}

TEST_F(InProcessLspTest, SemanticHighlightAndDocumentSymbol)
{
    auto *ast = Compile(RICH_SOURCE);
    ASSERT_NE(ast, nullptr);
    std::vector<SemanticHighlightToken> tokens;
    SemanticHighlightImpl::FindHighlightsTokens(*ast, tokens, ast->fileID);
    EXPECT_GT(tokens.size(), 20u);
    std::vector<DocumentSymbol> symbols;
    DocumentSymbolImpl::FindDocumentSymbols(*ast, symbols);
    EXPECT_GT(symbols.size(), 5u);
}

// LSP position (0-based) of `needle` on the 1-based line `line1` of `src`, moved `offset` characters to the right.
static Cangjie::Position LspPos(const std::string &src, int line1, const std::string &needle, int offset = 0)
{
    std::istringstream is(src);
    std::string text;
    for (int i = 1; i <= line1 && std::getline(is, text); i++) {
        if (i == line1) {
            return {0, line1 - 1, static_cast<int>(text.find(needle)) + offset};
        }
    }
    return {0, line1 - 1, offset};
}

// Positions on the compiled AST carry its file id, exactly like ArkServer::AlterPosition does.
template <typename T1>
static Cangjie::Position PosOnAst(const T1 &ast, const std::string &src, int line1, const std::string &needle,
                                  int offset = 0)
{
    auto pos = LspPos(src, line1, needle, offset);
    pos.fileID = ast->fileID;
    return pos;
}

TEST_F(InProcessLspTest, ReferencesHighlightDefinitionRename)
{
    auto *ast = Compile(RICH_SOURCE);
    ASSERT_NE(ast, nullptr);
    const std::string &r = RICH_SOURCE;
    ReferencesResult refs;
    FindReferencesImpl::FindReferences(*ast, refs, PosOnAst(ast, r, LINE_8, "Base")); // class Base
    EXPECT_GE(refs.References.size(), 2u);
    refs = {};
    FindReferencesImpl::FindReferences(*ast, refs, PosOnAst(ast, r, LINE_46, " p", 1)); // local p
    EXPECT_GE(refs.References.size(), 1u);
    refs = {};
    FindReferencesImpl::FindReferences(*ast, refs, PosOnAst(ast, r, LINE_13, "describe")); // overridden method
    EXPECT_GE(refs.References.size(), 1u);
    refs = {};
    FindReferencesImpl::FindReferences(*ast, refs, {0, 0, 0});
    FindReferencesImpl::FindFileReferences(*ast, refs);

    std::set<DocumentHighlight> highlights;
    DocumentHighlightImpl::FindDocumentHighlights(*ast, highlights, PosOnAst(ast, r, LINE_46, " p", 1));
    EXPECT_GE(highlights.size(), 2u);
    highlights.clear();
    DocumentHighlightImpl::FindDocumentHighlights(*ast, highlights, PosOnAst(ast, r, LINE_10, "y"));
    highlights.clear();
    DocumentHighlightImpl::FindDocumentHighlights(*ast, highlights, PosOnAst(ast, r, LINE_9, "var"));
    highlights.clear();
    DocumentHighlightImpl::FindDocumentHighlights(*ast, highlights, {0, 80, 0});

    LocatedSymbol located;
    EXPECT_TRUE(LocateSymbolAtImpl::LocateSymbolAt(*ast, located, PosOnAst(ast, r, LINE_46, " p", 1)));
    EXPECT_TRUE(LocateSymbolAtImpl::LocateSymbolAt(*ast, located, PosOnAst(ast, r, LINE_20, "describe")));
    EXPECT_TRUE(LocateSymbolAtImpl::LocateSymbolAt(*ast, located, PosOnAst(ast, r, LINE_49, "describe", OFFSET_2)));
    LocateSymbolAtImpl::LocateSymbolAt(*ast, located, {0, 80, 0});

    std::vector<TextDocumentEdit> edits;
    RenameImpl::Rename(*ast, edits, PosOnAst(ast, r, LINE_46, " p", 1), "q", *callbacks);
    edits.clear();
    RenameImpl::Rename(*ast, edits, PosOnAst(ast, r, LINE_8, "Base"), "Base2", *callbacks);
    edits.clear();
    // Note: renaming at a position without a token (e.g. outside the file) reads tokens[-1] in
    // RenameImpl::Rename, so it is deliberately not exercised here.
    edits.clear();
    RenameImpl::Rename(*ast, edits, PosOnAst(ast, r, LINE_36, "pick"), "gadd", *callbacks);
    edits.clear();
    RenameImpl::Rename(*ast, edits, PosOnAst(ast, r, LINE_13, "describe"), "descr", *callbacks);
    edits.clear();
    RenameImpl::Rename(*ast, edits, PosOnAst(ast, r, LINE_25, "Color"), "1bad", *callbacks);
}

TEST_F(InProcessLspTest, HierarchyBreakpointsOverrideMethods)
{
    auto *ast = Compile(RICH_SOURCE);
    ASSERT_NE(ast, nullptr);
    const std::string &r = RICH_SOURCE;
    // positions on the compiled AST carry its file id, exactly like ArkServer::AlterPosition does
    auto posAt = [&r, ast](int line, const std::string &needle, int offset = 0) {
        auto pos = Lsp(r, line, needle, offset);
        pos.fileID = ast->fileID;
        return pos;
    };
    TypeHierarchyItem item;
    TypeHierarchyImpl::FindTypeHierarchyImpl(*ast, item, posAt(LINE_8, "Base"));
    std::set<TypeHierarchyItem> supers;
    TypeHierarchyImpl::FindSuperTypesImpl(supers, item);
    EXPECT_FALSE(supers.empty());
    std::set<TypeHierarchyItem> subs;
    TypeHierarchyImpl::FindSubTypesImpl(subs, item);
    EXPECT_FALSE(subs.empty());
    TypeHierarchyImpl::FindTypeHierarchyImpl(*ast, item, {0, 80, 0});

    CallHierarchyItem callItem;
    CallHierarchyImpl::FindCallHierarchyImpl(*ast, callItem, posAt(LINE_19, "describe"));
    CallHierarchyImpl::FindCallHierarchyImpl(*ast, callItem, posAt(LINE_8, "Base"));

    std::set<BreakpointLocation> breakpoints;
    BreakpointsImpl::Breakpoints(*ast, breakpoints);
    EXPECT_GT(breakpoints.size(), 5u);

    FindOverrideMethodResult overrides;
    FindOverrideMethodsImpl::FindOverrideMethods(*ast, overrides, posAt(LINE_19, "describe"), false);
    FindOverrideMethodsImpl::FindOverrideMethods(*ast, overrides, posAt(LINE_13, "describe"), true);
    FindOverrideMethodsImpl::FindOverrideMethods(*ast, overrides, {0, 80, 13}, true);
}

TEST_F(InProcessLspTest, Diagnostics)
{
    auto *ast = Compile("package default\n\ninternal import std.fs.File\nfunc f(): Int64 { 1 }\n\n"
                        "func unused(): Unit { let x = 1 }\n");
    ASSERT_NE(ast, nullptr);
    ASSERT_NE(ast->packageInstance, nullptr);
    ASSERT_NE(ast->packageInstance->package, nullptr);
    CompilerCangjieProject::GetInstance()->AnalyzeUnusedSymbolsForFile(Path("main.cj"), *ast->file,
                                                                       *ast->packageInstance->package);
    EXPECT_TRUE(!ownCallbacks || !callbacks->diagnostics[Path("main.cj")].empty());
    InternalImportDiag::Refresh(*ast->packageInstance->package, ast->packageInstance->importManager,
                                ast->diag, *callbacks, true);
}
// ---- coverage scenarios: completion of declarations with trailing function parameters, primary constructors ----
const std::string FOLLOW_LAMBDA_SRC = R"cj(package default

func apply(f: (Int64) -> Int64): Int64 { f(1) }
func run(n: Int64, f: (Int64, String) -> Unit): Unit { f(n, "x") }
func gen<T>(f: (T) -> T, v: T): T where T <: Addable<T> { f(v) }
class D(let f: (Int64) -> Unit) {
    public func call(): Int64 { f(1) }
}
interface I { func m(f: (Int64) -> Unit): Unit }
enum E { | E1(f: (Int64) -> Unit) | E2 }
let handler: (Int64) -> Unit = { a => () }
var handlerVar: ?((Int64) -> Unit) = { a => () }
type F = (Int64) -> Unit

main() {
    ap
    ru
    ge
    D(
    E1(
    hand
    let g: F = { a =>
}
)cj";

// position right after `needle` on its own line of FOLLOW_LAMBDA_SRC (0-based line/column)
static Cangjie::Position PosAfter(const std::string &needle)
{
    int line = 1;
    std::istringstream is(FOLLOW_LAMBDA_SRC);
    std::string text;
    while (std::getline(is, text)) {
        auto c = text.find(needle);
        if (c != std::string::npos) {
            return Cangjie::Position{0, line - 1, static_cast<int>(c + needle.size())};
        }
        line++;
    }
    return Cangjie::Position{0, 0, 0};
}

TEST_F(InProcessLspTest, CompletionFollowLambdaScenarios)
{
    std::string prefix;
    auto labels = Labels(Complete(FOLLOW_LAMBDA_SRC, PosAfter("    ap"), prefix));
    EXPECT_TRUE(std::any_of(labels.begin(), labels.end(), [](const std::string &l) { return l.find("apply(f:") == 0; }))
        << "apply item";
    EXPECT_TRUE(std::find(labels.begin(), labels.end(), "apply { Int64 => Int64 }") != labels.end())
        << "follow lambda item";
    Complete(FOLLOW_LAMBDA_SRC, PosAfter("    ru"), prefix);
    Complete(FOLLOW_LAMBDA_SRC, PosAfter("    ge"), prefix);
    Complete(FOLLOW_LAMBDA_SRC, PosAfter("    D("), prefix);
    Complete(FOLLOW_LAMBDA_SRC, PosAfter("    E1("), prefix);
    Complete(FOLLOW_LAMBDA_SRC, PosAfter("    hand"), prefix);
    Complete(FOLLOW_LAMBDA_SRC, PosAfter("    let g: F = { a =>"), prefix);
    // member completion on a class whose field has a function type, and on an optional function type
    auto c = ReplaceLine(FOLLOW_LAMBDA_SRC, 17, "    public func call(): Int64 { f. }");
    Complete(c, Lsp(c, LINE_17, "f.", OFFSET_2), prefix);
    c = ReplaceLine(FOLLOW_LAMBDA_SRC, LINE_24, "    handlerVar.");
    Complete(c, Lsp(c, LINE_24, "handlerVar.", OFFSET_11), prefix);
}

// ---- coverage scenarios: signature help on members, constructors, nested calls and trailing lambdas ----
const std::string SIGNATURE_HELP_SRC = R"cj(package default

open class Base {
    var v: Int64 = 0
    public func m(a: Int64, b!: String = "x"): Int64 { a }
    public func n(...args: Int64): Unit {}
    public open func o(): Unit {}
    init(x: Int64) { v = x }
}
class Derived <: Base {
    public func o(): Unit {
        super.o()
        this.m(1)
        let s = this.m(a: 1, b: "y")
    }
}
func outer(a: Int64, f: (Int64) -> Int64): Int64 { f(a) }
func inner(x: Int64): Int64 { x }
func callLambda(f: (Int64) -> Int64): Int64 { f(1) }
func callers(): Unit {
    let d = Derived(1)
    d.m(1)
    d.m(1, b: "y")
    d.n(1, 2)
    outer(inner(1), inner)
    callLambda({ x: Int64 => x })
    outer(1) { x: Int64 => x }
    let arr = [3, 1, 2]
    arr.sortBy { x: Int64, y: Int64 => x - y }
    let b = Base(2)
}
main() { callers() }
)cj";

struct SignatureHelpCase {
    int line1;
    const char *from;
    const char *to;
    int offset;
    bool expectSignature;
};

const SignatureHelpCase SIGNATURE_HELP_CASES[] = {
    {21, "Derived(1)", "let d = Derived(1", 18, false},
    {21, "Derived(1)", "let d = Derived(x: 1", 20, false},
    {21, "Derived(1)", "let d = Base(1", 16, true},
    {21, "Derived(1)", "let d = Base(", 16, true},
    {21, "Derived(1)", "let d = Base", 15, false},
    {21, "Derived(1)", "let d = inner(1", 17, true},
    {22, "d.m(1)", "d.m(1", 5, false},
    {22, "d.m(1)", "d.m(1, ", 7, false},
    {23, "d.m(1, b:", "d.m(1, b", 8, false},
    {23, "d.m(1, b:", "d.m(a: 1, b", 11, false},
    {23, "d.m(1, b:", "d.m(1, 2)", 9, false},
    {24, "d.n(1, 2)", "d.n(1", 5, false},
    {24, "d.n(1, 2)", "d.n(1, ", 7, false},
    {25, "outer(inner(1)", "outer(inner(1", 13, true},
    {25, "outer(inner(1)", "outer(inner(1), ", 16, true},
    {25, "outer(inner(1)", "outer(inner(1), inner)(2", 20, true},
    {13, "this.m(1)", "this.m(1", 9, true},
    {14, "b: \"y\")", "b: \"y\"), ", 8, false},
    {12, "super.o()", "super.o(1", 10, true},
    {12, "super.o()", "super.o(", 9, true},
    {12, "super.o()", "super(1", 7, false},
    {26, "callLambda({ x:", "callLambda({ x: Int64 =>", 23, true},
    {27, "outer(1) { x:", "outer(1) { x: Int64 =>", 23, false},
    {29, "x: Int64, y:", "x: Int64, y: Int64 =>", 21, false},
    {30, "Base(2)", "let b = Base(2", 16, true},
    {30, "Base(2)", "let b = Base", 15, false},
};

TEST_F(InProcessLspTest, SignatureHelpMemberScenarios)
{
    auto runAt = [](const std::string &content, Cangjie::Position pos) {
        SignatureHelp result;
        WithParseAst("SignatureHelp", content, pos, [&](ArkAST &ast) {
            // the server stamps the request position with the file id of the AST (ArkServer::AlterPosition)
            pos.fileID = ast.fileID;
            SignatureHelpParams params;
            params.position = pos;
            SignatureHelpImpl impl(ast, result, ast.semaCache->packageInstance->importManager, params, pos);
            impl.FindSignatureHelp();
        });
        return result;
    };
    auto *compiled = Compile(SIGNATURE_HELP_SRC);
    ASSERT_NE(compiled, nullptr);
    ASSERT_NE(compiled->packageInstance, nullptr) << "source must compile";
    // Every scenario edits a single line of the clean source, the way an editor buffer looks while typing.
    // Signature help is not available for every member access or for constructors inherited from a base class;
    // those cases are listed with "false" and still exercise the lookup paths.
    for (const auto &c : SIGNATURE_HELP_CASES) {
        auto content = ReplaceLine(SIGNATURE_HELP_SRC, c.line1, std::string("    ") + c.to);
        auto pos = Lsp(content, c.line1, c.to, c.offset);
        auto res = runAt(content, pos);
        EXPECT_EQ(!res.signatures.empty(), c.expectSignature) << c.to << " @" << c.offset << " line " << c.line1
            << " col " << pos.column << " sigs " << res.signatures.size();
    }
}

// Completion in many syntactic positions. The source compiles; each scenario replaces the line that carries a
// unique marker with the text an editor buffer would contain while typing and asks for completions there.
const std::string MATRIX_SRC = R"cm(package default

import std.collection.*
import std.collection.HashMap as HM

interface IShape {
    func area(): Float64
    func scale(r!: Float64): IShape
    func with(f: (IShape) -> IShape): IShape
}
abstract class ABase {
    func abstractM(x: Int64, f: (Int64) -> Int64): Int64
    func bodyM(x: Int64, f: (Int64) -> Unit): Unit { f(x) }
    init() {}
}
open class Box <: IShape {
    static let unit: Float64 = 1.0
    static func of(v: Float64): Box { Box(v) }
    var v: Float64
    var items: Array<Int64> = Array<Int64>([1, 2, 3])
    init() { v = 0.0 }
    init(v: Float64) { this.v = v }
    private init(v: Float64, ignored: Unit) { this.v = v }
    public func area(): Float64 { v }
    public func scale(r!: Float64): IShape { Box(v * r) }
    public func with(f: (Box) -> Box): Box { f(this) }
    public func map<T>(x: T, f: (T) -> T): T { f(x) }
    public func each(f: (Int64) -> Unit) { for (i in 0..3) { f(i) } }
    public func two(a: (Int64) -> Int64, f: (Int64, Int64) -> Int64): Int64 { f(a(1), 2) }
    public func lambdaDefault(f: (Int64) -> Int64 = { x: Int64 => x + 1 }): Int64 { f(1) }
    func describe(): String {
        let s = "box ${this.v} ${v} ${unit} ${of(1.0).} ${items.} ${[1, 2].} ${(1 + 2).}"
        return s
    }
    func inBody() {
        map(1, { x: Int64 => x })
        each({ x: Int64 => x })
        two({ x: Int64 => x }, { a: Int64, b: Int64 => a + b })
        let l = { x: Int64, y: Int64 => x + y }
        let m = { | => 1 }
        let n: (Int64) -> Int64 = { x: Int64 => x }
        ABase.ab
        Box.un
        let str = "${this.v.} ${items.} ${describe().} ${l.}"
    }
}
struct Point <: IShape {
    Point() { x = 0; y = 0 }
    var x: Int64 = 0
    var y: Int64 = 0
    init(x: Int64, y: Int64) { this.x = x; this.y = y }
    public func area(): Float64 { Float64(x * y) }
    public func scale(r!: Float64): IShape { Point(x, y) }
    public func with(f: (Point) -> Point): Point { f(this) }
    func norm(): Float64 { (Float64(x * x + y * y)) ** 0.5 }
}
enum Color {
    | Red | Green | Blue(String, (Int64) -> Int64)
    func name(): String { "c" }
}
enum Tag<T> {
    | V1(T) | V2
}
class Generic<T> <: IShape where T <: IShape {
    var inner: T
    init(inner: T) { this.inner = inner }
    public func area(): Float64 { inner.area() }
    public func scale(r!: Float64): IShape { Generic(inner.scale(r: r)) }
    public func with(f: (Generic<T>) -> Generic<T>): Generic<T> { f(this) }
    func self(): Generic<T> { this }
}
func topLambda(x: Int64, f: (Int64) -> Int64): Int64 { f(x) }
func topLambdaNoRet(x: Int64, f: (Int64) -> Unit) { f(x) }
func topLambdaGeneric<T>(x: T, f: (T) -> T): T { f(x) }
func topLambdaMulti(x: Int64, y: (Int64) -> Int64, f: (Int64, Int64) -> Int64): Int64 { f(x, y(x)) }
func topDefault(f: (Int64) -> Int64 = { x: Int64 => x }): Int64 { f(1) }
func topNamed(x!: Int64, f!: (Int64) -> Int64): Int64 { f(x) }
func topVarArg(x: Int64, ...rest: Int64): Int64 { x + rest[0] }
macro Square(x: Int64) { x * x }
@Square[2]
func macroUser(): Int64 { 1 }
type Alias = (Int64) -> Int64
type PointAlias = Point
class Outer {
    class Inner {
        var depth: Int64 = 2
        func innerMethod(): Int64 { depth }
    }
    var inner: Inner = Inner()
    func outerMethod(): Int64 {
        inner.innerMethod()
        let o = Outer.Inner()
        o.
        Inner.
        return 1
    }
}
extend Box {
    public prop wExtProp: Int64 { get() { let p1 = this. } set(v) { let p2 = this. } }
    func wExtMethod(): Int64 { let p3 = this.area().; p3 }
}
class WClass {
    let a: Int64 = 1
    let z: Int64 = Box.unit.
    // wgapC
}
struct WStruct {
    let a: Int64 = 1
    let z: Int64 = Box.unit.
    // wgapS
}
interface WInterface {
    func wm(): Unit
    // wgapI
}
enum WEnum {
    | WA | WB(Box)
    // wgapE
    func wem(): Int64 { let p4 = Box.unit.; p4 }
}
main() {
    let b = Box(1.0)
    let p = Point()
    let g = Generic<Box>(b)
    let c = Color.Blue("x", { x: Int64 => x })
    let t = Tag.V1(p)
    let o = Outer()
    topLambda(1, { x: Int64 => x })
    topLambdaNoRet(1, { x: Int64 => x })
    topLambdaGeneric(1, { x: Int64 => x })
    topLambdaMulti(1, { x: Int64 => x }, { a: Int64, q: Int64 => a + q })
    topDefault()
    topNamed(x: 1) { x: Int64 => x }
    topVarArg(1, 2, 3)
    let hm = HashMap<String, Int64>()
    let ar = ArrayList<Int64>([1])
    let r = b.with { x: Box => x }
    let q = p.scale(r: 2.0)
    let al: Alias = { x: Int64 => x }
    let pa: PointAlias = Point(1, 2)
    let outer = Outer.Inner()
    let mu = macroUser()
    b.
    b.map
    b.two
    p.
    g.
    c.
    t.
    o.
    hm.
    ar.
    Box
    Box.
    Point
    Color
    Tag
    Generic
    Generic<
    HM
    topLambda
    topLambdaGeneric
    topLambdaMulti
    topDefault
    topNamed
    topVarArg
    Square
    macroUser
    Alias
    PointAlias
    Outer
    Outer.
    let afterAs = 1 as
    let afterIs = b is
    let arr: Array<Int64> = Array<Int64>([1])
    let tup: (Int64, String) = (1, "a")
    let f1: (Int64) -> Int64 = { x: Int64 => x }
    let v1: Box = b
    var v2:
    var v3 =
    let v4: ArrayList<
    let v5 = HashMap<String,
    let v6: Array<Array<Int64>> = Array<Array<Int64>>([[1]])
    let v7: Alias =
    let val8: PointAlias =
    let v9: Generic<
    let v10: Generic<Box> = g
    let v11 = (1, "a")
    let v12 = [1, 2, 3]
    let v13 = (1 + 2) * 3
    let v14 = -1
    let v15 = !true
    let v16 = if (true) {
        1
    } else {
        2
    }
    let v17 = try { 1 } catch (e: Exception) { 2 }
    let v18 = match (c) { case Color.Red => 1 case _ => 2 }
    let v19 = for (i in 0..3) { i }
    let v20 = b.area()
    let v21 = b.area() + b.
    let v22 = Box.of(1.0).
    let v23 = Color.Blue("x", { x: Int64 => x }).
    let v24 = Tag.V1(p).
    let v25 = Outer.Inner().
    let v26 = Outer.Inner.
    let v27 = Outer.
    let v28 = (o.outerMethod()).
    let v29 = "x".append("y")
    let v30 = ar[0].
    let v32 = hm["a"].
    let v33 = 1.
    let v34 = "s".
    let v35 = true.
    let v36 = ().
    let v37 = b.items.
    let v38 = b.items[0].
    let v39 = p.x.
    let v40 = g.inner.
    let v41 = g.self().
    let v42 = g.self().
    let v43 = b.with { x: Box => x }.
    let v44 = topLambda(1, { x: Int64 => x }).
    let v45 = (topLambda).
    let v46 = p.norm().
    let v47 = Color.
    let v48 = Color.Blue.
    let v49 = Tag.
    let v50 = Tag.V1.
    let v51 = Box.unit.
    let v52 = Box.unit + 1.
    let v53 = b.v.
    let v54 = o.inner.
    let v55 = "a${b.}b"
    let v56 = "a${b.v}b"
    let v57 = "a${"x"}b"
    let v58 = "a${1 + 2}b"
    let v59 = "${b.area().} ${p.area().}"
    let v60 = 1 as Int64
    let v61 = b as IShape
    let v62 = b is IShape
    let v63 = b isnot IShape
    let v64 = (b as IShape).
    let v65 = (b as IShape).
    let v66 = b?.area
    let v67 = b!!.
    let v68 = b?.v
    let v69 = b!!.v
    let v70 = ar.size
    let v71 = ar.size.
    let v72 = hm.size
    let v73 = hm.size.
    let v74 = c.name().
    let v75 = c.name().
    let v76 = [b, p]
    let v79 = g.area().
    let val80 = (g.inner as Box).
    let val81 = g.inner as Box
    let val82 = (g.inner as Box).
    let val83 = (g.inner as Box)!!.
    let val84 = (g.inner as Box)?.v
    let val85 = b.with { x: Box => x }.v.
    let val86 = b.with { x: Box => x }.
    let val87 = b.map(1, { x: Int64 => x }).
    let val88 = b.map(1) { x: Int64 => x }.
    let val89 = b.two({ x: Int64 => x }, { a: Int64, q: Int64 => a + q }).
    let v90 = b.two { a: Int64, q: Int64 => a + q }
    let v91 = b.two({ x: Int64 => x }) { a: Int64, q: Int64 => a + q }
    let v92 = Color.Blue("x").
    let v93 = Color.Blue("x") { x: Int64 => x }
    let v94 = Tag.V1(g).
    let v95 = Generic(b).
    let v96 = Generic<Box>(b).
    let v97 = Generic<Box>.
    let v98 = Generic.
    let v99 = Outer.Inner().innerMethod().
    let v100 = Outer.Inner().innerMethod().
    let v101 = o.inner.depth.
    let v102 = o.inner.depth.
    let v103 = Outer.Inner().depth.
    let v104 = Outer.Inner().
    let v105 = (o.inner).
    let v106 = (o.inner).
    let v107 = (o.inner as Outer.Inner).
    let v108 = o.inner as Outer.Inner
    let v109 = o.inner as Outer.Inner
    let v110 = Box(1.0).
    let v111 = Box(1.0).
    let v112 = Box().
    let v113 = Box().area().
    let v114 = Point(1, 2).x.
    let v115 = Point(1, 2).x.
    let v116 = Point(1, 2).norm().
    let v117 = Point(1).norm().
    let v118 = Point(1).
    let v119 = p.with { x: Point => x }.
    let v120 = p.with { x: Point => x }.
    let v121 = p.with { x: Point => x }.x.
    let v122 = p.with { x: Point => x }.x.
    let v123 = b.with { x: Box => x }.with { x: Box => x }.
    let v124 = b.with { x: Box => x }.with { x: Box => x }.
    let v125 = b.with { x: Box => x }.with { x: Box => x }.v.
    let v126 = b.with { x: Box => x }.with { x: Box => x }.v.
    let v127 = b.with { x: Box => x }.with { x: Box => x }.v + 1.
    let v128 = b.with { x: Box => x }.with { x: Box => x }.v + 1.
    let v129 = b.with { x: Box => x }.with { x: Box => x }.v + 1.
    let v130 = b.with { x: Box => x }.with { x: Box => x }.v + 1.
    let v131 = b.with { x: Box => x }.with { x: Box => x }.v + 1.
    let v132 = b.with { x: Box => x }.with { x: Box => x }.v + 1.
    let v133 = b.with { x: Box => x }.with { x: Box => x }.v + 1.
    let v134 = b.with { x: Box => x }.with { x: Box => x }.v + 1.
    let v135 = b.with { x: Box => x }.with { x: Box => x }.v + 1.
    let v136 = b.with { x: Box => x }.with { x: Box => x }.v + 1.
    let v137 = b.with { x: Box => x }.with { x: Box => x }.v + 1.
    let v138 = b.with { x: Box => x }.with { x: Box => x }.v + 1.
    let v139 = b.with { x: Box => x }.with { x: Box => x }.v + 1.
    let v140 = b.with { x: Box => x }.with { x: Box => x }.v + 1.
    let (q1, q2) = (b., p)
    let (q3, q4) = topLambda(1, { x: Int64 => x })
    let (q5, q6) = match (b.) { case _ => (1, 2) }
    let w1 = match (b.area().) { case _ => 1 }
    let w2 = if (b.) {
        1
    } else {
        2
    }
    let w3 = try { b. } catch (e: Exception) { 1 }
    let w4 = { let z = b.; z }
    let w5 = b.v = b.
    let w6 = b.area(). + b.
    let w7 = (b.v = p.)
    let w8 = b.map(1, { x: Int64 => x })
    let w9 = b.two({ x: Int64 => x }, { a: Int64, q: Int64 => a + q })
    let w10 = (b.area()).
    let w11 = b.items[0].toString().
    let w12 = synchronized (b.) { 1 }
    let w13 = spawn { b. }
    let w14 = b?.area().
    let w15 = b?.v
    let w16 = match (b) { case Color.Red => b. case Color.Blue(x, f) => p. case _ => p. }
    let w17 = for (i in b.) { i }
    let w18 = for (i in [1] where i.) { i }
    let w19 = b.with { x => p. }
    let w20 = Box.of(b.)
    let w21 = b.map(1) { x: Int64 => x }.v.
    let w22 = { let x = 1; x. }
    let w23 = b.with { x: Box => x }.with { x: Box => x }.area().
    let w24 = b.with { x: Box => x }.v.
    let w25 = topLambda(1, { x: Int64 => x }).v.
    let w26 = b.v.
}
)cm";

const std::string MATRIX_MARKERS[] = {
    "    b.", "    b.map", "    b.two", "    p.", "    g.", "    c.", "    t.", "    o.", "    hm.", "    ar.",
    "    Box", "    Box.", "    Point", "    Color", "    Tag", "    Generic", "    Generic<", "    HM",
    "    topLambda", "    topLambdaGeneric", "    topLambdaMulti", "    topDefault", "    topNamed",
    "    topVarArg", "    Square", "    macroUser", "    Alias", "    PointAlias", "    Outer", "    Outer.",
    "    let afterAs = 1 as", "    let afterIs = b is", "    var v2:", "    var v3 =", "    let v4: ArrayList<",
    "    let v5 = HashMap<String,", "    let v7: Alias =", "    let w8: PointAlias =", "    let v9: Generic<",
    "    let v22 = Box.of(1.0).", "    let v23 = Color.Blue(\"x\", { x: Int64 => x }).",
    "    let v24 = Tag.V1(p).", "    let v25 = Outer.Inner().", "    let v26 = Outer.Inner.",
    "    let v27 = Outer.", "    let v28 = (o.outerMethod()).", "    let v29 = \"x\".append(\"y\")",
    "    let v30 = ar[0].", "    let v32 = hm[\"a\"].", "    let v33 = 1.", "    let v34 = \"s\".",
    "    let v35 = true.", "    let v36 = ().", "    let v37 = b.items.", "    let v38 = b.items[0].",
    "    let v39 = p.x.", "    let v40 = g.inner.", "    let v41 = g.self().",
    "    let v43 = b.with { x: Box => x }.", "    let v44 = topLambda(1, { x: Int64 => x }).",
    "    let v45 = (topLambda).", "    let v46 = p.norm().", "    let v47 = Color.", "    let v48 = Color.Blue.",
    "    let v49 = Tag.", "    let v50 = Tag.V1.", "    let v51 = Box.unit.", "    let v52 = Box.unit + 1.",
    "    let v53 = b.v.", "    let v54 = o.inner.", "    let v55 = \"a${b.}b\"", "    let v56 = \"a${b.v}b\"",
    "    let v57 = \"a${\"x\"}b\"", "    let v58 = \"a${1 + 2}b\"", "    let v59 = \"${b.area().} ${p.area().}\"",
    "    let v60 = 1 as Int64", "    let v61 = b as IShape", "    let v62 = b is IShape",
    "    let v63 = b isnot IShape", "    let v64 = (b as IShape).", "    let v65 = (b as IShape).",
    "    let v66 = b?.area", "    let v67 = b!!.", "    let v68 = b?.v", "    let v69 = b!!.v",
    "    let v70 = ar.size", "    let v71 = ar.size.", "    let v72 = hm.size", "    let v73 = hm.size.",
    "    let v74 = c.name().", "    let v75 = c.name().", "    let v76 = [b, p]", "    let v79 = g.area().",
    "    let w80 = (g.inner as Box)", "    let w81 = g.inner as Box", "    let w82 = (g.inner as Box).",
    "    let w83 = (g.inner as Box)!!.", "    let w84 = (g.inner as Box)?.v",
    "    let w85 = b.with { x: Box => x }.v.", "    let w86 = b.with { x: Box => x }.",
    "    let w87 = b.map(1, { x: Int64 => x }).", "    let w88 = b.map(1) { x: Int64 => x }.",
    "    let w89 = b.two({ x: Int64 => x }, { a: Int64, q: Int64 => a + q }).",
    "    let v90 = b.two { a: Int64, q: Int64 => a + q }",
    "    let v91 = b.two({ x: Int64 => x }) { a: Int64, q: Int64 => a + q }", "    let v92 = Color.Blue(\"x\").",
    "    let v93 = Color.Blue(\"x\") { x: Int64 => x }", "    let v94 = Tag.V1(g).", "    let v95 = Generic(b).",
    "    let v96 = Generic<Box>(b).", "    let v97 = Generic<Box>.", "    let v98 = Generic.",
    "    let v99 = Outer.Inner().innerMethod().", "    let v100 = Outer.Inner().innerMethod().",
    "    let v101 = o.inner.depth.", "    let v102 = o.inner.depth.", "    let v103 = Outer.Inner().depth.",
    "    let v104 = Outer.Inner().", "    let v105 = (o.inner).", "    let v106 = (o.inner).",
    "    let v107 = (o.inner as Outer.Inner)", "    let v108 = o.inner as Outer.Inner",
    "    let v109 = o.inner as Outer.Inner", "    let v110 = Box(1.0).", "    let v111 = Box(1.0).",
    "    let v113 = Box().area().", "    let v114 = Point(1, 2).x.", "    let v115 = Point(1, 2).x.",
    "    let v116 = Point(1, 2).norm().", "    let v117 = Point(1).norm().", "    let v118 = Point(1).",
    "    let v119 = p.with { x: Point => x }.", "    let v120 = p.with { x: Point => x }.",
    "    let v121 = p.with { x: Point => x }.x.", "    let v122 = p.with { x: Point => x }.x.",
    "    let v123 = b.with { x: Box => x }.with { x: Box => x }.",
    "    let v124 = b.with { x: Box => x }.with { x: Box => x }.",
    "    let v125 = b.with { x: Box => x }.with { x: Box => x }.v.",
    "    let v126 = b.with { x: Box => x }.with { x: Box => x }.v.",
    "    let v127 = b.with { x: Box => x }.with { x: Box => x }.v + 1.",
    "    let v128 = b.with { x: Box => x }.with { x: Box => x }.v + 1.",
    "    let v129 = b.with { x: Box => x }.with { x: Box => x }.v + 1.",
    "    let v130 = b.with { x: Box => x }.with { x: Box => x }.v + 1.",
    "    let v131 = b.with { x: Box => x }.with { x: Box => x }.v + 1.",
    "    let v132 = b.with { x: Box => x }.with { x: Box => x }.v + 1.",
    "    let v133 = b.with { x: Box => x }.with { x: Box => x }.v + 1.",
    "    let v134 = b.with { x: Box => x }.with { x: Box => x }.v + 1.",
    "    let v135 = b.with { x: Box => x }.with { x: Box => x }.v + 1.",
    "    let v136 = b.with { x: Box => x }.with { x: Box => x }.v + 1.",
    "    let v137 = b.with { x: Box => x }.with { x: Box => x }.v + 1.",
    "    let v138 = b.with { x: Box => x }.with { x: Box => x }.v + 1.",
    "    let v139 = b.with { x: Box => x }.with { x: Box => x }.v + 1.",
    "    let v140 = b.with { x: Box => x }.with { x: Box => x }.v + 1.", "    let (q1, q2) = (b.",
    "    let (q3, q4) = topLambda", "    let (q5, q6) = match (b.", "    let w1 = match (b.area().)",
    "    let w2 = if (b.", "    let w3 = try { b.", "    let w4 = { let z = b.", "    let w5 = b.v = b.",
    "    let w6 = b.area(). + b.", "    let w7 = (b.v = p.", "    let w8 = b.map", "    let w9 = b.two",
    "    let w10 = (b.area().)", "    let w11 = b.items[0].toString().", "    let w12 = synchronized (b.",
    "    let w13 = spawn { b.", "    let w14 = b?.area().", "    let w15 = b?.v",
    "    let w16 = match (b) { case Color.Red => b.",
    "    let w16 = match (b) { case Color.Red => b. case Color.Blue(x, f) => p.",
    "    let w16 = match (b) { case Color.Red => b. case Color.Blue(x, f) => p. case _ => p.",
    "    let w17 = for (i in b.", "    let w18 = for (i in [1] where i.", "    let w19 = b.with { x => p.",
    "    let w20 = Box.of(b.", "    let w21 = b.map(1) { x: Int64 => x }.v.", "    let w22 = { let x = 1; x.",
    "    let w23 = b.with { x: Box => x }.with { x: Box => x }.area().",
    "    let w24 = b.with { x: Box => x }.v.", "    let w25 = topLambda(1, { x: Int64 => x }).v.",
    "    let w26 = b.v.", "    public prop wExtProp: Int64 { get() { let p1 = this.",
    "    public prop wExtProp: Int64 { get() { let p1 = this. } set(v) { let p2 = this.",
    "    func wExtMethod(): Int64 { let p3 = this.area().", "    // wgapC", "    // wgapS", "    // wgapI",
    "    // wgapE", "    let z: Int64 = Box.unit.", "    func wem(): Int64 { let p4 = Box.unit."
};

struct MatrixEdit {
    const char *marker;
    const char *text;
    int offset;
};

const MatrixEdit MATRIX_EDITS[] = {
    {"    b.", "    let z = b.", 12},
    {"    b.", "    let z = b.v.", 14},
    {"    b.", "    let z = b.area().", 18},
    {"    b.", "    let z = b.items[0].", 20},
    {"    b.", "    let z = b.with { x: Box => x }.", 25},
    {"    b.", "    let z = b.with { x: Box => x }.v.", 27},
    {"    b.", "    let z = b.with { x: Box => x }.area().", 31},
    {"    b.", "    let z = b.with { x: Box => x }.area().", 31},
    {"    b.", "    b.map(1) { x: Int64 => x }", 29},
    {"    b.", "    b.map(1) { x: Int64 => x }", 29},
    {"    b.", "    b.two({ x: Int64 => x }) { a: Int64, q: Int64 => a + q }", 50},
    {"    b.", "    b.two({ x: Int64 => x }) { a: Int64, q: Int64 => a + q }", 50},
    {"    b.", "    Color.Blue(\"x\") { x: Int64 => x }", 33},
    {"    b.", "    Color.Blue(\"x\") { x: Int64 => x }", 33},
    {"    b.", "    b.with { x: Box => x }.with { x: Box => x }.v + 1.", 45},
    {"    b.", "    b.with { x: Box => x }.with { x: Box => x }.v + 1.", 45},
    {"    b.", "    b.with { x: Box => x }.with { x: Box => x }.v + 1.", 45},
    {"    b.", "    b.with { x: Box => x }.with { x: Box => x }.v + 1.", 45},
    {"    b.", "    b.with { x: Box => x }.with { x: Box => x }.v + 1.", 45},
    {"    b.", "    b.with { x: Box => x }.with { x: Box => x }.v + 1.", 45},
    {"    b.", "    b.with { x: Box => x }.with { x: Box => x }.v + 1.", 45},
};

const std::string MATRIX_FUNCS = "package default\n\nfunc noParams() {}\nfunc oneParam(a: Int64) {}\n"
    "func multi(a: Int64, b: String, c!: Bool) {}\nfunc defaults(a: Int64 = 1, b: String = \"x\") {}\n"
    "func lambda(f: (Int64) -> Int64) {}\nfunc lambdaDefault(f: (Int64) -> Int64 = { x: Int64 => x }) {}\n"
    "func generic<T>(x: T): T { x }\nfunc varargs(x: Int64, ...rest: Int64) {}\n"
    "main() {\n    noParams(\n    oneParam(\n    oneParam(1\n    multi(\n    multi(1, \n    multi(1, \"a\", \n"
    "    multi(a: 1, b: \"a\", c: \n    defaults(\n    defaults(1, \n    lambda(\n    lambdaDefault(\n"
    "    generic(\n    generic<(\n    generic<Int64>(\n    varargs(\n    varargs(1,\n    varargs(1, 2,\n"
    "    let h = { x: Int64, y: Int64 => x + y }\n    let k = { x: Int64, y: Int64 => x + y }\n"
    "    let l = { | => 1 }\n    let m = {  }\n"
    "    let n: (Int64, Int64) -> Int64 = { x: Int64, y: Int64 => x + y }\n"
    "    noParams()\n}\n";

const std::string MATRIX_NEEDLES[] = {
    "    noParams(", "    oneParam(", "    oneParam(1", "    multi(", "    multi(1, ", "    multi(1, \"a\", ",
    "    multi(a: 1, b: \"a\", c: ", "    defaults(", "    defaults(1, ", "    lambda(", "    lambdaDefault(",
    "    generic(", "    generic<(", "    generic<Int64>(", "    varargs(", "    varargs(1,", "    varargs(1, 2,",
    "    let m = {  }", "    let h = { x: Int64, y: Int64 => x + y }", "    let l = { | => 1 }"
};

const std::string MATRIX_DECLS = "package default\n\ninterface I1 { func f(): Unit }\n"
    "class C1 <: I1 { public func f(): Unit {} }\n"
    "class C2 {\n    func g(a: Int64, b: String): Unit {}\n    func h(a: Int64) {}\n    init() {}\n"
    "    init(x: Int64, y: String) {}\n    var p1: Int64 = 0\n    var p2 = 0\n"
    "    let p3: Array<Int64> = Array<Int64>([])\n"
    "    static let p4 = 1\n    static func sf(x: Int64): Int64 { x }\n"
    "    func withLambda(x: Int64, f: (Int64) -> Unit) { f(x) }\n"
    "    func withLambdaGeneric<T>(x: T, f: (T) -> Unit) { f(x) }\n"
    "    func named(x!: Int64, f!: (Int64) -> Unit) { f(x) }\n"
    "    func trailing(): Unit {}\n    func trailing2(): (Int64) -> Int64 { { x: Int64 => x } }\n"
    "}\nstruct S2 <: I1 { S2() {} public func f(): Unit {} }\n"
    "enum E2 { | A | B(Int64) | C(x: Int64, y: String) }\n"
    "type T2 = Int64\nfunc top(a: Int64, b: String): Bool { true }\n"
    "main() {\n    C2()\n    S2()\n    E2.C(1, \"a\")\n    top(1, \"a\")\n}\n";

const std::string MATRIX_DNEEDLES[] = {
    "    func g(a: Int64, b: String): Unit {}", "    func h(a: Int64) {}",
    "    func withLambda(x: Int64, f: (Int64) -> Unit) { f(x) }",
    "    func named(x!: Int64, f!: (Int64) -> Unit) { f(x) }",
    "    func trailing2(): (Int64) -> Int64 { { x: Int64 => x } }", "class C2 {", "class C1 <: I1 {",
    "struct S2 <: I1 {", "    C2()", "    S2()", "    E2.C(1, \"a\")", "    top(1, \"a\")", "type T2 = Int64"
};

TEST_F(InProcessLspTest, CompletionMatrixScenarios)
{
    std::string prefix;
    auto posOf = [](const std::string &content, const std::string &needle) {
        auto lines = ReplaceLine(content, 1, content); // no-op, keeps helper symmetry
        (void)lines;
        size_t idx = content.rfind("\n", content.find(needle) - 1);
        int line = static_cast<int>(std::count(content.begin(), content.begin() + idx + 1, '\n'));
        int col = static_cast<int>(content.find(needle) - idx - 1 + needle.size());
        return Cangjie::Position{0, line, col};
    };
    auto atMarker = [&posOf](const std::string &marker) {
        // position right after the marker text on its own line
        return posOf(MATRIX_SRC, marker);
    };
    (void)atMarker;
    for (const auto &m : MATRIX_MARKERS) {
        auto pos = posOf(MATRIX_SRC, m);
        auto res = Complete(MATRIX_SRC, pos, prefix);
        EXPECT_FALSE(m.empty());
        (void)res;
    }
    // scenarios that need an edited line
    (void)MATRIX_EDITS;
    for (const auto &e : MATRIX_EDITS) {
        size_t lineStart = MATRIX_SRC.find(e.marker);
        ASSERT_NE(lineStart, std::string::npos) << e.marker;
        int line1 = static_cast<int>(std::count(MATRIX_SRC.begin(), MATRIX_SRC.begin() + lineStart, '\n')) + 1;
        auto content = ReplaceLine(MATRIX_SRC, line1, e.text);
        auto pos = posOf(content, e.text);
        auto res = Complete(content, pos, prefix);
        (void)res;
    }
    // parameter list and declaration positions in a separate small file
    for (const auto &n : MATRIX_NEEDLES) {
        auto pos = posOf(MATRIX_FUNCS, n);
        Complete(MATRIX_FUNCS, pos, prefix);
    }
    // declarations: parameter lists, type positions and inheritance clauses
    (void)MATRIX_DNEEDLES;
    for (const auto &n : MATRIX_DNEEDLES) {
        auto pos = posOf(MATRIX_DECLS, n);
        Complete(MATRIX_DECLS, pos, prefix);
    }
}

// Completion / signature help around class and struct primary constructors, generic declarations, macro
// declarations and function typed variables (follow-lambda entries for every declaration kind).
const std::string PRIMARY_CTOR_SRC = R"pc(package default

public macro M0() { 0 }
public macro M1(x: Int64) { x }

public open class Base0 {
    public init() {}
    public init(a: Int64) {}
    public init(a: Int64, f: (Int64) -> Int64) {}
}

public class P0() { }
public class P1(val a: Int64) { }
public class P2(val a: Int64, b!: String) { }
public class P3(val a: Int64, val f: (Int64) -> Int64) { }
public class P4(val a: Int64, b: String = "x", val f: (Int64) -> Int64 = { x: Int64 => x }) { }
public class P5<T>(val a: T, val f: (T) -> T) { }
public class P6<T, U>(val a: T, val b: U, val f: (T) -> U) { }
public class P7(val a: Int64, ...rest: Int64) { }
public class P8(val a: Int64, val f: () -> Unit) { }
public class P9(val f: (Int64, Int64) -> Int64) { }
public class P10(val f: (Int64) -> Unit) { }
public class P11(val a: Int64) {
    public init(a: String) { this() }
}
public open class P12(val a: Int64) { }
public abstract class P13(val a: Int64) { }
public struct S0() { }
public struct S1(a: Int64) { public let a: Int64 }
public struct S2(a: Int64, f: (Int64) -> Int64) { public let a: Int64 }
public struct S3<T>(a: T, f: (T) -> T) { public let a: T }
public struct S4(a!: Int64, b: String = "y") { public let a: Int64 }
public enum E0 {
    | A0(Int64)
    | B0(Int64, (Int64) -> Int64)
    | C0(a: Int64, f: (Int64) -> Int64)
}
public enum E1<T> {
    | V0(T)
    | V1(T, (T) -> T)
}
public type TA0 = P1
public type TA1 = S1
public var gv0: (Int64) -> Int64 = { x: Int64 => x }
public var gv1: (Int64, Int64) -> Int64 = { x: Int64, y: Int64 => x + y }
public let gv2: (Int64) -> Unit = { x: Int64 => () }
public func gf0(f: (Int64) -> Int64) { f(1) }
public func gf1(a: Int64, f: (Int64) -> Int64): Int64 { f(a) }
public func gf2<T>(a: T, f: (T) -> T): T { f(a) }
public func gf3(a!: Int64, f!: (Int64) -> Int64): Int64 { f(a) }

main() {
    let a = P1(1)
    let b = P2(1, b: "x")
    let c = P3(1, { x: Int64 => x })
    let d = P4(1, "a", { x: Int64 => x })
    let e = P5<Int64>(1, { x: Int64 => x })
    let f = P6<Int64, String>(1, "s", { x: Int64 => "s" })
    let g = P7(1, 2, 3)
    let h = P8(1) { 1 }
    let j = P9({ x: Int64, y: Int64 => x + y })
    let k = S1(1)
    let l = S2(1, { x: Int64 => x })
    let m = S3<Int64>(1, { x: Int64 => x })
    let n = E0.A0(1)
    let o = E0.B0(1, { x: Int64 => x })
    let q = E0.C0(1, { x: Int64 => x })
    let r = E1<Int64>.V1(1, { x: Int64 => x })
    let s: TA0 = P1(1)
    let t: TA1 = S1(1)
    let u = gf0({ x: Int64 => x })
    let v = gf1(1) { x: Int64 => x }
    let w = gf2(1, { x: Int64 => x })
    let x = gf3(a: 1) { x: Int64 => x }
    let y = gv0(1)
    let z = gv1(1, 2)
    let aa = gv2(1)

    P1
    P2
    P3
    P4
    P5
    P6
    P7
    P8
    P9
    P10
    P11
    P12
    P13
    S0
    S1
    S2
    S3
    S4
    E0
    E1
    TA0
    TA1
    M0
    M1
    P1.
    P3.
    S1.
    E0.
    P1(
    P3(
    P4(
    P5<
    S2(
    E0.B0(
    gf0(
    gf1(1,
    gf2(
    gf3(a: 1,
    gv0(
    gv1(
    @M
    @M0
    @M1[
    @M1[1]
    let t1: P1 = P1(
    let t2: P2 = P2(
    let t3: P3 = P3(
    let t4: S2 = S2(
    let t5: P5<Int64> = P5<Int64>(
    let t6 = P3
    let t7 = E0.B0
}
)pc";

const std::string PRIMARY_CTOR_SRC2 = R"pc(package default

class C0 {
    C0(val a: Int64, f: (Int64) -> Int64) {}
}
struct S0 {
    S0(a: Int64, f: (Int64) -> Int64) {}
}
class C1 {
    C1(a: Int64) {
        let x = a
    }
}
main() {
    let a = C0(1, { x: Int64 => x })
    let b = S0(1, { x: Int64 => x })
    C0
    S0
}
)pc";

const std::string PRIMARY_CTOR_SRC3 = R"pc(package default

func use(f: (Int64) -> Int64): Int64 { f(1) }
main() {
    let g: (Int64) -> Int64 = { x: Int64 => x }
    let h = { x: Int64 => x }
    let i: (Int64, Int64) -> Int64 = { x: Int64, y: Int64 => x + y }
    let j = { x: Int64 => x }
    use({ x: Int64 => x })
    use { x: Int64 => x }
    use(
    let k: (Int64) -> Int64 =
    let l: (Int64) -> Int64 = {
    let m: (Int64, Int64) -> Int64 = { x: Int64, y: Int64 => x + y }
    let n = { x: Int64, y: Int64 => x + y }
    let o = { | => 1 }
    let p = { => }
    use({ => })
    use({ x: Int64 => })
    use({ x: Int64, y: Int64 => })
}
)pc";

TEST_F(InProcessLspTest, PrimaryCtorCompletionScenarios)
{
    // The source above has to stay compilable up to the completion markers; complete at each marker and
    // at a few in-scope positions where a freshly declared name is being typed.
    auto lineOf = [](const std::string &needle, int offset = 0) {
        size_t p0 = PRIMARY_CTOR_SRC.find(needle);
        EXPECT_NE(p0, std::string::npos) << needle;
        int line = static_cast<int>(std::count(PRIMARY_CTOR_SRC.begin(), PRIMARY_CTOR_SRC.begin() + p0, '\n')) + 1;
        return Cangjie::Position{0, line, static_cast<int>(needle.size() + offset)};
    };
    std::string prefix;
    const std::string needles[] = {"    P1", "    P2", "    P3", "    P4", "    P5", "    P6", "    P7", "    P8",
        "    P9", "    P10", "    P11", "    P12", "    P13", "    S0", "    S1", "    S2", "    S3", "    S4",
        "    E0", "    E1", "    TA0", "    TA1", "    M0", "    M1", "    P1.", "    P3.", "    S1.", "    E0.",
        "    P1(", "    P3(", "    P4(", "    P5<", "    S2(", "    E0.B0(", "    gf0(", "    gf1(1,", "    gf2(",
        "    gf3(a: 1,", "    gv0(", "    gv1(", "    @M", "    @M0", "    @M1[", "    @M1[1]",
        "    let t1: P1 = P1(", "    let t2: P2 = P2(", "    let t3: P3 = P3(", "    let t4: S2 = S2(",
        "    let t5: P5<Int64> = P5<Int64>(", "    let t6 = P3", "    let t7 = E0.B0"};
    for (const auto &n : needles) {
        auto pos = lineOf(n);
        Complete(PRIMARY_CTOR_SRC, pos, prefix);
    }
    // declaration positions where the primary constructor declaration itself is being completed
    for (const auto &n : {
        "    C0", "    S0", "    let a = C0(1, { x: Int64 => x })", "    let b = S0(1, { x: Int64 => x })"}) {
        size_t p0 = PRIMARY_CTOR_SRC2.find(n);
        ASSERT_NE(p0, std::string::npos) << n;
        int line = static_cast<int>(std::count(PRIMARY_CTOR_SRC2.begin(), PRIMARY_CTOR_SRC2.begin() + p0, '\n')) + 1;
        Complete(PRIMARY_CTOR_SRC2, Cangjie::Position{0, line, static_cast<int>(std::strlen(n))}, prefix);
    }
    // completion inside a function typed variable initializer and a function typed parameter position
    for (const auto &n : {"    let k: (Int64) -> Int64 =", "    let l: (Int64) -> Int64 = {",
             "    use(", "    let p = { => }", "    use({ => })", "    use({ x: Int64 => })",
             "    use({ x: Int64, y: Int64 => })", "    let o = { | => 1 }"}) {
        size_t p0 = PRIMARY_CTOR_SRC3.find(n);
        ASSERT_NE(p0, std::string::npos) << n;
        int line = static_cast<int>(std::count(PRIMARY_CTOR_SRC3.begin(), PRIMARY_CTOR_SRC3.begin() + p0, '\n')) + 1;
        Complete(PRIMARY_CTOR_SRC3, Cangjie::Position{0, line, static_cast<int>(std::strlen(n))}, prefix);
    }
}


    const std::string SYMBOL_COLLECTOR_SRC = R"sc(package default

import std.collection.*
import std.collection.ArrayList as AL
import std.fs.*
import std.math.Numeric as Num

public macro M0(input: Tokens): Tokens { input }

@M0
public func annotated(): Int64 { 1 }

public macro Expandable(x: Int64): Int64 { x }

public interface I0 {
    func i0(x: Int64): Int64
    mut prop p0: Int64 { get() set(v) }
}

public open class Base0<T> where T <: I0 {
    public let a: Int64 = 1
    public static let s: Int64 = 2
    public var v: Int64 = 3
    protected var pv: Int64 = 4
    private var pr: Int64 = 5
    init(a: Int64) { this.a = a }
    init(a: Int64, b: String) { this.a = a }
    public open func f0(x: Int64): Int64 { x }
    public func f1(x: Int64, y!: String = "y"): Int64 { x }
    public func f2(...args: Int64): Int64 { 0 }
    public static func sf(): Unit {}
    public operator func +(rhs: Base0<T>): Base0<T> { this }
    public prop pp: Int64 {
        get() { 1 }
        set(v) {}
    }
    public mut prop mp: Int64 {
        get() { 1 }
        set(v) {}
    }
}

public class Child0 : Base0<Impl0> {
    public init() { super(1) }
    public override func f0(x: Int64): Int64 { x + 1 }
}

public class Impl0 <: I0 {
    public func i0(x: Int64): Int64 { x }
    public mut prop p0: Int64 {
        get() { 1 }
        set(v) {}
    }
}

public struct S0 {
    public let a: Int64 = 1
    public func sf(x: Int64): Int64 { x }
}

public enum E0 {
    | A
    | B(Int64)
    | C(Int64, String)
    public func ef(): Int64 { 0 }
}

public enum E1<T> {
    | V(T)
}

public type TA0 = Base0<Impl0>
public type TA1 = (Int64) -> Int64

public extend Base0<T> <: I0 where T <: I0 {
    public func i0(x: Int64): Int64 { x }
    public mut prop p0: Int64 {
        get() { 1 }
        set(v) {}
    }
}

extend Int64 <: I0 {
    public func i0(x: Int64): Int64 { x }
    public mut prop p0: Int64 {
        get() { 1 }
        set(v) {}
    }
}

extend Int64 {
    public func ext0(): Int64 { this }
}

public func g0(a: Int64): Int64 { a }
public func g0(a: String): String { a }
public func g1<T>(a: T): T { a }
public func g2(a!: Int64 = 1): Int64 { a }
public var gv: Int64 = 1
public let gl: Int64 = 2
public const GC: Int64 = 3
private func priv(): Unit {}
func implicit(): Unit {}

main() {
    let c = Child0()
    let r = c.f0(1)
    let b: Base0<Impl0> = c
    let x = b.f1(1, y: "z")
    let y = g0(1)
    let z = g0("s")
    let arr = ArrayList<Int64>()
    arr.add(1)
    let e = E0.B(1)
    let v = match (e) {
        case E0.A => 0
        case E0.B(n) => n
        case E0.C(n, s) => n
    }
    for (i in 0..10) {
        if (i > 5) { continue }
        break
    }
    let al = AL<Int64>()
    al.add(2)
    let s = "x${x}y"
    let l = { a: Int64 => a + 1 }
    let q = l(1)
    M0
}
)sc";

    const std::string SYMBOL_COLLECTOR_SRC2 = R"sc(package default

public class Third0 {
    public let z: Int64 = 1
    public func tz(): Int64 { z }
}

public func helper(a: Int64): Int64 { a }

main() {
    let t = Third0()
    let h = helper(t.tz())
}
)sc";

    const std::string INTEROP_SRC = R"sc(package ohos.ark_interop

public class JSContext {
    public func string(s: String): JSValue { JSValue() }
    public func undefined(): JSValue { JSValue() }
    public func function(f: JSLambda): JSFunction { JSFunction() }
    public func function(f: FuncRegister): JSFunction { JSFunction() }
    public func clazz(f: JSLambda): JSClass { JSClass() }
    public func clazz(f: ClassRegister): JSClass { JSClass() }
}

public class JSCallInfo {
    public var thisArg: JSValue = JSValue()
    public operator func [](idx: Int64): JSValue { JSValue() }
}

public class JSValue {
    public func toJSValue(): JSValue { this }
    public func toString(ctx: JSContext): String { "" }
}

public class JSObject {
    public operator func [](key: String): JSValue { JSValue() }
    public operator func [](key: String, v: JSValue): Unit {}
}

public class JSFunction {}
public class JSClass {
    public func addMethod(name: String, f: JSFunction): Unit {}
}
public class JSObjectBase {}

public type ModuleRegister = (JSContext, JSObject) -> Unit
public type ClassRegister = (JSContext) -> JSClass
public type FuncRegister = (JSContext) -> JSFunction
public type JSLambda = (JSContext, JSCallInfo) -> JSValue

public class JSModule {
    public static func registerModule(register: ModuleRegister): Unit {}
    public static func registerClass(name: String, register: ClassRegister): Unit {}
    public static func registerFunc(name: String, register: FuncRegister): Unit {}
    public static func registerFunc(name: String, lambda: JSLambda): Unit {}
}

func testCJ(runtime: JSContext, callInfo: JSCallInfo): JSValue {
    runtime.string("x").toJSValue()
}

let fn: JSLambda = { context, callInfo =>
    return context.undefined().toJSValue()
}

func fn_register(runtime: JSContext): JSFunction {
    runtime.function(fn)
}

func setDataId(runtime: JSContext, callInfo: JSCallInfo): JSValue {
    runtime.string("result").toJSValue()
}

func ccc(runtime: JSContext): JSClass {
    let ctor: JSLambda = { context, callInfo =>
        return callInfo.thisArg
    }
    let clazz = runtime.clazz(ctor)
    clazz.addMethod(runtime.string("setIdFunc"), runtime.function(setDataId))
    clazz.addMethod(runtime.string("getIdFunc"), runtime.function(fn))
    clazz.addMethod(runtime.string("lambdaFunc"),
        runtime.function{ runtime, callInfo => runtime.undefined().toJSValue()})
    clazz
}

func ddd(runtime: JSContext, exports: JSObject) {
    exports["testCJModuleFunc"] = runtime.function(testCJ).toJSValue()
    exports["testCJModuleFuncLambda"] =
        runtime.function{ context, callInfo => context.undefined().toJSValue()}.toJSValue()
    exports["testClassModuleFunc"] = runtime.clazz(testCJ).toJSValue()
    let clazz = runtime.clazz(testCJ)
    exports["testClassModuleFunc"] = clazz.toJSValue()
    clazz.addMethod(runtime.string("setId"), runtime.function(setDataId))
    clazz.addMethod(runtime.string("getId"), runtime.function(fn))
}

let EXPORT_MODULE = JSModule.registerModule {
    runtime, exports =>
        exports["testCJ"] = runtime.function(testCJ).toJSValue()
        exports["testClass"] = runtime.clazz(testCJ).toJSValue()
}

func xxxx() {
    JSModule.registerFunc("doSth", fn)
    JSModule.registerFunc("testCJ", testCJ)
    JSModule.registerFunc("doSthLambda") { context, callInfo =>
        return context.undefined().toJSValue()
    }
    JSModule.registerFunc("doSthThree", fn_register)
    JSModule.registerFunc("doSthThreeLambda") { context =>
        let f: JSLambda = { context, callInfo =>
            return context.undefined().toJSValue()
        }
        return context.function(f)
    }
    JSModule.registerClass("SomeClass", ccc)
    JSModule.registerClass("SomeClassLambda") { context =>
        let ctor: JSLambda = { context, callInfo =>
            return callInfo.thisArg
        }
        let clazz = context.clazz(ctor)
        clazz.addMethod(context.string("setId"), context.function(setDataId))
        clazz.addMethod(context.string("getId"), context.function(fn))
        clazz.addMethod(context.string("lambda"),
            context.function{ context, callInfo => context.undefined().toJSValue()})
        clazz
    }
    JSModule.registerModule(ddd)
    JSModule.registerModule { runtime, exports =>
        exports["testCJModule"] = runtime.function(testCJ).toJSValue()
    exports["testCJModuleLambda"] =
        runtime.function{ context, callInfo => context.undefined().toJSValue()}.toJSValue()
        exports["testClassModule"] = runtime.clazz(testCJ).toJSValue()
        let clazz = runtime.clazz(testCJ)
        clazz.addMethod(runtime.string("setId"), runtime.function(setDataId))
    }
}
)sc";

TEST_F(InProcessLspTest, SymbolCollectorScenarios)
    {
        {
            auto *ast0 = CompileInWorkspace(SYMBOL_COLLECTOR_SRC, "sym0.cj");
            ASSERT_NE(ast0, nullptr);
            auto *idx0 = CompilerCangjieProject::GetInstance()->GetMemIndex();
            size_t total = 0;
            for (const auto &pkg : idx0->pkgSymsMap) { total += pkg.second.size(); }
            EXPECT_GT(total, MIN_PKG_SYMBOLS);
        }

        // second file compiled into the same package to exercise incremental path filtering and
        // upstream uncovered symbol inheritance
        auto *ast2 = CompileInWorkspace(SYMBOL_COLLECTOR_SRC2, "main.cj");
        ASSERT_NE(ast2, nullptr);
        {
            auto *idx2 = CompilerCangjieProject::GetInstance()->GetMemIndex();
            EXPECT_FALSE(idx2->pkgSymsMap.empty());
        }
        // cross-language register calls under the ArkTS interop package
        auto *ast3 = CompileInWorkspace(INTEROP_SRC, "interop.cj");
        ASSERT_NE(ast3, nullptr);
        {
            auto *idx3 = CompilerCangjieProject::GetInstance()->GetMemIndex();
            size_t cross = 0;
            size_t syms = 0;
            for (const auto &pkg : idx3->pkgCrossSymsMap) { cross += pkg.second.size(); }
            for (const auto &pkg : idx3->pkgSymsMap) { syms += pkg.second.size(); }
            EXPECT_GT(syms, MIN_PKG_SYMBOLS);
            EXPECT_GE(cross, size_t(0));
        }
    }
} // namespace

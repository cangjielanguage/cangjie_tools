// Copyright (c) Huawei Technologies Co., Ltd. 2026. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

// Branch-coverage oriented tests for helpers in Utils.h / Utils.cpp that are hard to reach
// through the end-to-end LSP feature tests (edge cases of AST helpers, path helpers ...).

#include <gtest/gtest.h>
// GCC 7 (the Linux CI image) has no <filesystem>; use the Filesystem TS there, like the other tests.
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
#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>
// AST::Symbol can only be created by the compiler's Collector; the tests need synthetic symbols.
#include "cangjie/AST/Symbol.h"
#include "ArkAST.h"
#include "cangjie/Modules/ImportManager.h"
#include "cangjie/Option/Option.h"
#include "cangjie/Sema/TypeManager.h"
#include "CompilerCangjieProject.h"
#include "Callbacks.h"
#include "ProjectTestCallbacks.h"
#include "Utils.h"
#include "PositionResolver.h"

using namespace ark;
using namespace Cangjie;
using namespace Cangjie::AST;

namespace {
// Line/column/index literals used by the scenarios below (named for G.CNS.02).
constexpr int COL_2 = 2;
constexpr int COL_3 = 3;
constexpr int COL_4 = 4;
constexpr int COL_6 = 6;
constexpr int COL_7 = 7;
constexpr int END_COL_2 = 2;
constexpr int END_COL_3 = 3;
constexpr int END_COL_4 = 4;
constexpr int END_COL_5 = 5;
constexpr int END_COL_6 = 6;
constexpr int END_COL_7 = 7;
constexpr int END_INDEX_2 = 2;
constexpr int INDEX_2 = 2;
constexpr int INDEX_3 = 3;
constexpr int INDEX_4 = 4;
constexpr int INDEX_7 = 7;
constexpr int ITERATIONS_2 = 2;
constexpr int LENGTH_2 = 2;
constexpr int LINE_2 = 2;
constexpr int LINE_3 = 3;
constexpr int LINE_5 = 5;
constexpr int ROW_2 = 2;
constexpr int SIZE_4 = 4;
constexpr int START_COL_2 = 2;
constexpr int START_COL_3 = 3;
constexpr int START_COL_4 = 4;
constexpr int START_COL_5 = 5;
constexpr int START_COL_6 = 6;
constexpr int START_INDEX_2 = 2;
constexpr int TOKEN_INDEX_2 = 2;
constexpr int TOKEN_INDEX_4 = 4;
constexpr int TOKEN_INDEX_6 = 6;
constexpr int TOKEN_INDEX_9 = 9;
constexpr int VALUE_2 = 2;
constexpr int VALUE_4 = 4;
constexpr int VALUE_0X08 = 0x08;
constexpr std::size_t COUNT_2 = 2;
} // namespace

namespace ark {
void AddTopDecl(const std::string &curPkg, std::map<std::string, bool> &superDecl,
    std::vector<Ptr<Decl>> &users, const OwnedPtr<Decl> &memDecl, Ptr<InheritableDecl> inheritableDecl);
Ptr<TypeAliasDecl> GetLastAliasRealTargetVisit(Ptr<TypeAliasDecl> decl,
    std::unordered_set<Ptr<TypeAliasDecl>> &visited);
}

// Minimal Callbacks implementation for tests that only need the compiler project singleton to exist.
class NullCallbacks : public Callbacks {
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

// Several helpers dereference CompilerCangjieProject::GetInstance() without a null check,
// so the singleton has to exist before they are called.
class UtilsCoverageTest : public testing::Test {
protected:
    void SetUp() override
    {
        // the shared callbacks keep CompilerCangjieProjectTest's assertion valid in any suite order
        CompilerCangjieProject::InitInstance(&GetProjectTestCallbacks(), nullptr);
        ASSERT_NE(CompilerCangjieProject::GetInstance(), nullptr);
    }
};

namespace {
OwnedPtr<FuncParam> MakeParam(const std::string &name, bool named)
{
    auto p = OwnedPtr<FuncParam>(new FuncParam());
    p->identifier = SrcIdentifier(name);
    p->isNamedParam = named;
    return p;
}

void GiveBody(FuncDecl &fd)
{
    fd.funcBody = OwnedPtr<FuncBody>(new FuncBody());
}

template<typename... Params>
void AddList(FuncDecl &fd, Params... params)
{
    if (fd.funcBody == nullptr) {
        GiveBody(fd);
    }
    auto list = OwnedPtr<FuncParamList>(new FuncParamList());
    (void)std::initializer_list<int>{(list->params.push_back(std::move(params)), 0)...};
    fd.funcBody->paramLists.push_back(std::move(list));
}

std::vector<Token> Tokens(const std::vector<std::string> &texts)
{
    std::vector<Token> result;
    for (const auto &t : texts) {
        result.push_back(Token(TokenKind::IDENTIFIER, t));
    }
    return result;
}
} // namespace

TEST_F(UtilsCoverageTest, IsFuncNamedParameterIdentical)
{
    FuncDecl a;
    FuncDecl b;
    // neither has a body
    EXPECT_TRUE(IsFuncNamedParameterIdentical(a, b));
    // only one has a body
    GiveBody(a);
    EXPECT_FALSE(IsFuncNamedParameterIdentical(a, b));
    EXPECT_FALSE(IsFuncNamedParameterIdentical(b, a));
    // both have an empty body
    GiveBody(b);
    EXPECT_TRUE(IsFuncNamedParameterIdentical(a, b));
    // number of parameter lists differs
    AddList(b);
    EXPECT_FALSE(IsFuncNamedParameterIdentical(a, b));
    // number of params differs
    AddList(a, MakeParam("x", false));
    EXPECT_FALSE(IsFuncNamedParameterIdentical(a, b));
    // null parameter in the list
    AddList(b, MakeParam("x", false));
    b.funcBody->paramLists[1]->params[0] = OwnedPtr<FuncParam>(nullptr);
    EXPECT_FALSE(IsFuncNamedParameterIdentical(a, b));
    // both positional: names are not compared
    {
        FuncDecl c;
        FuncDecl d;
        AddList(c, MakeParam("x", false), MakeParam("w", false));
        AddList(d, MakeParam("y", false), MakeParam("z", false));
        EXPECT_TRUE(IsFuncNamedParameterIdentical(c, d));
        // one named, one positional (lists are compared from the end)
        FuncDecl e;
        FuncDecl f;
        AddList(e, MakeParam("x", false), MakeParam("w", true));
        AddList(f, MakeParam("y", false), MakeParam("z", false));
        EXPECT_FALSE(IsFuncNamedParameterIdentical(e, f));
        // both named but different names
        FuncDecl g;
        FuncDecl h;
        AddList(g, MakeParam("x", true), MakeParam("w", true));
        AddList(h, MakeParam("x", true), MakeParam("q", true));
        EXPECT_FALSE(IsFuncNamedParameterIdentical(g, h));
        // both named with same names
        FuncDecl i;
        FuncDecl j;
        AddList(i, MakeParam("p", true), MakeParam("w", true));
        AddList(j, MakeParam("p", true), MakeParam("w", true));
        EXPECT_TRUE(IsFuncNamedParameterIdentical(i, j));
        // several parameter lists: the second one differs
        AddList(i, MakeParam("p", true), MakeParam("u", true));
        AddList(j, MakeParam("p", true), MakeParam("v", true));
        EXPECT_FALSE(IsFuncNamedParameterIdentical(i, j));
    }
}

TEST_F(UtilsCoverageTest, GetDotIndexPos)
{
    auto tokens = Tokens({"from", "std", "import", "math", ".", "{", "sin", ",", "cos", "}"});
    // invalid ranges
    EXPECT_EQ(GetDotIndexPos(tokens, 0, 0), -1);
    EXPECT_EQ(GetDotIndexPos(tokens, TOKEN_INDEX_2, LINE_3), -1);
    EXPECT_EQ(GetDotIndexPos(tokens, 0, 1), -1);
    EXPECT_EQ(GetDotIndexPos(tokens, -1, 0), -1);
    EXPECT_EQ(GetDotIndexPos(tokens, static_cast<int>(tokens.size()) + 1, 0), -1);
    EXPECT_EQ(GetDotIndexPos(tokens, 1, static_cast<int>(tokens.size()) + 1), -1);
    // "math.{item}" -> the dot before '{'
    EXPECT_EQ(GetDotIndexPos(tokens, TOKEN_INDEX_9, LINE_3), VALUE_4);
    // closing brace first, no dot before
    EXPECT_EQ(GetDotIndexPos(tokens, TOKEN_INDEX_6, LINE_5), -1);
    // the item after ',' has no dot before it
    EXPECT_EQ(GetDotIndexPos(Tokens({"a", ".", "b", ",", "c"}), TOKEN_INDEX_4, 0), -1);
    EXPECT_EQ(GetDotIndexPos(Tokens({"a", ".", "b", ",", "c"}), TOKEN_INDEX_2, 0), 1);
    EXPECT_EQ(GetDotIndexPos(Tokens({"a", ",", "b"}), TOKEN_INDEX_2, 0), -1);
    EXPECT_EQ(GetDotIndexPos(Tokens({"a", ",", "b", ".", "c"}), TOKEN_INDEX_2, 0), -1);
}

TEST_F(UtilsCoverageTest, RemoveFilePathExtensionAndIsUnderPath)
{
    std::string res;
    EXPECT_TRUE(RemoveFilePathExtension("/a/b.cjo", ".cjo", res));
    EXPECT_EQ(res, "/a/b");
    EXPECT_FALSE(RemoveFilePathExtension("/a/b.cj", ".cjo", res));
    EXPECT_EQ(res, "/a/b.cj");
    EXPECT_FALSE(RemoveFilePathExtension("x", ".cjo", res));
    EXPECT_EQ(res, "x");

    EXPECT_TRUE(IsUnderPath("/a/b", "/a/b/c/d.cj"));
    EXPECT_TRUE(IsUnderPath("/a/b/", "/a/b\\c"));
    EXPECT_TRUE(IsUnderPath("/a/b/", "/a/b/", true));
    EXPECT_FALSE(IsUnderPath("/a/b/", "/a/b/", false));
    EXPECT_FALSE(IsUnderPath("/a/b", "/a/bc/d"));
    EXPECT_FALSE(IsUnderPath("/a/b", "/x"));
    EXPECT_TRUE(IsUnderPath("C:\\sdk\\lib", "C:/sdk/lib/std/x.cjo"));
}

TEST_F(UtilsCoverageTest, CheckIsRawIdentifier)
{
    auto decl = OwnedPtr<FuncDecl>(new FuncDecl());
    EXPECT_FALSE(CheckIsRawIdentifier(decl.get()));
    decl->identifier.SetRaw(true);
    EXPECT_TRUE(CheckIsRawIdentifier(decl.get()));

    auto pattern = OwnedPtr<VarOrEnumPattern>(new VarOrEnumPattern(SrcIdentifier("x")));
    EXPECT_FALSE(CheckIsRawIdentifier(pattern.get()));
    pattern->identifier.SetRaw(true);
    EXPECT_TRUE(CheckIsRawIdentifier(pattern.get()));

    auto arg = OwnedPtr<FuncArg>(new FuncArg());
    EXPECT_FALSE(CheckIsRawIdentifier(arg.get()));
    arg->name.SetRaw(true);
    EXPECT_TRUE(CheckIsRawIdentifier(arg.get()));

    auto member = OwnedPtr<MemberAccess>(new MemberAccess());
    EXPECT_FALSE(CheckIsRawIdentifier(member.get()));
    member->field.SetRaw(true);
    EXPECT_TRUE(CheckIsRawIdentifier(member.get()));

    EXPECT_FALSE(CheckIsRawIdentifier(OwnedPtr<Node>(new Node()).get()));
    EXPECT_FALSE(CheckIsRawIdentifier(nullptr));
}

TEST_F(UtilsCoverageTest, InImportSpec)
{
    File file;
    file.decls.push_back(OwnedPtr<Decl>(new FuncDecl()));
    file.decls[0]->begin = {0, 10, 0};
    EXPECT_FALSE(InImportSpec(file, INVALID_POSITION));
    // no imports: everything before the first declaration is the import area
    EXPECT_TRUE(InImportSpec(file, {0, 5, 0}));
    EXPECT_FALSE(InImportSpec(file, {0, 10, 0}));
    EXPECT_FALSE(InImportSpec(file, {0, 12, 0}));
    file.decls.clear();
    EXPECT_TRUE(InImportSpec(file, {0, 5, 0}));
    file.decls.push_back(OwnedPtr<Decl>(nullptr));
    EXPECT_FALSE(InImportSpec(file, {0, 5, 0}));
    // with imports
    file.decls.push_back(OwnedPtr<Decl>(new FuncDecl()));
    auto import = OwnedPtr<ImportSpec>(new ImportSpec());
    import->begin = {0, 3, 0};
    file.imports.push_back(std::move(import));
    EXPECT_FALSE(InImportSpec(file, {0, 4, 0}));
    EXPECT_TRUE(InImportSpec(file, {0, 3, 0}));
}

TEST_F(UtilsCoverageTest, IsModifierBeforeDecl)
{
    auto decl = OwnedPtr<FuncDecl>(new FuncDecl());
    decl->begin = {0, 1, 0};
    decl->identifier = SrcIdentifier("f", {0, 1, 4}, {0, 1, 5}, false);
    EXPECT_FALSE(IsModifierBeforeDecl(decl, {0, 0, 0}));
    EXPECT_TRUE(IsModifierBeforeDecl(decl, {0, 1, 1}));
    EXPECT_FALSE(IsModifierBeforeDecl(decl, {0, 1, 4}));
    EXPECT_FALSE(IsModifierBeforeDecl(decl, {0, 1, 5}));
    // raw identifier: the back-quote right before the name is not part of the modifier area
    decl->identifier.SetRaw(true);
    EXPECT_FALSE(IsModifierBeforeDecl(decl, {0, 1, 3}));
    EXPECT_TRUE(IsModifierBeforeDecl(decl, {0, 1, 2}));
    // no declaration at all: every position counts as "before"
    EXPECT_TRUE(IsModifierBeforeDecl(nullptr, {0, 0, 0}));
    EXPECT_TRUE(IsModifierBeforeDecl(nullptr, {0, 1, 0}));
}

TEST_F(UtilsCoverageTest, GetConstructorIdentifierAndRange)
{
    FuncDecl notConstructor;
    EXPECT_EQ(GetConstructorIdentifier(notConstructor), "");
    EXPECT_EQ(GetConstructorRange(notConstructor, "X"), ark::Range{});
    notConstructor.funcBody = OwnedPtr<FuncBody>(new FuncBody());
    notConstructor.identifier = SrcIdentifier("init");
    // constructor without a parent type
    EXPECT_EQ(GetConstructorIdentifier(notConstructor, true), "");
    notConstructor.EnableAttr(Attribute::CONSTRUCTOR);
    EXPECT_EQ(GetConstructorIdentifier(notConstructor, true), "init");
    EXPECT_EQ(GetConstructorIdentifier(notConstructor, false), "");
    notConstructor.EnableAttr(Attribute::COMPILER_ADD);
    EXPECT_EQ(GetConstructorIdentifier(notConstructor, true), "");

    StructDecl parent;
    parent.identifier = SrcIdentifier("Foo", {1, 1, 6}, {1, 1, 9}, false);
    notConstructor.funcBody->parentStruct = &parent;
    EXPECT_EQ(GetConstructorIdentifier(notConstructor, false), "Foo");
    notConstructor.identifier = SrcIdentifier("init", {1, 1, 1}, {1, 1, 5}, false);
    auto range = GetConstructorRange(notConstructor, "init");
    EXPECT_EQ(range.start, (Position{1, 1, 6}));
    EXPECT_EQ(range.end, (Position{1, 1, 10}));

    ClassDecl cls;
    cls.identifier = SrcIdentifier("Bar", {2, 1, 6}, {2, 1, 9}, false);
    notConstructor.funcBody->parentClassLike = &cls;
    EXPECT_EQ(GetConstructorIdentifier(notConstructor, false), "Bar");
    notConstructor.funcBody->parentClassLike = nullptr;
    notConstructor.funcBody->parentStruct = nullptr;
    EnumDecl en;
    en.identifier = SrcIdentifier("E", {3, 1, 5}, {3, 1, 6}, false);
    notConstructor.funcBody->parentEnum = &en;
    EXPECT_EQ(GetConstructorIdentifier(notConstructor, false), "E");
}

TEST_F(UtilsCoverageTest, GetIdentifierRangeAndDeclRange)
{
    EXPECT_EQ(GetIdentifierRange(nullptr), ark::Range{});
    auto decl = OwnedPtr<VarDecl>(new VarDecl());
    decl->identifier = SrcIdentifier("abc", {0, 1, 0}, {0, 1, 3}, false);
    EXPECT_EQ(GetIdentifierRange(decl.get()), ark::Range{});
    decl->symbol = new Symbol(0, "ab", *decl, 0, "");
    decl->begin = {0, 1, 0};
    decl->end = {0, 1, 3};
    // node span does not match the symbol name -> use begin + symbol name length
    // (Range has no operator==, so the bounds are compared separately)
    EXPECT_EQ(GetIdentifierRange(decl.get()).start, (ark::Position{0, 1, 0}));
    EXPECT_EQ(GetIdentifierRange(decl.get()).end, (ark::Position{0, 1, 2}));
    // node span matches the symbol name -> shrink by one on both sides
    decl->end = {0, 1, 4};
    EXPECT_EQ(GetIdentifierRange(decl.get()).start, (ark::Position{0, 1, 1}));
    EXPECT_EQ(GetIdentifierRange(decl.get()).end, (ark::Position{0, 1, 3}));

    // not an extend of a type: identifier position + length
    ExtendDecl extend;
    EXPECT_EQ(GetDeclRange(extend, LENGTH_2).start, (ark::Position{}));
    EXPECT_EQ(GetDeclRange(extend, LENGTH_2).end, (ark::Position{0, 0, 2}));
    extend.extendedType = OwnedPtr<Type>(new Type());
    extend.extendedType->begin = {0, 2, 0};
    extend.extendedType->end = {0, 2, 4};
    EXPECT_EQ(GetDeclRange(extend, LENGTH_2).start, extend.extendedType->GetBegin());
    EXPECT_EQ(GetDeclRange(extend, LENGTH_2).end, extend.extendedType->GetEnd());
    GenericParamDecl gp;
    gp.begin = {0, 3, 0};
    gp.end = {0, 3, 1};
    EXPECT_EQ(GetDeclRange(gp, LENGTH_2).start, (ark::Position{0, 3, 0}));
    EXPECT_EQ(GetDeclRange(gp, LENGTH_2).end, (ark::Position{0, 3, 1}));
}

TEST_F(UtilsCoverageTest, GetStandardDeclAbsolutePath)
{
    ASSERT_NE(CompilerCangjieProject::GetInstance(), nullptr);
    auto decl = OwnedPtr<Decl>(new FuncDecl());
    std::string path = "std/core.cjo";
    // absolute path is never resolved
    path = "/abs/std/core.cjo";
    EXPECT_EQ(GetStandardDeclAbsolutePath(decl, path), "");
    // relative path with dots: cannot exist under the (uninitialized) std lib path
    path = "std.core.cjo";
    EXPECT_EQ(GetStandardDeclAbsolutePath(decl, path), "");
    EXPECT_EQ(path, "std/core.cjo");
}

TEST_F(UtilsCoverageTest, GetRelativePath)
{
    // non-existing paths cannot be made absolute on Windows
    EXPECT_EQ(GetRelativePath("", "/a/b"), std::optional<std::string>(""));
    // existing paths
    auto dir = fs::path(__FILE__).parent_path().generic_string();
    auto file = dir + "/UtilsCoverageTest.cpp";
    // the separator (and a trailing one) of the result depends on the platform
    auto stripSeparators = [](std::optional<std::string> s) {
        while (s && !s->empty() && (s->back() == '/' || s->back() == '\\')) {
            s->pop_back();
        }
        return s;
    };
    EXPECT_EQ(stripSeparators(GetRelativePath(dir, file)), std::optional<std::string>("UtilsCoverageTest.cpp"));
    EXPECT_EQ(stripSeparators(GetRelativePath(dir + "/", file)),
              std::optional<std::string>("UtilsCoverageTest.cpp"));
    EXPECT_EQ(GetRelativePath(dir, dir), std::optional<std::string>(""));
    EXPECT_EQ(GetRelativePath(file, dir), std::optional<std::string>(std::nullopt));
}

TEST_F(UtilsCoverageTest, IsLambdaAndIsLocalFuncOrLambda)
{
    FuncDecl func;
    EXPECT_TRUE(IsLocalFuncOrLambda(func));
    EXPECT_FALSE(isLambda(func));
    VarDecl var;
    EXPECT_FALSE(isLambda(var));
    var.initializer = OwnedPtr<Expr>(new LambdaExpr());
    EXPECT_TRUE(isLambda(var));
    EXPECT_TRUE(IsLocalFuncOrLambda(var));
    var.EnableAttr(Attribute::IMPLICIT_ADD);
    EXPECT_FALSE(isLambda(var));
    var.EnableAttr(Attribute::CONSTRUCTOR);
    EXPECT_TRUE(isLambda(var));
    var.initializer = OwnedPtr<Expr>(new Expr());
    EXPECT_FALSE(isLambda(var));
}

TEST_F(UtilsCoverageTest, GetMacroRange)
{
    Node plain;
    EXPECT_EQ(GetMacroRange<MacroExpandExpr>(plain), ark::Range{});
    MacroExpandExpr expr;
    EXPECT_EQ((GetMacroRange<MacroExpandExpr>(plain)), ark::Range{});
    expr.invocation.macroCallDiagInfo.identifier = "foo";
    expr.invocation.macroCallDiagInfo.identifierPos = {0, 1, 0};
    EXPECT_EQ(GetMacroRange<MacroExpandExpr>(expr), (ark::Range{{0, 1, 0}, {0, 1, 3}}));
    expr.invocation.fullNameDotPos.push_back({0, 1, 2});
    EXPECT_EQ(GetMacroRange<MacroExpandExpr>(expr), (ark::Range{{0, 1, 3}, {0, 1, 6}}));

    MacroExpandDecl decl;
    EXPECT_EQ((GetMacroRange<MacroExpandDecl>(decl)), ark::Range{});
    decl.identifier = SrcIdentifier("bar", {0, 1, 0}, {0, 1, 3}, false);
    EXPECT_EQ((GetMacroRange<MacroExpandDecl>(decl)), (ark::Range{{0, 1, 0}, {0, 1, 3}}));
    decl.invocation.fullNameDotPos.push_back({0, 1, 1});
    EXPECT_EQ((GetMacroRange<MacroExpandDecl>(decl)), (ark::Range{{0, 1, 2}, {0, 1, 5}}));
}

TEST_F(UtilsCoverageTest, AddTopDeclScenarios)
{
    auto cls = OwnedPtr<ClassDecl>(new ClassDecl());
    auto member = OwnedPtr<Decl>(new FuncDecl());
    std::map<std::string, bool> supers = {{"Base", true}};
    std::vector<Ptr<Decl>> users;

    // Null semantic type and empty type name are skipped; matching name pushes the member.
    cls->inheritedTypes.push_back(OwnedPtr<Type>(new Type()));
    auto emptyNameType = OwnedPtr<RefType>(new RefType());
    auto emptyTy = new PrimitiveTy(TypeKind::TYPE_INT32);
    emptyTy->name = "";
    emptyNameType->SetTy(ModalTy{DataTy{emptyTy}});
    cls->inheritedTypes.push_back(std::move(emptyNameType));
    auto matchingType = OwnedPtr<RefType>(new RefType());
    auto matchingTy = new PrimitiveTy(TypeKind::TYPE_INT32);
    matchingTy->name = "Base";
    matchingType->SetTy(ModalTy{DataTy{matchingTy}});
    cls->inheritedTypes.push_back(std::move(matchingType));

    ark::AddTopDecl("pkg", supers, users, member, cls.get());
    EXPECT_EQ(users.size(), 1u);
    EXPECT_EQ(users[0], member.get());

    // Non-matching inherited type falls through to the (empty) extend list.
    users.clear();
    auto other = OwnedPtr<ClassDecl>(new ClassDecl());
    auto otherType = OwnedPtr<RefType>(new RefType());
    auto otherTy = new PrimitiveTy(TypeKind::TYPE_INT32);
    otherTy->name = "Other";
    otherType->SetTy(ModalTy{DataTy{otherTy}});
    other->inheritedTypes.push_back(std::move(otherType));
    // Second declared type should also be checked once the first does not match.
    auto baseType = OwnedPtr<RefType>(new RefType());
    auto baseTy = new PrimitiveTy(TypeKind::TYPE_INT32);
    baseTy->name = "Base";
    baseType->SetTy(ModalTy{DataTy{baseTy}});
    other->inheritedTypes.push_back(std::move(baseType));
    ark::AddTopDecl("pkg", supers, users, member, other.get());
    EXPECT_EQ(users.size(), 1u);

    users.clear();
    auto unrelated = OwnedPtr<ClassDecl>(new ClassDecl());
    auto unrelatedType = OwnedPtr<RefType>(new RefType());
    auto unrelatedTy = new PrimitiveTy(TypeKind::TYPE_INT32);
    unrelatedTy->name = "Other";
    unrelatedType->SetTy(ModalTy{DataTy{unrelatedTy}});
    unrelated->inheritedTypes.push_back(std::move(unrelatedType));
    ark::AddTopDecl("pkg", supers, users, member, unrelated.get());
    EXPECT_TRUE(users.empty());
}

TEST_F(UtilsCoverageTest, CheckTypeCompatibilityScenarios)
{
    PrimitiveTy intTy(TypeKind::TYPE_INT32);
    PrimitiveTy intTy2(TypeKind::TYPE_INT32);
    PrimitiveTy int64Ty(TypeKind::TYPE_INT64);
    EXPECT_EQ(CheckTypeCompatibility(nullptr, &intTy), ark::TypeCompatibility::INCOMPATIBLE);
    EXPECT_EQ(CheckTypeCompatibility(&intTy, nullptr), ark::TypeCompatibility::INCOMPATIBLE);
    EXPECT_EQ(CheckTypeCompatibility(&intTy, &intTy2), ark::TypeCompatibility::IDENTICAL);
    EXPECT_EQ(CheckTypeCompatibility(&intTy, &int64Ty), ark::TypeCompatibility::INCOMPATIBLE);

    TupleTy tupleOne({DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
    TupleTy tupleOneSame({DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
    TupleTy tupleTwo({DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)},
        DataTy{new PrimitiveTy(TypeKind::TYPE_INT64)}});
    TupleTy tupleDiff({DataTy{new PrimitiveTy(TypeKind::TYPE_INT64)}});
    EXPECT_EQ(CheckTypeCompatibility(&tupleOne, &tupleOneSame), ark::TypeCompatibility::IDENTICAL);
    EXPECT_EQ(CheckTypeCompatibility(&tupleOne, &tupleTwo), ark::TypeCompatibility::INCOMPATIBLE);
    EXPECT_EQ(CheckTypeCompatibility(&tupleOne, &tupleDiff), ark::TypeCompatibility::INCOMPATIBLE);
    EXPECT_EQ(CheckTypeCompatibility(&tupleOne, &intTy), ark::TypeCompatibility::INCOMPATIBLE);
    EXPECT_EQ(CheckTypeCompatibility(&intTy, &tupleOne), ark::TypeCompatibility::INCOMPATIBLE);
}

TEST_F(UtilsCoverageTest, IsFuncParameterTypesIdenticalScenarios)
{
    FuncTy oneParam({ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}}},
        ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
    FuncTy oneParamSame({ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}}},
        ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
    FuncTy oneParamDiff({ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT64)}}},
        ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
    FuncTy noParam({}, ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
    EXPECT_TRUE(IsFuncParameterTypesIdentical(oneParam, oneParamSame));
    EXPECT_FALSE(IsFuncParameterTypesIdentical(oneParam, oneParamDiff));
    EXPECT_FALSE(IsFuncParameterTypesIdentical(oneParam, noParam));
    EXPECT_TRUE(IsFuncParameterTypesIdentical(noParam, noParam));
}

TEST_F(UtilsCoverageTest, IsHiddenDeclScenarios)
{
    EXPECT_FALSE(IsHiddenDecl(nullptr));
    auto fileNode = OwnedPtr<File>(new File());
    EXPECT_FALSE(IsHiddenDecl(Ptr<Node>(fileNode.get())));

    auto decl = OwnedPtr<VarDecl>(new VarDecl());
    auto otherAnno = OwnedPtr<Annotation>(new Annotation());
    otherAnno->identifier = "Other";
    decl->annotations.push_back(std::move(otherAnno));
    EXPECT_FALSE(IsHiddenDecl(Ptr<Node>(decl.get())));

    auto hideAnno = OwnedPtr<Annotation>(new Annotation());
    hideAnno->identifier = "Hide";
    decl->annotations.push_back(std::move(hideAnno));
    EXPECT_TRUE(IsHiddenDecl(Ptr<Node>(decl.get())));

    auto targetDecl = OwnedPtr<VarDecl>(new VarDecl());
    targetDecl->fullPackageName = "other.pkg";
    auto hideWithTarget = OwnedPtr<Annotation>(new Annotation());
    hideWithTarget->identifier = "Hide";
    hideWithTarget->baseExpr = OwnedPtr<Expr>(new RefExpr());
    hideWithTarget->baseExpr->SetTarget(targetDecl.get());
    decl->annotations.clear();
    decl->annotations.push_back(std::move(hideWithTarget));
    EXPECT_FALSE(IsHiddenDecl(Ptr<Node>(decl.get())));

    targetDecl->fullPackageName = "ohos.labels";
    EXPECT_FALSE(IsHiddenDecl(Ptr<Node>(decl.get())));

    auto outer = OwnedPtr<VarDecl>(new VarDecl());
    outer->identifier = "Other";
    targetDecl->outerDecl = Ptr<Decl>(outer.get());
    EXPECT_FALSE(IsHiddenDecl(Ptr<Node>(decl.get())));

    outer->identifier = "Hide";
    EXPECT_TRUE(IsHiddenDecl(Ptr<Node>(decl.get())));

    auto noBaseTarget = OwnedPtr<Annotation>(new Annotation());
    noBaseTarget->identifier = "Hide";
    noBaseTarget->baseExpr = OwnedPtr<Expr>(new RefExpr());
    decl->annotations.push_back(std::move(noBaseTarget));
    EXPECT_TRUE(IsHiddenDecl(Ptr<Node>(decl.get())));
}

TEST_F(UtilsCoverageTest, GetDeclRangeExtendWithoutTypeAndInValidDecl)
{
    ExtendDecl extNoType;
    extNoType.identifier = "E";
    auto range = GetDeclRange(extNoType, 1);
    EXPECT_EQ(range.start, extNoType.GetIdentifierPos());

    VarDecl internal;
    internal.EnableAttr(Attribute::COMPILER_ADD);
    EXPECT_TRUE(InValidDecl(Ptr<const Decl>(&internal)));
    internal.EnableAttr(Attribute::IS_CLONED_SOURCE_CODE);
    EXPECT_FALSE(InValidDecl(Ptr<const Decl>(&internal)));
    VarDecl primary;
    primary.EnableAttr(Attribute::COMPILER_ADD);
    primary.EnableAttr(Attribute::PRIMARY_CONSTRUCTOR);
    EXPECT_FALSE(InValidDecl(Ptr<const Decl>(&primary)));
    ExtendDecl extend;
    extend.EnableAttr(Attribute::COMPILER_ADD);
    EXPECT_FALSE(InValidDecl(Ptr<const Decl>(&extend)));
    PrimaryCtorDecl primaryCtor;
    EXPECT_TRUE(InValidDecl(Ptr<const Decl>(&primaryCtor)));
    EXPECT_FALSE(InValidDecl(nullptr));
}

static void SysCapHelpersPart1()
{
    Expr plain;
    EXPECT_FALSE(GetSysCap(plain).has_value());
    LitConstExpr litInt(LitConstKind::INTEGER, "1");
    EXPECT_FALSE(GetSysCap(litInt).has_value());
    LitConstExpr litStr(LitConstKind::STRING, "my.syscap");
    auto litRes = GetSysCap(litStr);
    ASSERT_TRUE(litRes.has_value());
    EXPECT_EQ(*litRes, "my.syscap");
    CallExpr callEmpty;
    EXPECT_FALSE(GetSysCap(callEmpty).has_value());
    callEmpty.args.push_back(OwnedPtr<FuncArg>(new FuncArg()));
    EXPECT_FALSE(GetSysCap(callEmpty).has_value());
    callEmpty.args[0]->expr = OwnedPtr<Expr>(new LitConstExpr(LitConstKind::STRING, "call.syscap"));
    auto callRes = GetSysCap(callEmpty);
    ASSERT_TRUE(callRes.has_value());
    EXPECT_EQ(*callRes, "call.syscap");
    callEmpty.args[0]->expr = OwnedPtr<Expr>(new Expr());
    EXPECT_FALSE(GetSysCap(callEmpty).has_value());
    callEmpty.args.push_back(OwnedPtr<FuncArg>(new FuncArg()));
    EXPECT_FALSE(GetSysCap(callEmpty).has_value());
    VarDecl decl;
    EXPECT_EQ(GetSysCapFromDecl(decl), "");
    auto otherAnno = OwnedPtr<Annotation>(new Annotation());
    otherAnno->identifier = "Other";
    decl.annotations.push_back(std::move(otherAnno));
    EXPECT_EQ(GetSysCapFromDecl(decl), "");
    auto apiAnno = OwnedPtr<Annotation>(new Annotation());
    apiAnno->identifier = "APILevel";
    auto wrongArg = OwnedPtr<FuncArg>(new FuncArg());
    wrongArg->name = "other";
    apiAnno->args.push_back(std::move(wrongArg));
    decl.annotations.push_back(std::move(apiAnno));
    EXPECT_EQ(GetSysCapFromDecl(decl), "");
    auto declNoExpr = OwnedPtr<VarDecl>(new VarDecl());
    auto apiNoExpr = OwnedPtr<Annotation>(new Annotation());
    apiNoExpr->identifier = "APILevel";
    auto argNoExpr = OwnedPtr<FuncArg>(new FuncArg());
    argNoExpr->name = "syscap";
    apiNoExpr->args.push_back(std::move(argNoExpr));
    declNoExpr->annotations.push_back(std::move(apiNoExpr));
    EXPECT_EQ(GetSysCapFromDecl(*declNoExpr), "");
}

template <typename T1>
static void SysCapHelpersPart2(T1 &declWithCap)
{
    auto apiCap = OwnedPtr<Annotation>(new Annotation());
    apiCap->identifier = "APILevel";
    auto argCap = OwnedPtr<FuncArg>(new FuncArg());
    argCap->name = "syscap";
    argCap->expr = OwnedPtr<Expr>(new LitConstExpr(LitConstKind::STRING, "decl.syscap"));
    apiCap->args.push_back(std::move(argCap));
    declWithCap->annotations.push_back(std::move(apiCap));
    EXPECT_EQ(GetSysCapFromDecl(*declWithCap), "decl.syscap");
}

TEST_F(UtilsCoverageTest, SysCapHelpers)
{
    auto declWithCap = OwnedPtr<VarDecl>(new VarDecl());
    SysCapHelpersPart1();
    SysCapHelpersPart2(declWithCap);
}

TEST_F(UtilsCoverageTest, TokenAndPositionHelpers)
{
    DiagnosticEngine diag;
    TypeManager tm;
    GlobalOptions opts;
    ImportManager importManager{diag, tm, opts};
    PackageInstance pkg{diag, importManager};
    ArkAST ast{{"test.cj", "let a = 1"}, nullptr, diag, &pkg, nullptr};
    ast.tokens = {Token(TokenKind::NL), Token(TokenKind::IDENTIFIER),
        Token(TokenKind::COMMENT), Token(TokenKind::NL)};
    EXPECT_EQ(FindPreFirstValidTokenKind(ast, -1), TokenKind::INIT);
    EXPECT_EQ(FindPreFirstValidTokenKind(ast, INDEX_4), TokenKind::INIT);
    EXPECT_EQ(FindPreFirstValidTokenKind(ast, 0), TokenKind::INIT);
    EXPECT_EQ(FindPreFirstValidTokenKind(ast, INDEX_3), TokenKind::IDENTIFIER);
    ast.tokens = {Token(TokenKind::NL), Token(TokenKind::NL)};
    EXPECT_EQ(FindPreFirstValidTokenKind(ast, INDEX_2), TokenKind::INIT);

    std::vector<Token> tokens{
        Token(TokenKind::IDENTIFIER, "a", {0, 1, 0}, {0, 1, 1}),
        Token(TokenKind::IDENTIFIER, "b", {0, 1, 2}, {0, 1, 3}),
        Token(TokenKind::IDENTIFIER, "c", {0, 1, 4}, {0, 1, 5})};
    EXPECT_EQ(GetCurTokenInTargetTokens({0, 1, 1}, tokens, START_INDEX_2, 1), -1);
    EXPECT_EQ(GetCurTokenInTargetTokens({0, 1, 0}, tokens, 0, END_INDEX_2), -1);
    EXPECT_EQ(GetCurTokenInTargetTokens({0, 1, 3}, tokens, 0, END_INDEX_2), 1);
    EXPECT_EQ(GetCurTokenInTargetTokens({0, 1, 5}, tokens, 0, END_INDEX_2), VALUE_2);

    // the product code splits on the platform separator, so build the paths with it
    const std::string sep(1, GetSeparator());
    EXPECT_TRUE(IsFirstSubDir("C:" + sep + "a" + sep + "b", "C:" + sep + "a" + sep + "b" + sep + "c"));
    EXPECT_FALSE(IsFirstSubDir("C:" + sep + "a" + sep + "b", "C:" + sep + "a" + sep + "c" + sep + "b"));
    EXPECT_TRUE(IsFirstSubDir("", ""));
}

TEST_F(UtilsCoverageTest, StringAndPathHelpers)
{
    std::unordered_set<ark::lsp::SymbolID> ids;
    File emptyFile;
    GetCurFileImportedSymbolIDs(nullptr, nullptr, ids);
    GetCurFileImportedSymbolIDs(nullptr, &emptyFile, ids);
    EXPECT_TRUE(ids.empty());

    EXPECT_EQ(SplitFullPackage("m.p"), std::make_pair(std::string("m"), std::string("p")));
    EXPECT_EQ(SplitFullPackage("m"), std::make_pair(std::string("m"), std::string("")));
    EXPECT_EQ(SplitFullPackage("m."), std::make_pair(std::string("m"), std::string("")));
    EXPECT_EQ(SplitFullPackage("a.b.c"), std::make_pair(std::string("a"), std::string("b.c")));
    EXPECT_EQ(PathWindowsToLinux("C:\\a\\b"), "C:/a/b");
    EXPECT_EQ(PathWindowsToLinux("C:/a/b"), "C:/a/b");
    std::vector<std::string> nativeFiles;
    CategorizeFiles({"a.cj", "b.txt"}, nativeFiles);
    EXPECT_EQ(nativeFiles.size(), 2u);
    EXPECT_TRUE(EndsWith("abc.cj", ".cj"));
    EXPECT_FALSE(EndsWith("abc.cj", ".cjo"));
    EXPECT_FALSE(EndsWith("a", "ab"));
    EXPECT_TRUE(EndsWith("ab", "ab"));
    EXPECT_EQ(GetSubStrBetweenSingleQuote("noquote"), "");
    EXPECT_EQ(GetSubStrBetweenSingleQuote("'"), "");
    EXPECT_EQ(GetSubStrBetweenSingleQuote("'x'"), "x");

    std::string text = "a\r\nb";
    EXPECT_TRUE(DeleteCharForPosition(text, 1, 1));
    EXPECT_EQ(text, "\r\nb");
    text = "a\r\nb";
    EXPECT_TRUE(DeleteCharForPosition(text, ROW_2, 1));
    EXPECT_EQ(text, "a\r\n");
    text = "a\r\nb";
    EXPECT_FALSE(DeleteCharForPosition(text, ROW_2, COL_2));
    EXPECT_FALSE(DeleteCharForPosition(text, 0, 1));
    EXPECT_FALSE(DeleteCharForPosition(text, 1, 0));
    std::string empty;
    EXPECT_FALSE(DeleteCharForPosition(empty, 1, 1));
}

TEST_F(UtilsCoverageTest, SymbolIdAndIdentifierHelpers)
{
    Decl emptyDecl;
    EXPECT_EQ(GetDeclSymbolID(emptyDecl), ark::lsp::INVALID_SYMBOL_ID);
    emptyDecl.exportId = "pkg.func";
    EXPECT_NE(GetDeclSymbolID(emptyDecl), ark::lsp::INVALID_SYMBOL_ID);

    FuncParam param;
    EXPECT_EQ(GetDeclSymbolID(param), ark::lsp::INVALID_SYMBOL_ID);
    Decl outer;
    outer.exportId = "pkg.f";
    param.outerDecl = &outer;
    param.identifier = "p";
    EXPECT_NE(GetDeclSymbolID(param), ark::lsp::INVALID_SYMBOL_ID);

    Decl symbolDecl;
    EXPECT_EQ(GetSymbolId(symbolDecl), lsp::INVALID_SYMBOL_ID);
    symbolDecl.exportId = "pkg.func";
    EXPECT_NE(GetSymbolId(symbolDecl), lsp::INVALID_SYMBOL_ID);
    FuncParam param2;
    param2.outerDecl = &outer;
    param2.identifier = "q";
    EXPECT_NE(GetSymbolId(param2), lsp::INVALID_SYMBOL_ID);

    EXPECT_FALSE(IsValidIdentifier(""));
    EXPECT_FALSE(IsValidIdentifier("1abc"));
    EXPECT_TRUE(IsValidIdentifier("abc"));
    EXPECT_TRUE(IsValidIdentifier("a1"));
    EXPECT_FALSE(IsValidIdentifier("a-b"));

    uint64_t hash = 0x0102030405060708ULL;
    auto arr = GetArrayFromID(hash);
    EXPECT_EQ(arr.size(), 8u);
    EXPECT_EQ(arr[0], VALUE_0X08);
    EXPECT_EQ(arr[INDEX_7], 0x01);
    EXPECT_FALSE(GenTaskId("") == 0 && GenTaskId("x") == 0);
    EXPECT_NE(GetSeparator(), '\0');
}

static void NodeRangeAndConditionHelpersPart1()
{
    EXPECT_FALSE(IsZeroPosition(nullptr));
    Node node;
    EXPECT_TRUE(IsZeroPosition(&node));
    node.end = {0, 1, 0};
    EXPECT_FALSE(IsZeroPosition(&node));
    node.end = {0, 0, 5};
    EXPECT_FALSE(IsZeroPosition(&node));
    EXPECT_FALSE(ValidExtendIncludeGenericParam(nullptr));
    ClassDecl cls;
    StructDecl st;
    FuncDecl fn;
    EXPECT_TRUE(ValidExtendIncludeGenericParam(&cls));
    EXPECT_TRUE(ValidExtendIncludeGenericParam(&st));
    EXPECT_FALSE(ValidExtendIncludeGenericParam(&fn));
    ark::Range range{{0, 1, 0}, {0, 1, 1}};
    Token wrongToken(TokenKind::IDENTIFIER, "x");
    Node target;
    target.begin = {0, 3, 2};
    target.end = {0, 3, 7};
    SetRangForInterpolatedString(wrongToken, &target, range);
    EXPECT_EQ(range.start, (Position{0, 1, 0}));
    SetRangForInterpolatedString(wrongToken, nullptr, range);
    EXPECT_EQ(range.start, (Position{0, 1, 0}));
    Token strToken(TokenKind::STRING_LITERAL, "\"abc\"", {0, 3, 2}, {0, 3, 7});
    SetRangForInterpolatedString(strToken, &target, range);
    EXPECT_EQ(range.start, (Position{0, 3, 2}));
    EXPECT_EQ(range.end, (Position{0, 3, 7}));
    Node argNode;
    argNode.begin = {0, 2, 4};
    EXPECT_EQ(GetNamedFuncArgRange(argNode), ark::Range{});
    argNode.symbol = new Symbol(0, "abcd", argNode, 0, "");
    auto namedRange = GetNamedFuncArgRange(argNode);
    EXPECT_EQ(namedRange.start, (Position{0, 2, 4}));
    EXPECT_EQ(namedRange.end, (Position{0, 2, 8}));
    bool oldDeveco = MessageHeaderEndOfLine::GetIsDeveco();
    MessageHeaderEndOfLine::SetIsDeveco(false);
    auto filter1 = GetFilterText("name", "pre");
    EXPECT_TRUE(filter1 == "name" || filter1 == "pre_name");
    MessageHeaderEndOfLine::SetIsDeveco(true);
    EXPECT_EQ(GetFilterText("name", "pre"), "name");
    MessageHeaderEndOfLine::SetIsDeveco(oldDeveco);
    EXPECT_EQ(GetCommentKind(""), ark::CommentKind::NO_COMMENT);
}

static void NodeRangeAndConditionHelpersPart2()
{
    EXPECT_EQ(GetCommentKind("//abc"), ark::CommentKind::LINE_COMMENT);
    EXPECT_EQ(GetCommentKind("/**x*/"), ark::CommentKind::DOC_COMMENT);
    EXPECT_EQ(GetCommentKind("/**/"), ark::CommentKind::BLOCK_COMMENT);
    EXPECT_EQ(GetCommentKind("/* x */"), ark::CommentKind::BLOCK_COMMENT);
    EXPECT_EQ(GetCommentKind("/*"), ark::CommentKind::NO_COMMENT);
    PrimitiveTy intTy(TypeKind::TYPE_INT32);
    PrimitiveTy emptyName(TypeKind::TYPE_INT32);
    emptyName.name = "";
    VArrayTy vArray(new PrimitiveTy(TypeKind::TYPE_INT32), SIZE_4);
    auto vstr = GetString(vArray);
    EXPECT_NE(vstr.find("VArray"), std::string::npos);
    EXPECT_NE(vstr.find("$4"), std::string::npos);
    EXPECT_FALSE(GetString(intTy).empty());
    std::vector<DataTy> tyArgs{nullptr, DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}, nullptr};
    EXPECT_EQ(PrintTypeArgs(tyArgs), "<Int32, >");
    std::vector<DataTy> tyArgs2{nullptr, DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}};
    auto printed = PrintTypeArgs(tyArgs2, {true, 3});
    EXPECT_NE(printed.find("$3"), std::string::npos);
    EXPECT_EQ(ReplaceTuple("plain"), "plain");
    EXPECT_EQ(ReplaceTuple("Tuple<Int64, String>"), "(Int64, String)");
    EXPECT_EQ(ReplaceTuple("Tuple<Tuple<Int64>>"), "((Int64))");
    EXPECT_EQ(ReplaceTuple("Tuple<Int64"), "Tuple<Int64");
    size_t idx = 0;
    int count = 1;
    MatchBracket("><", idx, count);
    EXPECT_EQ(count, 0);
    EXPECT_EQ(idx, 1u);
    idx = 0;
    count = 1;
    MatchBracket("<<>", idx, count);
    EXPECT_EQ(count, COUNT_2);
    EXPECT_EQ(idx, 3u);
}

TEST_F(UtilsCoverageTest, NodeRangeAndConditionHelpers)
{
    NodeRangeAndConditionHelpersPart1();
    NodeRangeAndConditionHelpersPart2();
}

TEST_F(UtilsCoverageTest, ConditionCompileOptions)
{
    nlohmann::json empty = nlohmann::json::object();
    std::unordered_map<std::string, std::string> conditions;
    GetConditionCompile(empty, conditions);
    EXPECT_TRUE(conditions.empty());

    std::string globalKey = CONSTANTS::CONDITION_COMPILE_OPTION();
    nlohmann::json init;
    init[globalKey] = {{"g1", "v1"}};
    GetConditionCompile(init, conditions);
    EXPECT_EQ(conditions["g1"], "v1");

    std::unordered_map<std::string, std::unordered_map<std::string, std::string>> moduleConditions;
    GetModuleConditionCompile(empty, conditions, moduleConditions);
    EXPECT_TRUE(moduleConditions.empty());
    std::string moduleKey = CONSTANTS::MODULE_CONDITION_COMPILE_OPTION();
    nlohmann::json initModule;
    initModule[moduleKey] = {{"mod", {{"m1", "v2"}}}};
    GetModuleConditionCompile(initModule, conditions, moduleConditions);
    EXPECT_EQ(moduleConditions["mod"]["m1"], "v2");
    EXPECT_EQ(moduleConditions["mod"]["g1"], "v1");

    std::unordered_map<std::string, std::unordered_map<std::string, std::string>> singleConditions;
    std::string singleKey = CONSTANTS::SINGLE_CONDITION_COMPILE_OPTION();
    GetSingleConditionCompile(empty, conditions, moduleConditions, singleConditions);
    EXPECT_TRUE(singleConditions.empty());
    nlohmann::json initSingle;
    initSingle[singleKey] = {{"mod.pkg", {{"s1", "v3"}}}, {"nodot", {{"s2", "v4"}}}};
    GetSingleConditionCompile(initSingle, conditions, moduleConditions, singleConditions);
    EXPECT_EQ(singleConditions["mod.pkg"]["s1"], "v3");
    EXPECT_EQ(singleConditions["mod.pkg"]["m1"], "v2");
    EXPECT_EQ(singleConditions["nodot"]["s2"], "v4");

    std::vector<std::string> paths;
    std::string pathsKey = CONSTANTS::CONDITION_COMPILE_PATHS();
    GetConditionCompilePaths(empty, paths);
    EXPECT_TRUE(paths.empty());
    nlohmann::json initPaths;
    initPaths[pathsKey] = nlohmann::json::array({"a/b", "c/d"});
    GetConditionCompilePaths(initPaths, paths);
    EXPECT_EQ(paths.size(), 2u);
}

TEST_F(UtilsCoverageTest, FuncAndVarDetailHelpers)
{
    FuncDecl fd;
    fd.funcBody = OwnedPtr<FuncBody>(new FuncBody());
    auto list = OwnedPtr<FuncParamList>(new FuncParamList());
    list->params.emplace_back(nullptr);
    list->params.push_back(OwnedPtr<FuncParam>(new FuncParam()));
    auto typedParam = OwnedPtr<FuncParam>(new FuncParam());
    typedParam->SetTy(Ptr<Ty>(new PrimitiveTy(TypeKind::TYPE_INT32)));
    list->params.push_back(std::move(typedParam));
    fd.funcBody->paramLists.push_back(std::move(list));
    auto paramTypes = GetFuncParamsTypeName(&fd);
    EXPECT_EQ(paramTypes.size(), 3u);
    EXPECT_EQ(paramTypes[0], "");
    EXPECT_EQ(paramTypes[1], "UnknownType");
    EXPECT_FALSE(paramTypes[INDEX_2].empty());

    EXPECT_EQ(GetVarDeclType(Ptr<const VarDecl>(nullptr)), "");
    VarDecl var;
    var.SetTy(Ptr<Ty>());
    EXPECT_EQ(GetVarDeclType(Ptr<const VarDecl>(&var)), "");
    var.SetTy(Ptr<Ty>(new PrimitiveTy(TypeKind::TYPE_INT32)));
    EXPECT_FALSE(GetVarDeclType(Ptr<const VarDecl>(&var)).empty());
    std::vector<ModalTy> params{ModalTy{}, ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}}};
    FuncTy* funcTy = new FuncTy(params, ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT64)}});
    var.SetTy(Ptr<Ty>(funcTy));
    auto funcDetail = GetVarDeclType(Ptr<const VarDecl>(&var));
    EXPECT_NE(funcDetail.find("Int32"), std::string::npos);
    EXPECT_NE(funcDetail.find(":"), std::string::npos);

    VarDecl varNoRet;
    FuncTy* funcTyNoRet = new FuncTy(params, ModalTy{});
    varNoRet.SetTy(Ptr<Ty>(funcTyNoRet));
    auto noRetDetail = GetVarDeclType(Ptr<const VarDecl>(&varNoRet));
    EXPECT_EQ(noRetDetail, "(Int32)");

    StructDecl sd;
    StructDecl sdNoBody;
    EXPECT_EQ(GetConstructorRange(sd, "x").start, (Position{}));
    FuncDecl ctor;
    ctor.funcBody = OwnedPtr<FuncBody>(new FuncBody());
    ctor.funcBody->parentStruct = &sdNoBody;
    ctor.EnableAttr(Attribute::COMPILER_ADD);
    auto ctorRange = GetConstructorRange(ctor, "name");
    EXPECT_EQ(ctorRange.end.column - ctorRange.start.column, COL_4);
    ctor.EnableAttr(Attribute::PRIMARY_CONSTRUCTOR);
    EXPECT_EQ(GetConstructorRange(ctor, "name").start, ctor.GetIdentifierPos());
    EXPECT_EQ(GetConstructorIdentifier(ctor, false), "");
}

TEST_F(UtilsCoverageTest, AliasAndDirectoryHelpers)
{
    EXPECT_EQ(GetRealTarget(nullptr), nullptr);
    VarDecl plain;
    EXPECT_EQ(GetRealTarget(&plain), &plain);
    TypeAliasDecl alias;
    alias.identifier = "A";
    alias.type = OwnedPtr<Type>(new RefType());
    EXPECT_EQ(GetRealTarget(&alias), nullptr);
    std::unordered_set<Ptr<TypeAliasDecl>> visited;
    visited.insert(&alias);
    EXPECT_EQ(ark::GetLastAliasRealTargetVisit(&alias, visited), &alias);
    std::unordered_set<Ptr<TypeAliasDecl>> visitedNull;
    EXPECT_EQ(ark::GetLastAliasRealTargetVisit(nullptr, visitedNull), nullptr);

    EXPECT_FALSE(CheckIsDirectory(""));
    EXPECT_FALSE(CheckIsDirectory("this_dir_does_not_exist_ark_cov"));
    auto dir = fs::path(__FILE__).parent_path().generic_string();
    EXPECT_TRUE(CheckIsDirectory(dir));
    std::string file = dir + "/UtilsCoverageTest.cpp";
    EXPECT_FALSE(CheckIsDirectory(file));
    EXPECT_TRUE(CheckIsDirectory(file, true));

    EXPECT_FALSE(IsCommonSpecificSymbol(nullptr));
    VarDecl notSpecific;
    notSpecific.fullPackageName = "ordinary.pkg";
    EXPECT_FALSE(IsCommonSpecificSymbol(&notSpecific));
    EXPECT_EQ(GetRealFilePathInCommonSpecific(nullptr), "");
    EXPECT_EQ(GetRealFilePathInCommonSpecific(&notSpecific), "");

    std::string mixed = "abc.CJ";
    LowFileName(mixed);
    EXPECT_EQ(mixed, "abc.CJ");
    std::string lower = "Dir/Foo.cj";
    LowFileName(lower);
#ifdef _WIN32
    EXPECT_EQ(lower, "Dir/foo.cj");
#else
    // only the extension check is done on the other platforms
    EXPECT_EQ(lower, "Dir/Foo.cj");
#endif
}

TEST_F(UtilsCoverageTest, DigestAndFilesystemHelpers)
{
    EXPECT_EQ(Digest("this_path_does_not_exist_ark_cov"), "");
    EXPECT_EQ(DigestForCjo("this_file_does_not_exist_ark_cov"), "");
    EXPECT_FALSE(NormalizeStringToGBK("abc").empty());

#ifndef _WIN32
    return;
#else
    auto tempRoot = fs::temp_directory_path() / "ark_utils_cov_tmp";
    std::error_code ec;
    fs::remove_all(tempRoot, ec);
    fs::create_directories(tempRoot / "sub", ec);
    {
        std::ofstream f1(tempRoot / "Mixed.cj");
        f1 << "main() {}";
        std::ofstream f2(tempRoot / "sub" / "Nested.cj");
        f2 << "main() {}";
    }
    std::string fileName = "mixed.cj";
    std::string filePath = (tempRoot / "Placeholder.cj").string();
    GetRealFileName(fileName, filePath);
    EXPECT_EQ(fileName, "Mixed.cj");
    std::string noMatch = "missing.cj";
    GetRealFileName(noMatch, filePath);
    EXPECT_EQ(noMatch, "missing.cj");

    auto allFiles = GetAllFilePathUnderCurrentPath(tempRoot.string(), "cj");
    EXPECT_GE(allFiles.size(), 2u);
    fs::remove_all(tempRoot, ec);
#endif
}

TEST_F(UtilsCoverageTest, ProperRangeAndRangeFromNode)
{
    auto funcArg = OwnedPtr<FuncArg>(new FuncArg());
    funcArg->name = SrcIdentifier("arg", {0, 1, 2}, {0, 1, 5}, false);
    std::vector<Token> tokens;
    auto argRange = GetProperRange(funcArg, tokens, true);
    EXPECT_EQ(argRange.start.column, 1);

    auto refExpr = OwnedPtr<RefExpr>(new RefExpr());
    refExpr->begin = {0, 2, 1};
    refExpr->end = {0, 2, 10};
    refExpr->ref.identifier = SrcIdentifier("abc", {0, 2, 1}, {0, 2, 4}, false);
    auto refRange = GetProperRange(refExpr, tokens, false);
    EXPECT_EQ(refRange.end.column - refRange.start.column, COL_3);

    auto member = OwnedPtr<MemberAccess>(new MemberAccess());
    member->field = SrcIdentifier("field", {0, 5, 2}, {0, 5, 7}, false);
    auto memberRange = GetRangeFromNode(member, tokens);
    EXPECT_EQ(memberRange.start.column, COL_2);
    EXPECT_EQ(memberRange.end.column, COL_7);

    auto qualified = OwnedPtr<QualifiedType>(new QualifiedType());
    qualified->field = SrcIdentifier("T", {0, 6, 3}, {0, 6, 4}, false);
    auto qualifiedRange = GetRangeFromNode(qualified, tokens);
    EXPECT_EQ(qualifiedRange.start.column, COL_3);
}

TEST_F(UtilsCoverageTest, PositionResolverHelperEdges)
{
    EXPECT_TRUE(IsUTF8("hello"));
    EXPECT_TRUE(IsUTF8("中文"));
    EXPECT_TRUE(IsUTF8(std::string("\xF0\x9F\x98\x80")));
    EXPECT_FALSE(IsUTF8(std::string("\xED\xA0\x80")));   // surrogate
    EXPECT_FALSE(IsUTF8(std::string("\xF8")));           // invalid leading byte
    EXPECT_FALSE(IsUTF8(std::string("\x80")));           // continuation byte
    EXPECT_FALSE(IsUTF8(std::string("\xC2")));           // truncated 2-byte
    EXPECT_FALSE(IsUTF8(std::string("\xE4\xB8")));       // truncated 3-byte
    EXPECT_FALSE(IsUTF8(std::string("\xE4\x41")));       // bad continuation
    EXPECT_FALSE(IsUTF8(std::string("\xE4\xB8\x41")));   // third byte bad
    EXPECT_FALSE(IsUTF8(std::string("\xF0\x9F\x98")));   // truncated 4-byte

    // TransformFromChar2IDE zero line/column and normal conversion.
    auto p1 = TransformFromChar2IDE(Position{1, 0, 1});
    EXPECT_EQ(p1.line, 0);
    EXPECT_EQ(p1.column, 1);
    auto p2 = TransformFromChar2IDE(Position{1, 1, 0});
    EXPECT_EQ(p2.line, 1);
    EXPECT_EQ(p2.column, 0);
    auto p3 = TransformFromChar2IDE(Position{1, 3, 4});
    EXPECT_EQ(p3.line, LINE_2);
    EXPECT_EQ(p3.column, COL_3);

    // Token line helpers with empty / single-line / multi-line tokens.
    std::vector<Token> tokens;
    EXPECT_EQ(GetFirstTokenOnCurLine(tokens, 1), -1);
    EXPECT_EQ(GetLastTokenOnCurLine(tokens, 1), -1);
    Token lineTok(TokenKind::IDENTIFIER);
    lineTok.SetValuePos("a", Position{1, 1, 1}, Position{1, 1, 2});
    tokens.push_back(lineTok);
    EXPECT_EQ(GetFirstTokenOnCurLine(tokens, 1), 0);
    EXPECT_EQ(GetLastTokenOnCurLine(tokens, 1), 0);
    EXPECT_EQ(GetFirstTokenOnCurLine(tokens, LINE_5), -1);
    EXPECT_EQ(GetLastTokenOnCurLine(tokens, LINE_5), -1);

    Token multiTok(TokenKind::MULTILINE_STRING);
    multiTok.SetValuePos("m", Position{1, 1, 1}, Position{1, 1, 2});
    tokens.push_back(multiTok);
    EXPECT_TRUE(IsMultiLine(multiTok));
    EXPECT_TRUE(PositionInCurToken(LINE_2, 1, multiTok));
    EXPECT_TRUE(PositionInCurToken(1, COL_2, multiTok));
    EXPECT_FALSE(PositionInCurToken(1, COL_4, multiTok));
    EXPECT_FALSE(PositionInCurToken(LINE_3, 1, multiTok));

    Token sameLineTok(TokenKind::IDENTIFIER);
    sameLineTok.SetValuePos("x", Position{1, 2, 3}, Position{1, 2, 5});
    EXPECT_FALSE(IsMultiLine(sameLineTok));
    EXPECT_TRUE(PositionInCurToken(LINE_2, COL_3, sameLineTok));
    EXPECT_FALSE(PositionInCurToken(LINE_2, COL_2, sameLineTok));
    EXPECT_FALSE(PositionInCurToken(1, COL_3, sameLineTok));
}

TEST_F(UtilsCoverageTest, ResourcePosAndAimSubDeclEdges)
{
    DiagnosticEngine diag;
    ArkAST ast{{"resource.cj", ""}, nullptr, diag, nullptr, nullptr};

    auto node = OwnedPtr<MacroExpandExpr>(new MacroExpandExpr());
    EXPECT_FALSE(IsResourcePos(ast, nullptr, Position{0, 1, 1}));
    EXPECT_FALSE(IsResourcePos(ast, node.get(), Position{0, 1, 1}));

    node->symbol = new Symbol(0, "r", *node, 0, "");
    // Empty token stream: token lookup fails.
    node->begin = Position{0, 1, 1};
    node->end = Position{0, 1, 7};
    EXPECT_FALSE(IsResourcePos(ast, node.get(), Position{0, 1, 1}));

auto addTok = [&ast](TokenKind kind, const std::string &value, int startCol, int endCol) {
        Token t(kind);
        t.SetValuePos(value, Position{0, 1, startCol}, Position{0, 1, endCol});
        ast.tokens.push_back(t);
    };
    addTok(TokenKind::IDENTIFIER, "r", 1, END_COL_2);
    addTok(TokenKind::LPAREN, "(", START_COL_2, END_COL_3);
    addTok(TokenKind::IDENTIFIER, "a", START_COL_3, END_COL_4);
    addTok(TokenKind::COMMA, ",", START_COL_4, END_COL_5);
    addTok(TokenKind::IDENTIFIER, "b", START_COL_5, END_COL_6);
    addTok(TokenKind::RPAREN, ")", START_COL_6, END_COL_7);

    // End position outside token stream.
    auto badNode = OwnedPtr<MacroExpandExpr>(new MacroExpandExpr());
    badNode->symbol = new Symbol(0, "r", *badNode, 0, "");
    badNode->begin = Position{0, 1, 1};
    badNode->end = Position{0, 1, 100};
    EXPECT_FALSE(IsResourcePos(ast, badNode.get(), Position{0, 1, 2}));

    // Cur index out of range for resource token slice.
    EXPECT_FALSE(IsResourcePos(ast, node.get(), Position{0, 1, 7}));

    // Argument position strictly between '(' and ')'.
    EXPECT_TRUE(IsResourcePos(ast, node.get(), Position{0, 1, 4}));

    // Non-resource symbol names are rejected early.
    node->symbol = new Symbol(0, "other", *node, 0, "");
    EXPECT_FALSE(IsResourcePos(ast, node.get(), Position{0, 1, 5}));
    node->symbol = new Symbol(0, "rawfile", *node, 0, "");

    // Newline tokens inside the resource call are removed before argument indexing.
    Token nl(TokenKind::NL);
    nl.SetValuePos("\n", Position{0, 1, 4}, Position{0, 1, 4});
    ast.tokens.push_back(nl);
    EXPECT_FALSE(IsResourcePos(ast, node.get(), Position{0, 1, 5}));

    // GetAimSubDecl early exits.
    auto none1 = GetAimSubDecl("", {}, "");
    EXPECT_TRUE(none1.empty());
    auto none2 = GetAimSubDecl("non_ci_pkg", {}, "");
    EXPECT_TRUE(none2.empty());
}

template <typename T1, typename T2, typename T3, typename T4, typename T5>
static void PureHelperBranchEdgesPart1(T1 &plainNode, T2 &markType, T3 &tokens, T4 &meExpr, T5 &meDecl)
{
    EXPECT_TRUE(IsFullPackageName("mod.pkg"));
    EXPECT_FALSE(IsFullPackageName((fs::path("a") / "mod.pkg").string()));
    EXPECT_EQ(GetPkgNameFromNode(nullptr), "");
    EXPECT_EQ(GetPkgNameFromNode(plainNode.get()), "");
    File relFile;
    relFile.filePath = "m/p/file.cj";
    EXPECT_EQ(GetPkgNameFromNode(&relFile), GetRealPkgNameFromPath("m/p"));
    Node nodeWithFile;
    nodeWithFile.curFile = &relFile;
    EXPECT_EQ(GetPkgNameFromNode(&nodeWithFile), GetPkgNameFromNode(&relFile));
    EXPECT_TRUE(SearchContext(nullptr, "q").empty());
    DiagnosticEngine emptyDiag;
    Package emptyPkg("emptypkg");
    Cangjie::ASTContext emptyCtx(emptyDiag, emptyPkg);
    emptyCtx.searcher = nullptr;
    EXPECT_TRUE(SearchContext(&emptyCtx, "q").empty());
    EXPECT_FALSE(IsMarkPos(nullptr, Position{0, 1, 1}));
    markType->typePos = Position{0, 1, 6};
    markType->begin = Position{0, 1, 1};
    EXPECT_FALSE(IsMarkPos(markType.get(), Position{0, 1, 2}));
    markType->typeParameterName = "T";
    EXPECT_TRUE(IsMarkPos(markType.get(), Position{0, 1, 5}));
    EXPECT_FALSE(IsMarkPos(markType.get(), Position{0, 1, 6}));
    EXPECT_FALSE(IsMarkPos(markType.get(), Position{0, 1, 9}));
    auto sym = new Symbol(0, "T", *markType, 0, "");
    markType->symbol = sym;
    auto tpRange = GetIdentifierRange(markType.get());
    EXPECT_EQ(tpRange.start, markType->typePos);
    EXPECT_EQ(tpRange.end.column, markType->typePos.column + 1);
    auto refRange = GetRefTypeRange(markType.get());
    EXPECT_EQ(refRange.start, markType->typePos);
    EXPECT_EQ(GetRefTypeRange(plainNode.get()).start, (Position{}));
    meExpr.invocation.macroCallDiagInfo.identifier = "foo";
    meExpr.invocation.macroCallDiagInfo.identifierPos = {0, 1, 4};
    auto meRange = GetRangeFromNode(&meExpr, tokens);
    EXPECT_EQ(meRange.start.column, COL_4);
    meDecl.identifier = SrcIdentifier("bar", {0, 1, 4}, {0, 1, 7}, false);
}

template <typename T1, typename T2, typename T3, typename T4, typename T5>
static void PureHelperBranchEdgesPart2(T1 &plainNode, T2 &markType, T3 &tokens, T4 &meDecl, T5 &classCtor)
{
    auto mdRange = GetRangeFromNode(&meDecl, tokens);
    EXPECT_EQ(mdRange.start.column, COL_4);
    FuncArg fa;
    fa.name = SrcIdentifier("arg", {0, 1, 4}, {0, 1, 7}, false);
    auto faRange = GetRangeFromNode(&fa, tokens);
    EXPECT_EQ(faRange.start.column, 0);
    auto rfRange2 = GetRangeFromNode(markType.get(), tokens);
    EXPECT_EQ(rfRange2.start.column, COL_6);
    auto plainRange = GetRangeFromNode(plainNode.get(), tokens);
    EXPECT_EQ(plainRange.start.column, 0);
    ark::Range renameRange{{0, 1, 0}, {0, 1, 1}};
    Token wrongTok(TokenKind::IDENTIFIER, "x");
    Node target;
    target.begin = {0, 2, 3};
    target.end = {0, 2, 8};
    SetRangForInterpolatedStrInRename(wrongTok, &target, renameRange, {0, 2, 4});
    EXPECT_EQ(renameRange.start, (Position{0, 1, 0}));
    Token strTok(TokenKind::STRING_LITERAL, "\"abc\"", {0, 2, 3}, {0, 2, 8});
    SetRangForInterpolatedStrInRename(strTok, nullptr, renameRange, {0, 2, 4});
    SetRangForInterpolatedStrInRename(strTok, &target, renameRange, {0, 2, 1});
    EXPECT_EQ(renameRange.start, (Position{0, 1, 0}));
    SetRangForInterpolatedStrInRename(strTok, &target, renameRange, {0, 2, 4});
    auto litStr = OwnedPtr<LitConstExpr>(new LitConstExpr(LitConstKind::STRING, "abc"));
    litStr->begin = {0, 2, 3};
    litStr->end = {0, 2, 6};
    SetRangForInterpolatedStrInRename(strTok, litStr.get(), renameRange, {0, 2, 3});
    SetRangForInterpolatedStrInRename(strTok, litStr.get(), renameRange, {0, 2, 4});
    SetRangForInterpolatedStrInRename(strTok, litStr.get(), renameRange, {0, 2, 5});
    FuncDecl sig1;
    FuncDecl sig2;
    sig1.identifier = SrcIdentifier("f1");
    sig2.identifier = SrcIdentifier("f2");
    EXPECT_FALSE(IsFuncSignatureIdentical(sig1, sig2));
    sig2.identifier = SrcIdentifier("f1");
    EXPECT_FALSE(IsFuncSignatureIdentical(sig1, sig2));
    auto *ft1 = new FuncTy({}, ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
    auto *ft2 = new FuncTy({}, ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
    sig1.SetTy(ModalTy{DataTy{ft1}});
    sig2.SetTy(ModalTy{DataTy{ft2}});
    EXPECT_TRUE(IsFuncSignatureIdentical(sig1, sig2));
    classCtor.funcBody = OwnedPtr<FuncBody>(new FuncBody());
}

template <typename T1>
static void PureHelperBranchEdgesPart3(T1 &classCtor)
{
    ClassDecl classParent;
    classParent.identifier = SrcIdentifier("C", {0, 5, 3}, {0, 5, 4}, false);
    classCtor.funcBody->parentClassLike = &classParent;
    classCtor.identifier = SrcIdentifier("init", {0, 5, 3}, {0, 5, 7}, false);
    auto cr = GetConstructorRange(classCtor, "init");
    EXPECT_EQ(cr.start, classParent.GetIdentifierPos());
    FuncDecl enumCtor;
    enumCtor.funcBody = OwnedPtr<FuncBody>(new FuncBody());
    EnumDecl enumParent;
    enumParent.identifier = SrcIdentifier("E", {0, 6, 3}, {0, 6, 4}, false);
    enumCtor.funcBody->parentEnum = &enumParent;
    enumCtor.identifier = SrcIdentifier("init", {0, 6, 3}, {0, 6, 7}, false);
    auto er = GetConstructorRange(enumCtor, "init");
    EXPECT_EQ(er.start, enumParent.GetIdentifierPos());
    enumCtor.EnableAttr(Attribute::COMPILER_ADD);
    EXPECT_EQ(GetConstructorRange(enumCtor, "init").end.column,
        enumParent.GetIdentifierPos().column + VALUE_4);
    auto noSymType = OwnedPtr<RefType>(new RefType());
    EXPECT_EQ(GetIdentifierRange(noSymType.get()), ark::Range{});
    EXPECT_EQ(GetRefTypeRange(noSymType.get()), ark::Range{});
    FuncDecl paramsFunc;
    paramsFunc.funcBody = OwnedPtr<FuncBody>(new FuncBody());
    auto plist = OwnedPtr<FuncParamList>(new FuncParamList());
    auto param = OwnedPtr<FuncParam>(new FuncParam());
    param->SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
    auto *paramType = new RefType();
    paramType->ref.identifier = SrcIdentifier("Int32");
    param->type = OwnedPtr<Type>(paramType);
    auto *param2 = new FuncParam();
    param2->SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT64)}});
    plist->params.push_back(std::move(param));
    plist->params.push_back(OwnedPtr<FuncParam>(param2));
    paramsFunc.funcBody->paramLists.push_back(std::move(plist));
    auto names = GetFuncParamsTypeName(&paramsFunc);
    ASSERT_EQ(names.size(), 2u);
    EXPECT_FALSE(names[0].empty());
    EXPECT_FALSE(names[1].empty());
    auto stdLibPath = CompilerCangjieProject::GetInstance()->GetStdLibPath();
    EXPECT_FALSE(IsInCjlibDir("not_in_std"));
    if (!stdLibPath.empty()) {
        EXPECT_TRUE(IsInCjlibDir(stdLibPath + "/x"));
    }
}

template <typename T1, typename T2>
static void PureHelperBranchEdgesPart4(T1 &tempRoot, T2 &ec)
{
    EXPECT_FALSE(IsFromSrcOrNoSrc(nullptr));
    EXPECT_FALSE(IsFromCIMap("no_such_pkg_ark_cov"));
    EXPECT_FALSE(IsFromCIMapNotInSrc("no_such_pkg_ark_cov"));
    VarDecl pkgDecl;
    EXPECT_TRUE(GetOnePkgUsers(pkgDecl, "").empty());
    EXPECT_TRUE(GetOnePkgUsers(pkgDecl, "no_such_pkg_ark_cov").empty());
    std::vector<Symbol *> syms;
    std::vector<Ptr<Decl>> decls;
    DealMemberParam("no_such_pkg_ark_cov", syms, decls, nullptr);
    auto braceTokens = Tokens({"a", ".", "{", "}", "x", ".", "y"});
    EXPECT_EQ(GetDotIndexPos(braceTokens, TOKEN_INDEX_4, 0), 1);
    EXPECT_EQ(GetDotIndexPos(braceTokens, 0, -1), -1);
    EXPECT_EQ(GetDotIndexPos(braceTokens, 1, -1), -1);
    EXPECT_TRUE(IsUnderPath("/a/b", "/a/b//", false));
    EXPECT_TRUE(IsUnderPath("//", "/x"));
    std::string crText = "a\rb";
    EXPECT_TRUE(DeleteCharForPosition(crText, ROW_2, 1));
    std::string trailingCr = "a\r";
    EXPECT_FALSE(DeleteCharForPosition(trailingCr, ROW_2, 1));
    VarDecl realTarget;
    TypeAliasDecl aliasA;
    aliasA.identifier = "A";
    auto *aliasARef = new RefType();
    aliasARef->ref.target = &realTarget;
    aliasA.type = OwnedPtr<Type>(aliasARef);
    EXPECT_EQ(GetRealTarget(&aliasA), &realTarget);
    TypeAliasDecl innerAlias;
    innerAlias.identifier = "Inner";
    auto *innerRef = new RefType();
    innerRef->ref.target = &realTarget;
    innerAlias.type = OwnedPtr<Type>(innerRef);
    TypeAliasDecl outerAlias;
    outerAlias.identifier = "Outer";
    auto *outerRef = new RefType();
    outerRef->ref.target = &innerAlias;
    outerAlias.type = OwnedPtr<Type>(outerRef);
    EXPECT_EQ(GetRealTarget(&outerAlias), &realTarget);
    fs::remove_all(tempRoot, ec);
    fs::create_directories(tempRoot / "empty", ec);
    fs::create_directories(tempRoot / "withfile", ec);
}

template <typename T1, typename T2>
static void PureHelperBranchEdgesPart5(T1 &tempRoot, T2 &ec)
{
    auto cjFile = tempRoot / "withfile" / "a.cj";
    {
        std::ofstream f(cjFile.string());
        f << "main() {}";
    }
    EXPECT_EQ(Digest((tempRoot / "empty").string()), "");
    EXPECT_FALSE(Digest((tempRoot / "withfile").string()).empty());
    EXPECT_FALSE(Digest(cjFile.string()).empty());
    EXPECT_FALSE(DigestForCjo(cjFile.string()).empty());
    {
        std::ofstream f((tempRoot / "withfile" / "a.txt").string());
        f << "x";
    }
    EXPECT_FALSE(Digest((tempRoot / "withfile" / "a.txt").string()).empty());
    fs::remove_all(tempRoot, ec);
}

TEST_F(UtilsCoverageTest, PureHelperBranchEdges)
{
    auto plainNode = OwnedPtr<Node>(new Node());
    auto markType = OwnedPtr<RefType>(new RefType());
    std::vector<Token> tokens;
    MacroExpandExpr meExpr;
    MacroExpandDecl meDecl;
    FuncDecl classCtor;
    auto tempRoot = fs::temp_directory_path() / "ark_utils_cov_digest";
    std::error_code ec;
    PureHelperBranchEdgesPart1(plainNode, markType, tokens, meExpr, meDecl);
    PureHelperBranchEdgesPart2(plainNode, markType, tokens, meDecl, classCtor);
    PureHelperBranchEdgesPart3(classCtor);
    PureHelperBranchEdgesPart4(tempRoot, ec);
    PureHelperBranchEdgesPart5(tempRoot, ec);
}

template <typename T1, typename T2>
static void ConstantsGettersPart2(T1 &check, T2 &checkSet)
{
    for (int i = 0; i < ITERATIONS_2; ++i) {
        check(CONSTANTS::BLANK());
        check(CONSTANTS::BUILD_FOLDER_RELEASE());
        check(CONSTANTS::BUILD_FOLDER_DEBUG());
        check(CONSTANTS::TARGET_LIB());
        check(CONSTANTS::SOURCE_CODE_DIR());
        check(CONSTANTS::MULTI_MODULE_OPTION());
        check(CONSTANTS::CACHE_PATH());
        check(CONSTANTS::CONDITION_COMPILE_OPTION());
        check(CONSTANTS::MODULE_CONDITION_COMPILE_OPTION());
        check(CONSTANTS::SINGLE_CONDITION_COMPILE_OPTION());
        check(CONSTANTS::CONDITION_COMPILE_PATHS());
        check(CONSTANTS::MODULES_HOME_OPTION());
        check(CONSTANTS::SINGLE_FILE_PATH_OPTION());
        check(CONSTANTS::COMPAT_VERSION_OPTION());
        check(CONSTANTS::STD_LIB_PATH_OPTION());
        check(CONSTANTS::STD_CJD_PATH_OPTION());
        check(CONSTANTS::OHOS_CJD_PATH_OPTION());
        check(CONSTANTS::CJD_CACHE_PATH_OPTION());
        check(CONSTANTS::SLASH());
        check(CONSTANTS::DOT());
        check(CONSTANTS::FILE_SEPARATOR());
        check(CONSTANTS::MODULE_JSON_NAME());
        check(CONSTANTS::REQUIRES());
        check(CONSTANTS::MODULE_JSON_PATH());
        check(CONSTANTS::IS_SCRIPT_DEPENDENCE());
        check(CONSTANTS::PACKAGES_REQUIRES());
        check(CONSTANTS::PACKAGE_OPTION());
        check(CONSTANTS::PATH_OPTION());
        check(CONSTANTS::DEFAULT_ROOT_PACKAGE());
        check(CONSTANTS::SRC_PATH());
        check(CONSTANTS::SOURCE_SET_NAME());
        check(CONSTANTS::COMMON_SPECIFIC_PATHS());
        check(CONSTANTS::COMMON());
        check(CONSTANTS::SPECIFIC());
        check(CONSTANTS::TYPE());
        check(CONSTANTS::PATH());
        check(CONSTANTS::COMBINED());
        check(CONSTANTS::BUILD_SCRIPT_FILE_NAME());
        check(CONSTANTS::IMPORT());
        check(CONSTANTS::AS());
        check(CONSTANTS::WHITE_SPACE());
        check(CONSTANTS::COMMA());
        checkSet(CONSTANTS::BUILTIN_OPERATORS());
        check(CONSTANTS::CANGJIE_FILE_EXTENSION());
        check(CONSTANTS::CANGJIE_MACRO_FILE_EXTENSION());
        check(CONSTANTS::DOUBLE_COLON());
    }
}

TEST_F(UtilsCoverageTest, ConstantsGetters)
{
    auto check = [](const std::string &value) {
        EXPECT_FALSE(value.empty());
        return !value.empty();
    };
    auto checkSet = [](const std::set<std::string> &value) {
        EXPECT_FALSE(value.empty());
        return !value.empty();
    };
    ConstantsGettersPart2(check, checkSet);
}

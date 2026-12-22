// Copyright (c) Huawei Technologies Co., Ltd. 2026. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Language Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

// Branch-coverage oriented tests for the semantic highlight node visitors in
// SemanticHighlightImpl.cpp. These helpers are free functions in namespace ark,
// so they can be driven directly with synthetic AST nodes.

#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <vector>

#include "cangjie/AST/Symbol.h"

#include "capabilities/semanticHighlight/SemanticHighlightImpl.h"
#include "cangjie/Basic/DiagnosticEngine.h"
#include "cangjie/Basic/SourceManager.h"

using namespace ark;
using namespace Cangjie;
using namespace Cangjie::AST;

namespace {
// Line/column/index literals used by the scenarios below (named for G.CNS.02).
constexpr int COL_2 = 2;
constexpr int COL_3 = 3;
constexpr int COL_4 = 4;
constexpr int COL_5 = 5;
constexpr int COL_6 = 6;
constexpr int COL_8 = 8;
constexpr int COL_10 = 10;
constexpr int COL_20 = 20;
} // namespace

namespace ark {
void AddAnnoToken(Ptr<Decl> node, std::vector<SemanticHighlightToken> &result,
    const std::vector<Cangjie::Token> &tokens, Cangjie::SourceManager *sourceManager);
void GetFuncDecl(Ptr<Node> node, std::vector<SemanticHighlightToken> &result,
    const std::vector<Cangjie::Token> &tokens, Cangjie::SourceManager *sourceManager);
void GetPrimaryDecl(Ptr<Node> node, std::vector<SemanticHighlightToken> &result,
    const std::vector<Cangjie::Token> &tokens, Cangjie::SourceManager *sourceManager);
void GetVarDecl(Ptr<Node> node, std::vector<SemanticHighlightToken> &result,
    const std::vector<Cangjie::Token> &tokens, Cangjie::SourceManager *sourceManager);
void GetPropDecl(Ptr<Node> node, std::vector<SemanticHighlightToken> &result,
    const std::vector<Cangjie::Token> &tokens, Cangjie::SourceManager *sourceManager);
void GetCallExpr(Ptr<Node> node, std::vector<SemanticHighlightToken> &result,
    const std::vector<Cangjie::Token> &tokens, Cangjie::SourceManager *sourceManager);
void GetMemberAccess(Ptr<Node> node, std::vector<SemanticHighlightToken> &result,
    const std::vector<Cangjie::Token> &tokens, Cangjie::SourceManager *sourceManager);
void GetRefExpr(Ptr<Node> node, std::vector<SemanticHighlightToken> &result,
    const std::vector<Cangjie::Token> &tokens, Cangjie::SourceManager *sourceManager);
void GetClassDecl(Ptr<Node> node, std::vector<SemanticHighlightToken> &result,
    const std::vector<Cangjie::Token> &tokens, Cangjie::SourceManager *sourceManager);
void GetRefType(Ptr<Node> node, std::vector<SemanticHighlightToken> &result,
    const std::vector<Cangjie::Token> &tokens, Cangjie::SourceManager *sourceManager);
void GetFuncParam(Ptr<Node> node, std::vector<SemanticHighlightToken> &result,
    const std::vector<Cangjie::Token> &tokens, Cangjie::SourceManager *sourceManager);
void GetInterfaceDecl(Ptr<Node> node, std::vector<SemanticHighlightToken> &result,
    const std::vector<Cangjie::Token> &tokens, Cangjie::SourceManager *sourceManager);
void GetStructDecl(Ptr<Node> node, std::vector<SemanticHighlightToken> &result,
    const std::vector<Cangjie::Token> &tokens, Cangjie::SourceManager *sourceManager);
void GetEnumDecl(Ptr<Node> node, std::vector<SemanticHighlightToken> &result,
    const std::vector<Cangjie::Token> &tokens, Cangjie::SourceManager *sourceManager);
void GetGenericParam(Ptr<Node> node, std::vector<SemanticHighlightToken> &result,
    const std::vector<Cangjie::Token> &tokens, Cangjie::SourceManager *sourceManager);
void GetQualifiedType(Ptr<Node> node, std::vector<SemanticHighlightToken> &result,
    const std::vector<Cangjie::Token> &tokens, Cangjie::SourceManager *sourceManager);
void GetMacroExtendDecl(Ptr<Node> node, std::vector<SemanticHighlightToken> &result,
    const std::vector<Cangjie::Token> &tokens, Cangjie::SourceManager *sourceManager);
void GetMacroExtendExpr(Ptr<Node> node, std::vector<SemanticHighlightToken> &result,
    const std::vector<Cangjie::Token> &tokens, Cangjie::SourceManager *sourceManager);
void GetTypeAliasDecl(Ptr<Node> node, std::vector<SemanticHighlightToken> &result,
    const std::vector<Cangjie::Token> &tokens, Cangjie::SourceManager *sourceManager);
bool RefTargetEmpty(const Ptr<Node> node);
bool SpecialTarget(const Ptr<Node> node);
void HandleInterpolationExpr(Range &range, Cangjie::SourceManager *sourceManager,
    const Position &sourcePos);
bool FindCharKeyWord(const std::string &tokenName);
} // namespace ark

namespace {
constexpr unsigned int FILE_ID = 7;

Position Pos(int line, int col)
{
    return Position{FILE_ID, line, col};
}

template <typename T> OwnedPtr<T> MakeNode()
{
    return OwnedPtr<T>(new T());
}

void SetName(Decl &decl, const std::string &name, int line = 1, int col = 1, bool raw = false)
{
    auto begin = Pos(line, col);
    auto end = Pos(line, col + static_cast<int>(name.size()));
    decl.identifier = SrcIdentifier(name, begin, end, raw);
    if (decl.begin.IsZero()) {
        decl.begin = begin;
    }
    if (decl.end.IsZero()) {
        decl.end = end;
    }
}

Symbol *MakeSymbol(const std::string &name, Node &node)
{
    return new Symbol(0, name, node, 0, "");
}

OwnedPtr<Annotation> MakeAnnotation(const std::string &name, int line = 1, int col = 1)
{
    auto anno = OwnedPtr<Annotation>(new Annotation(name, AnnotationKind::UNKNOWN, Pos(line, col)));
    anno->identifier.SetPos(Pos(line, col), Pos(line, col + static_cast<int>(name.size())));
    anno->baseExpr = OwnedPtr<Expr>(new InvalidExpr());
    return anno;
}

std::vector<SemanticHighlightToken> Run(Ptr<Node> node, Cangjie::SourceManager *sm = nullptr,
    bool expectEmpty = false)
{
    std::vector<SemanticHighlightToken> result;
    std::vector<Cangjie::Token> tokens;
    GetFuncDecl(node, result, tokens, sm);
    (void)expectEmpty;
    return result;
}
} // namespace

template <typename T1, typename T2, typename T3>
static void DeclarationVisitorsPart1(T1 &result, T2 &tokens, T3 &nonDecl)
{
    auto primaryFunc = MakeNode<FuncDecl>();
    SetName(*primaryFunc, "pf");
    primaryFunc->EnableAttr(Attribute::PRIMARY_CONSTRUCTOR);
    result.clear();
    GetFuncDecl(primaryFunc.get(), result, tokens, nullptr);
    EXPECT_TRUE(result.empty());
    result.clear();
    GetFuncDecl(nonDecl.get(), result, tokens, nullptr);
    EXPECT_TRUE(result.empty());
    auto invalidFunc = MakeNode<FuncDecl>();
    invalidFunc->identifier = SrcIdentifier("<invalid identifier>", Pos(1, 1), Pos(1, COL_20), false);
    result.clear();
    GetFuncDecl(invalidFunc.get(), result, tokens, nullptr);
    EXPECT_TRUE(result.empty());
    auto dtor = MakeNode<FuncDecl>();
    dtor->identifier = SrcIdentifier("~init", Pos(1, 1), Pos(1, COL_6), false);
    result.clear();
    GetFuncDecl(dtor.get(), result, tokens, nullptr);
    EXPECT_TRUE(result.empty());
    auto func = MakeNode<FuncDecl>();
    SetName(*func, "foo");
    func->annotations.push_back(MakeAnnotation("anno"));
    result.clear();
    GetFuncDecl(func.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    func->identifierForLsp = "foo_lsp";
    result.clear();
    GetFuncDecl(func.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    result.clear();
    GetPrimaryDecl(nonDecl.get(), result, tokens, nullptr);
    EXPECT_TRUE(result.empty());
    auto ctor = MakeNode<PrimaryCtorDecl>();
    SetName(*ctor, "init");
    ctor->annotations.push_back(MakeAnnotation("anno"));
    result.clear();
    GetPrimaryDecl(ctor.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
}

template <typename T1, typename T2, typename T3, typename T4>
static void DeclarationVisitorsPart2(T1 &result, T2 &tokens, T3 &nonDecl, T4 &sm)
{
    result.clear();
    GetVarDecl(nonDecl.get(), result, tokens, nullptr);
    EXPECT_TRUE(result.empty());
    auto var = MakeNode<VarDecl>();
    SetName(*var, "v");
    var->annotations.push_back(MakeAnnotation("anno"));
    result.clear();
    GetVarDecl(var.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    std::string content = "`raw`";
    auto varFileId = sm.AddSource("sh_var.cj", content);
    auto rawVar = MakeNode<VarDecl>();
    rawVar->identifier = SrcIdentifier("raw", Position{varFileId, 1, 2}, Position{varFileId, 1, 5}, true);
    rawVar->begin = Position{varFileId, 1, 1};
    rawVar->end = Position{varFileId, 1, 6};
    result.clear();
    GetVarDecl(rawVar.get(), result, tokens, &sm);
    EXPECT_FALSE(result.empty());
    auto rawEmpty = MakeNode<VarDecl>();
    rawEmpty->identifier = SrcIdentifier("none", Position{varFileId, 9, 1}, Position{varFileId, 9, 5}, true);
    rawEmpty->begin = Position{varFileId, 9, 1};
    rawEmpty->end = Position{varFileId, 9, 5};
    result.clear();
    GetVarDecl(rawEmpty.get(), result, tokens, &sm);
    EXPECT_FALSE(result.empty());
    result.clear();
    GetVarDecl(rawVar.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    result.clear();
    GetPropDecl(nonDecl.get(), result, tokens, nullptr);
    EXPECT_TRUE(result.empty());
    auto prop = MakeNode<PropDecl>();
    SetName(*prop, "p");
    prop->annotations.push_back(MakeAnnotation("anno"));
    result.clear();
    GetPropDecl(prop.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    result.clear();
    GetFuncParam(nonDecl.get(), result, tokens, nullptr);
    EXPECT_TRUE(result.empty());
}

template <typename T1, typename T2, typename T3, typename T4, typename T5, typename T6>
static void DeclarationVisitorsPart3(T1 &result, T2 &tokens, T3 &nonDecl, T4 &param, T5 &invalidClass, T6 &en)
{
    SetName(*param, "a");
    param->isIdentifierCompilerAdd = true;
    result.clear();
    GetFuncParam(param.get(), result, tokens, nullptr);
    EXPECT_TRUE(result.empty());
    param->isIdentifierCompilerAdd = false;
    param->annotations.push_back(MakeAnnotation("anno"));
    result.clear();
    GetFuncParam(param.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    invalidClass->identifier = SrcIdentifier("<invalid identifier>", Pos(1, 1), Pos(1, COL_20), false);
    result.clear();
    GetClassDecl(nonDecl.get(), result, tokens, nullptr);
    GetClassDecl(invalidClass.get(), result, tokens, nullptr);
    EXPECT_TRUE(result.empty());
    auto cls = MakeNode<ClassDecl>();
    SetName(*cls, "C");
    cls->annotations.push_back(MakeAnnotation("anno"));
    result.clear();
    GetClassDecl(cls.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    auto iface = MakeNode<InterfaceDecl>();
    SetName(*iface, "I");
    iface->annotations.push_back(MakeAnnotation("anno"));
    result.clear();
    GetInterfaceDecl(nonDecl.get(), result, tokens, nullptr);
    GetInterfaceDecl(invalidClass.get(), result, tokens, nullptr);
    EXPECT_TRUE(result.empty());
    GetInterfaceDecl(iface.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    auto st = MakeNode<StructDecl>();
    SetName(*st, "S");
    st->annotations.push_back(MakeAnnotation("anno"));
    result.clear();
    GetStructDecl(nonDecl.get(), result, tokens, nullptr);
    GetStructDecl(invalidClass.get(), result, tokens, nullptr);
    EXPECT_TRUE(result.empty());
    GetStructDecl(st.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    SetName(*en, "E");
}

template <typename T1, typename T2, typename T3, typename T4, typename T5, typename T6>
static void DeclarationVisitorsPart4(T1 &result, T2 &tokens, T3 &nonDecl, T4 &invalidClass, T5 &en, T6 &qt)
{
    en->annotations.push_back(MakeAnnotation("anno"));
    result.clear();
    GetEnumDecl(nonDecl.get(), result, tokens, nullptr);
    GetEnumDecl(invalidClass.get(), result, tokens, nullptr);
    EXPECT_TRUE(result.empty());
    GetEnumDecl(en.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    auto alias = MakeNode<TypeAliasDecl>();
    SetName(*alias, "A");
    alias->annotations.push_back(MakeAnnotation("anno"));
    result.clear();
    GetTypeAliasDecl(nonDecl.get(), result, tokens, nullptr);
    GetTypeAliasDecl(invalidClass.get(), result, tokens, nullptr);
    EXPECT_TRUE(result.empty());
    GetTypeAliasDecl(alias.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    result.clear();
    GetGenericParam(nonDecl.get(), result, tokens, nullptr);
    EXPECT_TRUE(result.empty());
    auto badGeneric = MakeNode<GenericParamDecl>();
    badGeneric->identifier = SrcIdentifier("<invalid identifier>", Pos(1, 1), Pos(1, COL_20), false);
    result.clear();
    GetGenericParam(badGeneric.get(), result, tokens, nullptr);
    EXPECT_TRUE(result.empty());
    auto generic = MakeNode<GenericParamDecl>();
    SetName(*generic, "T");
    generic->annotations.push_back(MakeAnnotation("anno"));
    result.clear();
    GetGenericParam(generic.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    result.clear();
    GetQualifiedType(nonDecl.get(), result, tokens, nullptr);
    EXPECT_TRUE(result.empty());
    qt->field = SrcIdentifier("field", Pos(1, 1), Pos(1, COL_6), false);
    qt->begin = Pos(1, 1);
    qt->end = Pos(1, COL_6);
    result.clear();
    GetQualifiedType(qt.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    auto classTarget = MakeNode<ClassDecl>();
    qt->target = classTarget.get();
}

template <typename T1, typename T2, typename T3, typename T4>
static void DeclarationVisitorsPart5(T1 &result, T2 &tokens, T3 &pkg, T4 &qt)
{
    result.clear();
    GetQualifiedType(qt.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    auto ifaceTarget = MakeNode<InterfaceDecl>();
    qt->target = ifaceTarget.get();
    result.clear();
    GetQualifiedType(qt.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    auto funcTarget = MakeNode<FuncDecl>();
    qt->target = funcTarget.get();
    result.clear();
    GetQualifiedType(qt.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    auto enumTarget = MakeNode<EnumDecl>();
    qt->target = enumTarget.get();
    result.clear();
    GetQualifiedType(qt.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    auto structTarget = MakeNode<StructDecl>();
    qt->target = structTarget.get();
    result.clear();
    GetQualifiedType(qt.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    auto aliasTarget = MakeNode<TypeAliasDecl>();
    qt->target = aliasTarget.get();
    result.clear();
    GetQualifiedType(qt.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    auto packageTarget = OwnedPtr<PackageDecl>(new PackageDecl(pkg));
    qt->target = packageTarget.get();
    result.clear();
    GetQualifiedType(qt.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    auto varTarget = MakeNode<VarDecl>();
    qt->target = varTarget.get();
    result.clear();
    GetQualifiedType(qt.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
}

TEST(SemanticHighlightCoverageTest, DeclarationVisitors)
{
    std::vector<SemanticHighlightToken> result;
    std::vector<Cangjie::Token> tokens;
    Package pkg("testpkg");
    auto nonDecl = MakeNode<InvalidExpr>();
    SourceManager sm;
    auto param = MakeNode<FuncParam>();
    auto invalidClass = MakeNode<ClassDecl>();
    auto en = MakeNode<EnumDecl>();
    auto qt = MakeNode<QualifiedType>();
    DeclarationVisitorsPart1(result, tokens, nonDecl);
    DeclarationVisitorsPart2(result, tokens, nonDecl, sm);
    DeclarationVisitorsPart3(result, tokens, nonDecl, param, invalidClass, en);
    DeclarationVisitorsPart4(result, tokens, nonDecl, invalidClass, en, qt);
    DeclarationVisitorsPart5(result, tokens, pkg, qt);
}

template <typename T1, typename T2, typename T3, typename T4, typename T5>
static void ExpressionAndTypeVisitorsPart1(T1 &result, T2 &tokens, T3 &nonExpr, T4 &call, T5 &fn)
{
    result.clear();
    GetCallExpr(nonExpr.get(), result, tokens, nullptr);
    EXPECT_TRUE(result.empty());
    call->begin = Pos(1, 1);
    call->end = Pos(1, COL_10);
    call->leftParenPos = Pos(1, COL_6);
    result.clear();
    GetCallExpr(call.get(), result, tokens, nullptr);
    EXPECT_TRUE(result.empty());
    call->symbol = MakeSymbol("foo", *call);
    result.clear();
    GetCallExpr(call.get(), result, tokens, nullptr);
    EXPECT_TRUE(result.empty());
    SetName(*fn, "foo");
    call->resolvedFunction = fn.get();
    result.clear();
    GetCallExpr(call.get(), result, tokens, nullptr);
    EXPECT_TRUE(result.empty());
    call->baseFunc = OwnedPtr<Expr>(new MemberAccess());
    result.clear();
    GetCallExpr(call.get(), result, tokens, nullptr);
    EXPECT_TRUE(result.empty());
    call->baseFunc = OwnedPtr<Expr>(new RefExpr());
    result.clear();
    GetCallExpr(call.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    call->leftParenPos = Pos(1, COL_8);
    result.clear();
    GetCallExpr(call.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    SetName(*fn, "init");
    call->callKind = CallKind::CALL_INVALID;
    result.clear();
    GetCallExpr(call.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    call->callKind = CallKind::CALL_DECLARED_FUNCTION;
}

template <typename T1, typename T2, typename T3, typename T4, typename T5, typename T6>
static void ExpressionAndTypeVisitorsPart2(T1 &result, T2 &tokens, T3 &nonExpr, T4 &call, T5 &fn, T6 &ma)
{
    result.clear();
    GetCallExpr(call.get(), result, tokens, nullptr);
    EXPECT_TRUE(result.empty());
    SetName(*fn, "bar");
    result.clear();
    GetCallExpr(call.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    result.clear();
    GetMemberAccess(nonExpr.get(), result, tokens, nullptr);
    EXPECT_TRUE(result.empty());
    ma->field = SrcIdentifier("<invalid identifier>", Pos(1, COL_2), Pos(1, COL_20), false);
    result.clear();
    GetMemberAccess(ma.get(), result, tokens, nullptr);
    EXPECT_TRUE(result.empty());
    ma->field = SrcIdentifier("fld", Pos(1, COL_2), Pos(1, COL_5), false);
    ma->begin = Pos(1, 1);
    ma->end = Pos(1, COL_5);
    ma->isAlone = true;
    result.clear();
    GetMemberAccess(ma.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    auto initTarget = MakeNode<FuncDecl>();
    SetName(*initTarget, "init");
    ma->target = initTarget.get();
    result.clear();
    GetMemberAccess(ma.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    auto classTarget = MakeNode<ClassDecl>();
    ma->target = classTarget.get();
    result.clear();
    GetMemberAccess(ma.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    auto enumTarget = MakeNode<EnumDecl>();
    ma->target = enumTarget.get();
    result.clear();
    GetMemberAccess(ma.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    auto structTarget = MakeNode<StructDecl>();
    ma->target = structTarget.get();
    result.clear();
    GetMemberAccess(ma.get(), result, tokens, nullptr);
}

template <typename T1, typename T2, typename T3, typename T4, typename T5, typename T6>
static void ExpressionAndTypeVisitorsPart3(T1 &result, T2 &tokens, T3 &pkg, T4 &nonExpr, T5 &ma, T6 &refType)
{
    EXPECT_FALSE(result.empty());
    auto aliasTarget = MakeNode<TypeAliasDecl>();
    ma->target = aliasTarget.get();
    result.clear();
    GetMemberAccess(ma.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    auto packageTarget = OwnedPtr<PackageDecl>(new PackageDecl(pkg));
    ma->target = packageTarget.get();
    result.clear();
    GetMemberAccess(ma.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    auto funcTarget = MakeNode<FuncDecl>();
    SetName(*funcTarget, "memberFn");
    ma->target = funcTarget.get();
    result.clear();
    GetMemberAccess(ma.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    auto varTarget = MakeNode<VarDecl>();
    ma->target = varTarget.get();
    ma->isAlone = false;
    result.clear();
    GetMemberAccess(ma.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    ma->isAlone = true;
    ma->field = SrcIdentifier("", Pos(1, COL_2), Pos(1, COL_2), false);
    result.clear();
    GetMemberAccess(ma.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    result.clear();
    GetRefType(nonExpr.get(), result, tokens, nullptr);
    EXPECT_TRUE(result.empty());
    auto optionRef = MakeNode<RefType>();
    optionRef->ref.identifier = SrcIdentifier("Option", Position{0, 0, 0}, Position{0, 0, 0}, false);
    auto optionSymbol = MakeSymbol("Option", *optionRef);
    optionRef->symbol = optionSymbol;
    result.clear();
    GetRefType(optionRef.get(), result, tokens, nullptr);
    EXPECT_TRUE(result.empty());
    refType->ref.identifier = SrcIdentifier("Foo", Pos(1, 1), Pos(1, COL_4), false);
    refType->begin = Pos(1, 1);
    refType->end = Pos(1, COL_4);
}

template <typename T1, typename T2, typename T3, typename T4>
static void ExpressionAndTypeVisitorsPart4(T1 &result, T2 &tokens, T3 &pkg, T4 &refType)
{
    result.clear();
    GetRefType(refType.get(), result, tokens, nullptr);
    EXPECT_TRUE(result.empty());
    auto pkgTarget = OwnedPtr<PackageDecl>(new PackageDecl(pkg));
    refType->ref.target = pkgTarget.get();
    result.clear();
    GetRefType(refType.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    auto cTarget = MakeNode<ClassDecl>();
    refType->ref.target = cTarget.get();
    result.clear();
    GetRefType(refType.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    auto eTarget = MakeNode<EnumDecl>();
    refType->ref.target = eTarget.get();
    result.clear();
    GetRefType(refType.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    auto bTarget = OwnedPtr<BuiltInDecl>(new BuiltInDecl(BuiltInType::ARRAY));
    refType->ref.target = bTarget.get();
    result.clear();
    GetRefType(refType.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    auto tTarget = MakeNode<TypeAliasDecl>();
    refType->ref.target = tTarget.get();
    result.clear();
    GetRefType(refType.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    auto iTarget = MakeNode<InterfaceDecl>();
    refType->ref.target = iTarget.get();
    result.clear();
    GetRefType(refType.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    auto sTarget = MakeNode<StructDecl>();
    refType->ref.target = sTarget.get();
    result.clear();
    GetRefType(refType.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    auto vTarget = MakeNode<VarDecl>();
    refType->ref.target = vTarget.get();
    result.clear();
    GetRefType(refType.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
}

TEST(SemanticHighlightCoverageTest, ExpressionAndTypeVisitors)
{
    std::vector<SemanticHighlightToken> result;
    std::vector<Cangjie::Token> tokens;
    Package pkg("testpkg");
    auto nonExpr = MakeNode<InvalidExpr>();
    auto call = MakeNode<CallExpr>();
    auto fn = MakeNode<FuncDecl>();
    auto ma = MakeNode<MemberAccess>();
    auto refType = MakeNode<RefType>();
    ExpressionAndTypeVisitorsPart1(result, tokens, nonExpr, call, fn);
    ExpressionAndTypeVisitorsPart2(result, tokens, nonExpr, call, fn, ma);
    ExpressionAndTypeVisitorsPart3(result, tokens, pkg, nonExpr, ma, refType);
    ExpressionAndTypeVisitorsPart4(result, tokens, pkg, refType);
}

template <typename T1, typename T2, typename T3>
static void RefExprAndSpecialTargetsPart1(T1 &result, T2 &tokens, T3 &ref)
{
    auto nonRef = MakeNode<InvalidExpr>();
    EXPECT_TRUE(RefTargetEmpty(nonRef.get()));
    ref->ref.identifier = SrcIdentifier("r", Pos(1, 1), Pos(1, COL_2), false);
    ref->begin = Pos(1, 1);
    ref->end = Pos(1, COL_2);
    EXPECT_TRUE(RefTargetEmpty(ref.get()));
    EXPECT_FALSE(SpecialTarget(ref.get()));
    result.clear();
    GetRefExpr(nonRef.get(), result, tokens, nullptr);
    EXPECT_TRUE(result.empty());
    result.clear();
    GetRefExpr(ref.get(), result, tokens, nullptr);
    EXPECT_TRUE(result.empty());
    auto classTarget = MakeNode<ClassDecl>();
    ref->ref.target = classTarget.get();
    EXPECT_FALSE(RefTargetEmpty(ref.get()));
    EXPECT_TRUE(SpecialTarget(ref.get()));
    result.clear();
    GetRefExpr(ref.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    auto enumTarget = MakeNode<EnumDecl>();
    ref->ref.target = enumTarget.get();
    EXPECT_TRUE(SpecialTarget(ref.get()));
    result.clear();
    GetRefExpr(ref.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    auto structTarget = MakeNode<StructDecl>();
    ref->ref.target = structTarget.get();
    EXPECT_TRUE(SpecialTarget(ref.get()));
    result.clear();
    GetRefExpr(ref.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    auto builtinTarget = OwnedPtr<BuiltInDecl>(new BuiltInDecl(BuiltInType::ARRAY));
    ref->ref.target = builtinTarget.get();
    EXPECT_TRUE(SpecialTarget(ref.get()));
    result.clear();
    GetRefExpr(ref.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
}

template <typename T1, typename T2, typename T3, typename T4, typename T5>
static void RefExprAndSpecialTargetsPart2(T1 &result, T2 &tokens, T3 &pkg, T4 &ref, T5 &varTarget)
{
    auto aliasTarget = MakeNode<TypeAliasDecl>();
    ref->ref.target = aliasTarget.get();
    EXPECT_TRUE(SpecialTarget(ref.get()));
    result.clear();
    GetRefExpr(ref.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    auto interfaceTarget = MakeNode<InterfaceDecl>();
    ref->ref.target = interfaceTarget.get();
    result.clear();
    GetRefExpr(ref.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    auto initFunc = MakeNode<FuncDecl>();
    SetName(*initFunc, "init");
    ref->ref.target = initFunc.get();
    EXPECT_TRUE(SpecialTarget(ref.get()));
    result.clear();
    GetRefExpr(ref.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    auto normalFunc = MakeNode<FuncDecl>();
    SetName(*normalFunc, "f");
    ref->ref.target = normalFunc.get();
    EXPECT_FALSE(SpecialTarget(ref.get()));
    result.clear();
    GetRefExpr(ref.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    auto packageTarget = OwnedPtr<PackageDecl>(new PackageDecl(pkg));
    ref->ref.target = packageTarget.get();
    EXPECT_FALSE(SpecialTarget(ref.get()));
    result.clear();
    GetRefExpr(ref.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    ref->ref.target = varTarget.get();
    EXPECT_FALSE(SpecialTarget(ref.get()));
    ref->isBaseFunc = true;
    result.clear();
    GetRefExpr(ref.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    auto otherTarget = OwnedPtr<PackageDecl>(new PackageDecl(pkg));
    ref->ref.target = otherTarget.get();
    result.clear();
    GetRefExpr(ref.get(), result, tokens, nullptr);
}

template <typename T1, typename T2, typename T3, typename T4>
static void RefExprAndSpecialTargetsPart3(T1 &result, T2 &tokens, T3 &ref, T4 &varTarget)
{
    EXPECT_FALSE(result.empty());
    ref->ref.target = varTarget.get();
    ref->isBaseFunc = false;
    SourceManager sm;
    auto dollarFileId = sm.AddSource("ref_dollar.cj", "$abc");
    ref->ref.identifier = SrcIdentifier("abc", Position{dollarFileId, 1, 2}, Position{dollarFileId, 1, 5}, false);
    ref->begin = Position{dollarFileId, 1, 1};
    ref->end = Position{dollarFileId, 1, 5};
    result.clear();
    GetRefExpr(ref.get(), result, tokens, &sm);
    EXPECT_FALSE(result.empty());
    result.clear();
    GetRefExpr(ref.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
}

TEST(SemanticHighlightCoverageTest, RefExprAndSpecialTargets)
{
    std::vector<SemanticHighlightToken> result;
    std::vector<Cangjie::Token> tokens;
    Package pkg("testpkg");
    auto ref = MakeNode<RefExpr>();
    auto varTarget = MakeNode<VarDecl>();
    RefExprAndSpecialTargetsPart1(result, tokens, ref);
    RefExprAndSpecialTargetsPart2(result, tokens, pkg, ref, varTarget);
    RefExprAndSpecialTargetsPart3(result, tokens, ref, varTarget);
}

TEST(SemanticHighlightCoverageTest, MacroAndInterpolationHelpers)
{
    std::vector<SemanticHighlightToken> result;
    std::vector<Cangjie::Token> tokens;

    auto macroDecl = MakeNode<MacroExpandDecl>();
    SetName(*macroDecl, "M");
    macroDecl->invocation.macroCallDiagInfo.identifierPos = Pos(1, COL_2);
    macroDecl->invocation.macroCallDiagInfo.identifier = "M";
    macroDecl->annotations.push_back(MakeAnnotation("anno"));
    result.clear();
    GetMacroExtendDecl(macroDecl.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    macroDecl->invocation.fullNameDotPos.push_back(Pos(1, COL_4));
    result.clear();
    GetMacroExtendDecl(macroDecl.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());

    auto macroExpr = MakeNode<MacroExpandExpr>();
    macroExpr->begin = Pos(1, COL_2);
    macroExpr->end = Pos(1, COL_4);
    macroExpr->invocation.macroCallDiagInfo.identifierPos = Pos(1, COL_2);
    macroExpr->invocation.macroCallDiagInfo.identifier = "M";
    result.clear();
    GetMacroExtendExpr(macroExpr.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());
    macroExpr->invocation.fullNameDotPos.push_back(Pos(1, COL_4));
    result.clear();
    GetMacroExtendExpr(macroExpr.get(), result, tokens, nullptr);
    EXPECT_FALSE(result.empty());

    // HandleInterpolationExpr
    ark::Range range{Pos(1, 1), Pos(1, 3)};
    HandleInterpolationExpr(range, nullptr, Pos(1, 1));
    EXPECT_EQ(range.start.column, 1);
    ark::Range badRange{Pos(1, 3), Pos(1, 3)};
    HandleInterpolationExpr(badRange, nullptr, Pos(1, COL_3));
    EXPECT_EQ(badRange.start.column, COL_3);
    SourceManager sm;
    auto interpFileId = sm.AddSource("interp.cj", "$abc");
    ark::Range dollarRange{Position{interpFileId, 1, 1}, Position{interpFileId, 1, 3}};
    HandleInterpolationExpr(dollarRange, &sm, Position{interpFileId, 1, 1});
    EXPECT_EQ(dollarRange.start.column, COL_2);
    ark::Range noSourceRange{Pos(1, 1), Pos(1, 2)};
    HandleInterpolationExpr(noSourceRange, &sm, Position{interpFileId, 9, 1});
    EXPECT_EQ(noSourceRange.start.column, 1);

    // FindCharKeyWord
    EXPECT_FALSE(FindCharKeyWord("public"));
    EXPECT_TRUE(FindCharKeyWord("func"));
    EXPECT_FALSE(FindCharKeyWord("+"));
    EXPECT_FALSE(FindCharKeyWord("definitelyNotAKeyword"));
    EXPECT_TRUE(FindCharKeyWord("!in"));
}

template <typename T1>
static void NodeValidityAndNeedHighlightPart1(T1 &sm)
{
    auto decl = MakeNode<ClassDecl>();
    SetName(*decl, "D");
    EXPECT_FALSE(SemanticHighlightImpl::NodeValid(nullptr, FILE_ID, "D"));
    EXPECT_FALSE(SemanticHighlightImpl::NodeValid(decl.get(), FILE_ID + 1, "D"));
    decl->begin = Pos(1, 1);
    decl->end = Pos(1, COL_2);
    EXPECT_FALSE(SemanticHighlightImpl::NodeValid(decl.get(), FILE_ID, "func"));
    auto zeroDecl = MakeNode<ClassDecl>();
    zeroDecl->begin = Pos(1, 1);
    zeroDecl->end = Pos(0, 0);
    EXPECT_FALSE(SemanticHighlightImpl::NodeValid(zeroDecl.get(), FILE_ID, "D"));
    auto compilerDecl = MakeNode<ClassDecl>();
    compilerDecl->begin = Pos(1, 1);
    compilerDecl->end = Pos(1, COL_2);
    compilerDecl->EnableAttr(Attribute::COMPILER_ADD);
    EXPECT_FALSE(SemanticHighlightImpl::NodeValid(compilerDecl.get(), FILE_ID, "D"));
    compilerDecl->EnableAttr(Attribute::IS_CLONED_SOURCE_CODE);
    EXPECT_TRUE(SemanticHighlightImpl::NodeValid(compilerDecl.get(), FILE_ID, "D"));
    compilerDecl->DisableAttr(Attribute::IS_CLONED_SOURCE_CODE);
    compilerDecl->EnableAttr(Attribute::PRIMARY_CONSTRUCTOR);
    EXPECT_TRUE(SemanticHighlightImpl::NodeValid(compilerDecl.get(), FILE_ID, "D"));
    EXPECT_TRUE(SemanticHighlightImpl::NodeValid(decl.get(), FILE_ID, "D"));
    sm.AddSource("need_hl.cj", "let foo = 1");
}

template <typename T1, typename T2>
static void NodeValidityAndNeedHighlightPart2(T1 &sm, T2 &diag)
{
    ArkAST ast({"need_hl.cj", "let foo = 1"}, nullptr, diag, nullptr, &sm);
    ASSERT_FALSE(ast.tokens.empty());
    auto nonMember = MakeNode<RefExpr>();
    EXPECT_FALSE(SemanticHighlightImpl::NeedHightlight(ast, nonMember.get()));
    auto ma = MakeNode<MemberAccess>();
    ma->field = SrcIdentifier("<invalid identifier>", Pos(1, COL_2), Pos(1, COL_20), false);
    EXPECT_FALSE(SemanticHighlightImpl::NeedHightlight(ast, ma.get()));
    ma->field = SrcIdentifier("foo", Pos(1, COL_5), Pos(1, COL_8), false);
    ma->begin = Pos(1, COL_5);
    ma->end = Pos(1, 0);
    EXPECT_FALSE(SemanticHighlightImpl::NeedHightlight(ast, ma.get()));
    Cangjie::Token identToken(TokenKind::END);
    Cangjie::Token letToken(TokenKind::END);
    for (const auto &tok : ast.tokens) {
        if (tok.kind == TokenKind::IDENTIFIER) {
            identToken = tok;
        } else if (tok.kind == TokenKind::LET) {
            letToken = tok;
        }
    }
    ma->begin = Position{identToken.Begin().fileID, identToken.Begin().line, identToken.Begin().column};
    ma->end = Position{identToken.Begin().fileID, identToken.Begin().line,
        identToken.Begin().column + static_cast<int>(identToken.Value().size())};
    EXPECT_TRUE(SemanticHighlightImpl::NeedHightlight(ast, ma.get()));
    ma->end = Position{identToken.Begin().fileID, identToken.Begin().line,
        identToken.Begin().column + static_cast<int>(identToken.Value().size()) + 1};
    EXPECT_FALSE(SemanticHighlightImpl::NeedHightlight(ast, ma.get()));
    ma->end = Position{letToken.Begin().fileID, letToken.Begin().line,
        letToken.Begin().column + static_cast<int>(letToken.Value().size())};
    EXPECT_FALSE(SemanticHighlightImpl::NeedHightlight(ast, ma.get()));
}

TEST(SemanticHighlightCoverageTest, NodeValidityAndNeedHighlight)
{
    SourceManager sm;
    DiagnosticEngine diag;
    NodeValidityAndNeedHighlightPart1(sm);
    NodeValidityAndNeedHighlightPart2(sm, diag);
}

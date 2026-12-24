// Copyright (c) Huawei Technologies Co., Ltd. 2026. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

// Coverage tests for SymbolCollector helpers and local methods. The
// implementation is included directly so that anonymous helpers and private
// methods can be exercised with synthetic AST nodes.

#include <gtest/gtest.h>
#include <algorithm>
#include <atomic>
#include <cassert>
#include <deque>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <queue>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>
#include <cangjie/Option/Option.h>
#include "index/SymbolCollector.h"
#include "index/SymbolCollector.cpp"

using namespace ark;
using namespace Cangjie;
using namespace Cangjie::AST;
using namespace ark::lsp;

namespace {
// Line/column/index literals used by the scenarios below (named for G.CNS.02).
constexpr int ACCESS_LEVEL_99 = 99;
constexpr int COL_2 = 2;
constexpr int COL_3 = 3;
constexpr int COL_5 = 5;
constexpr int COL_7 = 7;
constexpr int COL_8 = 8;
constexpr int COL_9 = 9;
constexpr int COL_10 = 10;
constexpr int FILE_ID_2 = 2;
constexpr int FILE_ID_7 = 7;
constexpr int LINE_2 = 2;
constexpr int LINE_3 = 3;
constexpr int LINE_9 = 9;
constexpr std::size_t SIZE_2 = 2;
constexpr std::uint64_t ID_7 = 7;
constexpr std::uint64_t ID_8 = 8;
constexpr std::uint64_t ID_4242 = 4242;
} // namespace

namespace {
Position Pos(unsigned line, unsigned column, unsigned fileID = 1)
{
    return Position{static_cast<unsigned int>(fileID), static_cast<int>(line), static_cast<int>(column)};
}

CommentGroups MakeComments()
{
    CommentGroups cg;
    cg.leadingComments.emplace_back();
    return cg;
}

void ClearModifiers(Decl &d)
{
    d.DisableAttr(Attribute::PUBLIC);
    d.DisableAttr(Attribute::PROTECTED);
    d.DisableAttr(Attribute::INTERNAL);
    d.DisableAttr(Attribute::PRIVATE);
    d.DisableAttr(Attribute::CONSTRUCTOR);
    d.DisableAttr(Attribute::ENUM_CONSTRUCTOR);
    d.DisableAttr(Attribute::STATIC);
    d.DisableAttr(Attribute::GENERIC);
    d.DisableAttr(Attribute::GLOBAL);
    d.DisableAttr(Attribute::IMPLICIT_ADD);
    d.DisableAttr(Attribute::IN_CLASSLIKE);
    d.DisableAttr(Attribute::IN_ENUM);
    d.DisableAttr(Attribute::IN_STRUCT);
    d.DisableAttr(Attribute::IN_EXTEND);
    d.DisableAttr(Attribute::PRIMARY_CONSTRUCTOR);
    d.DisableAttr(Attribute::COMPILER_ADD);
    d.DisableAttr(Attribute::MACRO_FUNC);
    d.DisableAttr(Attribute::OPERATOR);
    d.DisableAttr(Attribute::ABSTRACT);
}

void SetIdentPos(Decl &d, const std::string &name, unsigned line = 1, unsigned column = 1, unsigned fileID = 1)
{
    d.identifier = SrcIdentifier(name);
    d.identifier.SetPos(Pos(line, column, fileID),
        Pos(line, column + static_cast<unsigned>(name.size()), fileID));
    d.begin = Pos(line, column, fileID);
    d.end = Pos(line, column + static_cast<unsigned>(name.size()), fileID);
}
} // namespace

class SymbolCollectorCoverageTest : public testing::Test {
protected:
    DiagnosticEngine diag;
    TypeManager tm;
    GlobalOptions opts;
    std::unique_ptr<ImportManager> im;

    void SetUp() override
    {
        im = std::make_unique<ImportManager>(diag, tm, opts);
    }

    std::unique_ptr<SymbolCollector> MakeSC(bool cjo = false)
    {
        return std::make_unique<SymbolCollector>(tm, *im, cjo);
    }
};

TEST_F(SymbolCollectorCoverageTest, MacroMethodNameAndContext)
{
    EXPECT_TRUE(IsMacroGeneratedMethodName("init"));
    EXPECT_TRUE(IsMacroGeneratedMethodName("aboutToAppear"));
    EXPECT_TRUE(IsMacroGeneratedMethodName("aboutToDisappear"));
    EXPECT_TRUE(IsMacroGeneratedMethodName("updateWithValueParams"));
    EXPECT_TRUE(IsMacroGeneratedMethodName("get_value"));
    EXPECT_TRUE(IsMacroGeneratedMethodName("set_value"));
    EXPECT_TRUE(IsMacroGeneratedMethodName("__generated"));
    EXPECT_TRUE(IsMacroGeneratedMethodName("aboutToSomething"));
    EXPECT_TRUE(IsMacroGeneratedMethodName("purgeValue"));
    EXPECT_FALSE(IsMacroGeneratedMethodName("normal"));
    EXPECT_FALSE(IsMacroGeneratedMethodName(""));

    FuncDecl fd;
    EXPECT_FALSE(SymbolCollector::IsMacroGeneratedByContext(&fd, "get_value"));
    auto *macro = new MacroExpandDecl();
    fd.curMacroCall = macro;
    fd.isInMacroCall = true;
    EXPECT_FALSE(SymbolCollector::IsMacroGeneratedByContext(&fd, "get_value"));
    fd.isInMacroCall = false;
    EXPECT_TRUE(SymbolCollector::IsMacroGeneratedByContext(&fd, "get_value"));
    EXPECT_TRUE(SymbolCollector::IsMacroGeneratedByContext(&fd, "set_value"));
    EXPECT_TRUE(SymbolCollector::IsMacroGeneratedByContext(&fd, "__generated"));
    EXPECT_TRUE(SymbolCollector::IsMacroGeneratedByContext(&fd, "updateWithValueParams"));
    EXPECT_FALSE(SymbolCollector::IsMacroGeneratedByContext(&fd, "normal"));
}

TEST_F(SymbolCollectorCoverageTest, ComponentEntryMacroRefs)
{
    RefExpr ref;
    EXPECT_FALSE(IsInComponentOrEntryMacro(ref));

    auto *macro = new MacroExpandDecl();
    ref.curMacroCall = macro;
    // invocation.target is null
    EXPECT_FALSE(IsInComponentOrEntryMacro(ref));

    Decl target;
    target.identifier = "Component";
    macro->invocation.target = &target;
    EXPECT_TRUE(IsInComponentOrEntryMacro(ref));

    target.identifier = "Entry";
    EXPECT_TRUE(IsInComponentOrEntryMacro(ref));

    target.identifier = "Other";
    EXPECT_FALSE(IsInComponentOrEntryMacro(ref));

    target.identifier = "Component";
    ref.isInMacroCall = true;
    EXPECT_FALSE(IsInComponentOrEntryMacro(ref));
    ref.isInMacroCall = false;

    // curMacroCall pointing at a node without invocation.
    VarDecl plainNode;
    ref.curMacroCall = &plainNode;
    EXPECT_FALSE(IsInComponentOrEntryMacro(ref));
}

TEST_F(SymbolCollectorCoverageTest, CurMacroAndComments)
{
    FuncDecl d;
    EXPECT_EQ(GetCurMacro(d), nullptr);

    auto *macro = new MacroExpandDecl();
    d.curMacroCall = macro;
    EXPECT_EQ(GetCurMacro(d).get(), static_cast<Node *>(macro));
    d.curMacroCall = nullptr;

    Decl outer;
    auto *macro2 = new MacroExpandDecl();
    outer.curMacroCall = macro2;
    Decl inner;
    inner.outerDecl = &outer;
    EXPECT_EQ(GetCurMacro(inner).get(), static_cast<Node *>(macro2));

    Decl outer2;
    outer2.outerDecl = &outer;
    Decl inner2;
    inner2.outerDecl = &outer2;
    EXPECT_EQ(GetCurMacro(inner2).get(), static_cast<Node *>(macro2));

    // FindCommentsInMacroCall null parameters.
    EXPECT_TRUE(FindCommentsInMacroCall(nullptr, nullptr).IsEmpty());
    EXPECT_TRUE(FindCommentsInMacroCall(&d, nullptr).IsEmpty());
    EXPECT_TRUE(FindCommentsInMacroCall(nullptr, &outer).IsEmpty());

    Block block;
    auto *fdOwned = new FuncDecl();
    SetIdentPos(*fdOwned, "foo", LINE_2, COL_5);
    fdOwned->comments = MakeComments();
    FuncDecl *fdPtr = fdOwned;
    block.body.emplace_back(OwnedPtr<Node>(fdOwned));
    CommentGroups found = FindCommentsInMacroCall(fdPtr, &block);
    EXPECT_FALSE(found.IsEmpty());

    // Mismatching identifier / begin / end / empty comments branches.
    FuncDecl probe;
    SetIdentPos(probe, "bar", LINE_2, COL_5);
    EXPECT_TRUE(FindCommentsInMacroCall(&probe, &block).IsEmpty());
    SetIdentPos(probe, "foo", LINE_2, COL_5);
    probe.begin = Pos(LINE_3, COL_5);
    EXPECT_TRUE(FindCommentsInMacroCall(&probe, &block).IsEmpty());
    SetIdentPos(probe, "foo", LINE_2, COL_5);
    probe.end = Pos(LINE_9, COL_5);
    EXPECT_TRUE(FindCommentsInMacroCall(&probe, &block).IsEmpty());
    SetIdentPos(probe, "foo", LINE_2, COL_5);
    fdPtr->comments = CommentGroups{};
    EXPECT_TRUE(FindCommentsInMacroCall(&probe, &block).IsEmpty());

    // GetDeclComments direct and empty branches.
    FuncDecl withComments;
    withComments.comments = MakeComments();
    EXPECT_FALSE(GetDeclComments(withComments).IsEmpty());
    FuncDecl noComments;
    EXPECT_TRUE(GetDeclComments(noComments).IsEmpty());
}

template <typename T1>
static void ModifierHelpersPart1(T1 &checkImportMod)
{
    Decl d;
    ClearModifiers(d);
    EXPECT_EQ(GetDeclModifier(static_cast<const Decl &>(d)), ark::lsp::Modifier::UNDEFINED);
    d.EnableAttr(Attribute::PUBLIC);
    EXPECT_EQ(GetDeclModifier(static_cast<const Decl &>(d)), ark::lsp::Modifier::PUBLIC);
    ClearModifiers(d);
    d.EnableAttr(Attribute::PROTECTED);
    EXPECT_EQ(GetDeclModifier(static_cast<const Decl &>(d)), ark::lsp::Modifier::PROTECTED);
    ClearModifiers(d);
    d.EnableAttr(Attribute::INTERNAL);
    EXPECT_EQ(GetDeclModifier(static_cast<const Decl &>(d)), ark::lsp::Modifier::INTERNAL);
    ClearModifiers(d);
    d.EnableAttr(Attribute::PRIVATE);
    EXPECT_EQ(GetDeclModifier(static_cast<const Decl &>(d)), ark::lsp::Modifier::PRIVATE);
    EXPECT_EQ(GetPackageModifier(AccessLevel::PUBLIC), ark::lsp::Modifier::PUBLIC);
    EXPECT_EQ(GetPackageModifier(AccessLevel::PROTECTED), ark::lsp::Modifier::PROTECTED);
    EXPECT_EQ(GetPackageModifier(AccessLevel::INTERNAL), ark::lsp::Modifier::INTERNAL);
    EXPECT_EQ(GetPackageModifier(AccessLevel::PRIVATE), ark::lsp::Modifier::PRIVATE);
    EXPECT_EQ(GetPackageModifier(static_cast<AccessLevel>(ACCESS_LEVEL_99)), ark::lsp::Modifier::PUBLIC);
    EXPECT_EQ(ark::lsp::GetDeclModifier(Ptr<Decl>()), ark::lsp::Modifier::UNDEFINED);
    Decl md;
    ClearModifiers(md);
    EXPECT_EQ(ark::lsp::GetDeclModifier(Ptr<Decl>(&md)), ark::lsp::Modifier::UNDEFINED);
    md.EnableAttr(Attribute::PUBLIC);
    EXPECT_EQ(ark::lsp::GetDeclModifier(Ptr<Decl>(&md)), ark::lsp::Modifier::PUBLIC);
    ClearModifiers(md);
    md.EnableAttr(Attribute::PROTECTED);
    EXPECT_EQ(ark::lsp::GetDeclModifier(Ptr<Decl>(&md)), ark::lsp::Modifier::PROTECTED);
    ClearModifiers(md);
    md.EnableAttr(Attribute::INTERNAL);
    EXPECT_EQ(ark::lsp::GetDeclModifier(Ptr<Decl>(&md)), ark::lsp::Modifier::INTERNAL);
    ClearModifiers(md);
    md.EnableAttr(Attribute::PRIVATE);
    EXPECT_EQ(ark::lsp::GetDeclModifier(Ptr<Decl>(&md)), ark::lsp::Modifier::PRIVATE);
    EXPECT_EQ(ark::lsp::GetImportSpecModifier(Ptr<ImportSpec>()), ark::lsp::Modifier::PRIVATE);
    checkImportMod(TokenKind::PRIVATE, ark::lsp::Modifier::PRIVATE);
}

template <typename T1>
static void ModifierHelpersPart2(T1 &checkImportMod)
{
    checkImportMod(TokenKind::INTERNAL, ark::lsp::Modifier::INTERNAL);
    checkImportMod(TokenKind::PROTECTED, ark::lsp::Modifier::PROTECTED);
    checkImportMod(TokenKind::PUBLIC, ark::lsp::Modifier::PUBLIC);
    checkImportMod(TokenKind::ILLEGAL, ark::lsp::Modifier::PRIVATE);
    ImportSpec noMod;
    EXPECT_EQ(ark::lsp::GetImportSpecModifier(Ptr<ImportSpec>(&noMod)), ark::lsp::Modifier::PRIVATE);
}

TEST_F(SymbolCollectorCoverageTest, ModifierHelpers)
{
    auto checkImportMod = [](TokenKind kind, ark::lsp::Modifier expected) {
        ImportSpec spec;
        spec.modifier = OwnedPtr<Cangjie::AST::Modifier>(new Cangjie::AST::Modifier(kind, Position{1, 1, 1}));
        Ptr<ImportSpec> specPtr(&spec);
        EXPECT_EQ(ark::lsp::GetImportSpecModifier(specPtr), expected);
    };
    ModifierHelpersPart1(checkImportMod);
    ModifierHelpersPart2(checkImportMod);
}

template <typename T1>
static void TypeMappingAndOverrideConditionPart1(T1 &parent)
{
    EXPECT_TRUE(GenerateTypeMapping(nullptr, {}).empty());
    Generic gen;
    gen.typeParameters.emplace_back(OwnedPtr<GenericParamDecl>(new GenericParamDecl()));
    std::vector<DataTy> noArgs;
    EXPECT_TRUE(GenerateTypeMapping(&gen, noArgs).empty());
    std::vector<DataTy> oneNullArg{DataTy{}};
    EXPECT_TRUE(GenerateTypeMapping(&gen, oneNullArg).empty());
    auto *gpd = gen.typeParameters[0].get().get();
    gpd->SetTy(ModalTy{DataTy{new GenericsTy("T", *gpd)}});
    std::vector<DataTy> primArgs{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}};
    auto mapping = GenerateTypeMapping(&gen, primArgs);
    EXPECT_EQ(mapping.size(), 1u);
    GenericParamDecl nonGenParam;
    nonGenParam.SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
    Generic gen2;
    gen2.typeParameters.emplace_back(OwnedPtr<GenericParamDecl>(new GenericParamDecl()));
    gen2.typeParameters[0]->SetTy(nonGenParam.GetTy());
    EXPECT_TRUE(GenerateTypeMapping(&gen2, primArgs).empty());
    FuncDecl child;
    SetIdentPos(parent, "foo");
    SetIdentPos(child, "foo");
    EXPECT_TRUE(IsFitBaseMemberOverriddenCondition(parent, child));
    child.identifier = "bar";
    EXPECT_FALSE(IsFitBaseMemberOverriddenCondition(parent, child));
    SetIdentPos(child, "foo");
    child.EnableAttr(Attribute::CONSTRUCTOR);
    EXPECT_FALSE(IsFitBaseMemberOverriddenCondition(parent, child));
    ClearModifiers(child);
    SetIdentPos(child, "foo");
    child.EnableAttr(Attribute::ENUM_CONSTRUCTOR);
    EXPECT_FALSE(IsFitBaseMemberOverriddenCondition(parent, child));
    ClearModifiers(child);
    SetIdentPos(child, "foo");
    parent.EnableAttr(Attribute::STATIC);
    EXPECT_FALSE(IsFitBaseMemberOverriddenCondition(parent, child));
    ClearModifiers(parent);
    SetIdentPos(parent, "foo");
    parent.EnableAttr(Attribute::GENERIC);
    EXPECT_FALSE(IsFitBaseMemberOverriddenCondition(parent, child));
    ClearModifiers(parent);
    SetIdentPos(parent, "foo");
}

template <typename T1>
static void TypeMappingAndOverrideConditionPart2(T1 &parent)
{
    VarDecl other;
    SetIdentPos(other, "foo");
    EXPECT_FALSE(IsFitBaseMemberOverriddenCondition(parent, other));
    std::unordered_map<std::string, std::string> aliasMap;
    std::vector<ImportContent> contents(SIZE_2);
    contents[0].kind = ImportKind::IMPORT_ALIAS;
    contents[0].identifier = "a";
    contents[0].aliasName = "b";
    contents[1].kind = ImportKind::IMPORT_SINGLE;
    contents[1].identifier = "c";
    GetAliasInImportMulti(aliasMap, contents);
    EXPECT_TRUE(aliasMap.empty());
}

TEST_F(SymbolCollectorCoverageTest, TypeMappingAndOverrideCondition)
{
    FuncDecl parent;
    TypeMappingAndOverrideConditionPart1(parent);
    TypeMappingAndOverrideConditionPart2(parent);
}

TEST_F(SymbolCollectorCoverageTest, PrimaryTypeAndDeclIds)
{
    auto sc = MakeSC();
    EXPECT_EQ(sc->GetPrimaryTypeSymbolId(DataTy{}), INVALID_SYMBOL_ID);
    auto *nonPrim = new InvalidTy();
    EXPECT_EQ(sc->GetPrimaryTypeSymbolId(DataTy{nonPrim}), INVALID_SYMBOL_ID);
    auto *prim = new PrimitiveTy(TypeKind::TYPE_INT32);
    auto id1 = sc->GetPrimaryTypeSymbolId(DataTy{prim});
    EXPECT_NE(id1, INVALID_SYMBOL_ID);
    EXPECT_EQ(sc->GetPrimaryTypeSymbolId(DataTy{prim}), id1);

    Decl exported;
    exported.exportId = "pkg$exported";
    auto eid = sc->GetDeclSymbolID(exported);
    EXPECT_NE(eid, INVALID_SYMBOL_ID);
    EXPECT_EQ(sc->GetDeclSymbolID(exported), eid);

    Decl noExport;
    EXPECT_EQ(sc->GetDeclSymbolID(noExport), INVALID_SYMBOL_ID);

    FuncParam fp;
    fp.identifier = "p";
    EXPECT_EQ(sc->GetDeclSymbolID(fp), INVALID_SYMBOL_ID);
    Decl outer;
    outer.exportId = "pkg$outer";
    fp.outerDecl = &outer;
    EXPECT_NE(sc->GetDeclSymbolID(fp), INVALID_SYMBOL_ID);

    FuncDecl local;
    SetIdentPos(local, "local");
    EXPECT_EQ(sc->GetDeclSymbolID(local), INVALID_SYMBOL_ID);
    local.outerDecl = &outer;
    EXPECT_NE(sc->GetDeclSymbolID(local), INVALID_SYMBOL_ID);
}

template <typename T1, typename T2, typename T3>
static void ScopeAndContextHelpersPart1(T1 &sc, T2 &f, T3 &node)
{
    EXPECT_EQ(sc->GetCurrentFuncDecl(), nullptr);
    SetIdentPos(f, "fn");
    sc->UpdateScope(f);
    ASSERT_EQ(sc->scopes.size(), 1u);
    EXPECT_EQ(sc->scopes.back().second, "fn.");
    Block b;
    sc->RestoreScope(b); // mismatch keeps scope
    EXPECT_EQ(sc->scopes.size(), 1u);
    sc->RestoreScope(f);
    EXPECT_TRUE(sc->scopes.empty());
    sc->RestoreScope(f); // empty no-op
    ExtendDecl ext;
    sc->UpdateScope(ext);
    ASSERT_EQ(sc->scopes.size(), 1u);
    EXPECT_EQ(sc->scopes.back().second, "extend.");
    sc->RestoreScope(ext);
    auto crossType = SymbolCollector::CrossRegisterType::GLOBAL_FUNC_REGISTER;
    sc->RestoreCrossScope(node); // empty no-op
    sc->UpdateCrossScope(node, crossType, "reg");
    ASSERT_EQ(sc->crossRegisterScopes.size(), 1u);
    Node other;
    sc->RestoreCrossScope(other); // mismatch keeps
    EXPECT_EQ(sc->crossRegisterScopes.size(), 1u);
    sc->RestoreCrossScope(node);
    EXPECT_TRUE(sc->crossRegisterScopes.empty());
    VarDecl vd;
    sc->UpdateScope(vd);
    sc->UpdateScope(f);
    sc->UpdateScope(vd);
    sc->declToSymIdMap[&f] = ID_4242;
    EXPECT_EQ(sc->GetContextID(), 4242u);
    sc->scopes.clear();
    sc->scopes.emplace_back(&node, "n.");
    EXPECT_EQ(sc->GetContextID(), INVALID_SYMBOL_ID);
    sc->scopes.clear();
    sc->scopes.emplace_back(nullptr, "null.");
    EXPECT_EQ(sc->GetCurrentFuncDecl(), nullptr);
    sc->scopes.clear();
    sc->scopes.emplace_back(&node, "node.");
}

template <typename T1, typename T2>
static void ScopeAndContextHelpersPart2(T1 &sc, T2 &f)
{
    EXPECT_EQ(sc->GetCurrentFuncDecl(), nullptr);
    sc->scopes.clear();
    sc->scopes.emplace_back(&f, "fn.");
    EXPECT_EQ(sc->GetCurrentFuncDecl(), &f);
    sc->scopes.clear();
    bool oldDeveco = ark::MessageHeaderEndOfLine::GetIsDeveco();
    ark::MessageHeaderEndOfLine::SetIsDeveco(false);
    EXPECT_FALSE(NeedToObtainCjdDeclPos(true));
    ark::MessageHeaderEndOfLine::SetIsDeveco(true);
    EXPECT_FALSE(NeedToObtainCjdDeclPos(true));
    ark::MessageHeaderEndOfLine::SetIsDeveco(oldDeveco);
}

TEST_F(SymbolCollectorCoverageTest, ScopeAndContextHelpers)
{
    auto sc = MakeSC();
    FuncDecl f;
    Node node;
    ScopeAndContextHelpersPart1(sc, f, node);
    ScopeAndContextHelpersPart2(sc, f);
}

template <typename T1, typename T2, typename T3, typename T4, typename T5>
static void RefAndPositionHelpersPart1(T1 &sc, T2 &target, T3 &file, T4 &loc, T5 &maMacro)
{
    SetIdentPos(target, "name");
    EXPECT_EQ(sc->GetRefIdentifier(target), "name");
    sc->aliasMap["name"] = "aliasName";
    EXPECT_EQ(sc->GetRefIdentifier(target), "aliasName");
    sc->aliasMap.clear();
    Decl ctor;
    SetIdentPos(ctor, "init");
    ctor.EnableAttr(Attribute::CONSTRUCTOR);
    Decl outer;
    SetIdentPos(outer, "Outer");
    ctor.outerDecl = &outer;
    EXPECT_EQ(sc->GetRefIdentifier(ctor), "Outer");
    MemberAccess ma;
    ma.curFile = nullptr;
    file.filePath = "D:/tmp/test.cj";
    ma.curFile = &file;
    ma.begin = Pos(LINE_2, COL_3);
    ma.field = SrcIdentifier("[]", Pos(LINE_2, COL_3), Pos(LINE_2, COL_5), false);
    Decl opTarget;
    opTarget.identifier = "[]";
    EXPECT_TRUE(sc->CalculateRefPosition(ma, opTarget, loc));
    EXPECT_EQ(loc.fileUri, file.filePath);
    Decl parenTarget;
    parenTarget.identifier = "()";
    EXPECT_TRUE(sc->CalculateRefPosition(ma, parenTarget, loc));
    ma.field = SrcIdentifier("name", Pos(LINE_2, COL_3), Pos(LINE_2, COL_7), false);
    EXPECT_TRUE(sc->CalculateRefPosition(ma, target, loc));
    MemberAccess maInvalid;
    maInvalid.curFile = &file;
    maInvalid.field = SrcIdentifier("x", INVALID_POSITION, INVALID_POSITION, false);
    EXPECT_FALSE(sc->CalculateRefPosition(maInvalid, target, loc));
    maMacro.curFile = &file;
    maMacro.begin = Pos(LINE_2, COL_3, FILE_ID_7);
    maMacro.field = SrcIdentifier("name", Pos(LINE_2, COL_3, 1), Pos(LINE_2, COL_7, 1), false);
    file.macroCallFilePath = "D:/tmp/macro.cj";
    EXPECT_TRUE(sc->CalculateRefPosition(maMacro, target, loc));
    EXPECT_EQ(loc.fileUri, file.macroCallFilePath);
}

template <typename T1, typename T2, typename T3, typename T4, typename T5, typename T6, typename T7, typename T8>
static void RefAndPositionHelpersPart2(T1 &sc, T2 &target, T3 &file, T4 &loc, T5 &maMacro, T6 &validTarget, T7 &rfile,
                                       T8 &localTarget)
{
    file.macroCallFilePath.clear();
    EXPECT_FALSE(sc->CalculateRefPosition(maMacro, target, loc));
    file.macroCallFilePath = "D:/tmp/macro.cj";
    RefExpr refExpr;
    refExpr.curFile = &file;
    refExpr.begin = Pos(LINE_2, COL_3);
    refExpr.ref.identifier = SrcIdentifier("name", Pos(LINE_2, COL_3), Pos(LINE_2, COL_7), false);
    EXPECT_TRUE(sc->CalculateRefPosition(refExpr, target, loc));
    EXPECT_EQ(loc.fileUri, file.filePath);
    MemberAccess base;
    base.curFile = &file;
    base.begin = Pos(LINE_2, COL_3);
    base.field = SrcIdentifier("name", Pos(LINE_2, COL_3), Pos(LINE_2, COL_7), false);
    EXPECT_TRUE(sc->CalculateRefPosition(base, target, loc));
    RefExpr r;
    SetIdentPos(validTarget, "name");
    validTarget.EnableAttr(Attribute::GLOBAL);
    rfile.filePath = "D:/tmp/test.cj";
    r.curFile = &rfile;
    EXPECT_FALSE(sc->ShouldSkipRef(r, &validTarget));
    r.EnableAttr(Attribute::IMPLICIT_ADD);
    EXPECT_TRUE(sc->ShouldSkipRef(r, &validTarget));
    r.DisableAttr(Attribute::IMPLICIT_ADD);
    RefExpr thisRef;
    thisRef.curFile = &rfile;
    thisRef.isThis = true;
    EXPECT_TRUE(sc->ShouldSkipRef(thisRef, &validTarget));
    EXPECT_TRUE(sc->ShouldSkipRef(r, nullptr));
    r.curFile = nullptr;
    EXPECT_TRUE(sc->ShouldSkipRef(r, &validTarget));
    r.curFile = &rfile;
    MemberAccess zeroField;
    zeroField.curFile = &rfile;
    zeroField.field = SrcIdentifier("x", Position{0, 0, 0}, Position{0, 0, 0}, false);
    EXPECT_TRUE(sc->ShouldSkipRef(zeroField, &validTarget));
    SetIdentPos(localTarget, "local");
    EXPECT_TRUE(sc->ShouldSkipRef(r, &localTarget));
    localTarget.EnableAttr(Attribute::GLOBAL);
    EXPECT_FALSE(sc->ShouldSkipRef(r, &localTarget));
}

template <typename T1, typename T2, typename T3>
static void RefAndPositionHelpersPart3(T1 &sc, T2 &target, T3 &rfile)
{
    Decl refTarget;
    SetIdentPos(refTarget, "target");
    refTarget.exportId = "pkg$target";
    refTarget.EnableAttr(Attribute::GLOBAL);
    RefExpr ref;
    ref.curFile = &rfile;
    ref.begin = Pos(LINE_2, COL_3);
    ref.ref.identifier = SrcIdentifier("target", Pos(LINE_2, COL_3), Pos(LINE_2, COL_9), false);
    ref.ref.target = &refTarget;
    sc->UpdateScope(refTarget);
    sc->CreateRef(ref, "");
    EXPECT_FALSE(sc->symbolRefMap.empty());
    sc->scopes.clear();
    Ref info;
    sc->AddRefToMap(refTarget, info);
    EXPECT_GE(sc->symbolRefMap[sc->GetDeclSymbolID(refTarget)].size(), 1u);
    RefExpr normalRef;
    EXPECT_FALSE(sc->ShouldSkipMacroRef(normalRef));
    auto *macro = new MacroExpandDecl();
    Decl macroTarget;
    macroTarget.identifier = "Entry";
    macro->invocation.target = &macroTarget;
    normalRef.curMacroCall = macro;
    EXPECT_TRUE(sc->ShouldSkipMacroRef(normalRef)); // no current func -> skip
    FuncDecl normalFunc;
    SetIdentPos(normalFunc, "userMethod");
    sc->UpdateScope(normalFunc);
    EXPECT_FALSE(sc->ShouldSkipMacroRef(normalRef));
    sc->scopes.clear();
    FuncDecl genFunc;
    SetIdentPos(genFunc, "get_value");
    sc->UpdateScope(genFunc);
    EXPECT_TRUE(sc->ShouldSkipMacroRef(normalRef));
    sc->scopes.clear();
    FuncDecl ctxFunc;
    SetIdentPos(ctxFunc, "userMethod2");
    ctxFunc.curMacroCall = new MacroExpandDecl();
    sc->UpdateScope(ctxFunc);
    EXPECT_FALSE(sc->ShouldSkipMacroRef(normalRef));
    sc->scopes.clear();
}

TEST_F(SymbolCollectorCoverageTest, RefAndPositionHelpers)
{
    auto sc = MakeSC();
    Decl target;
    File file;
    SymbolLocation loc;
    MemberAccess maMacro;
    Decl validTarget;
    File rfile;
    Decl localTarget;
    RefAndPositionHelpersPart1(sc, target, file, loc, maMacro);
    RefAndPositionHelpersPart2(sc, target, file, loc, maMacro, validTarget, rfile, localTarget);
    RefAndPositionHelpersPart3(sc, target, rfile);
}

template <typename T1>
static void CreateTypeRefAndCompletionItemPart1(T1 &sc)
{
    SymbolLocation loc;
    Ref refInfo;
    RefType plain;
    sc->CreateTypeRef(plain, "");
    Decl target;
    SetIdentPos(target, "T");
    plain.ref.target = &target;
    sc->CreateTypeRef(plain, ""); // target not GLOBAL
    target.EnableAttr(Attribute::GLOBAL);
    sc->CreateTypeRef(plain, ""); // type.curFile null
    File file;
    file.filePath = "D:/tmp/type.cj";
    plain.curFile = &file;
    plain.SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
    sc->CreateTypeRef(plain, "");
    EXPECT_FALSE(sc->symbolRefMap.empty());
    size_t before = sc->symbolRefMap.size();
    plain.EnableAttr(Attribute::COMPILER_ADD);
    sc->CreateTypeRef(plain, "");
    EXPECT_EQ(sc->symbolRefMap.size(), before);
    plain.DisableAttr(Attribute::COMPILER_ADD);
    QualifiedType zeroQt;
    zeroQt.curFile = &file;
    zeroQt.field = SrcIdentifier("x", Position{0, 0, 0}, Position{0, 0, 0}, false);
    zeroQt.target = &target;
    sc->CreateTypeRef(zeroQt, "");
    QualifiedType qt;
    qt.curFile = &file;
    qt.field = SrcIdentifier("field", Pos(1, COL_2), Pos(1, COL_7), false);
    qt.typePos = Pos(1, COL_2);
    qt.SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
    qt.target = &target;
    sc->CreateTypeRef(qt, "");
    qt.typePos = Position{0, 0, 0};
    sc->CreateTypeRef(qt, "");
    VarDecl vd;
    SetIdentPos(vd, "v");
    ark::lsp::Symbol sym;
    sym.id = 1;
    sc->CollectCompletionItem(vd, sym);
    EXPECT_FALSE(sym.completionItems.empty());
}

template <typename T1>
static void CreateTypeRefAndCompletionItemPart2(T1 &sc)
{
    FuncDecl fd;
    SetIdentPos(fd, "f");
    fd.funcBody = OwnedPtr<FuncBody>(new FuncBody());
    ark::lsp::Symbol sym2;
    fd.EnableAttr(Attribute::MACRO_FUNC);
    sc->CollectCompletionItem(fd, sym2);
    EXPECT_FALSE(sym2.completionItems.empty());
}

TEST_F(SymbolCollectorCoverageTest, CreateTypeRefAndCompletionItem)
{
    auto sc = MakeSC();
    CreateTypeRefAndCompletionItemPart1(sc);
    CreateTypeRefAndCompletionItemPart2(sc);
}

TEST_F(SymbolCollectorCoverageTest, CreateMacroRefBranches)
{
    auto sc = MakeSC();
    FuncDecl node;
    MacroInvocation inv;
    sc->CreateMacroRef(node, inv); // target null -> return

    Decl target;
    SetIdentPos(target, "macro");
    target.exportId = "pkg$macro";
    inv.target = &target;
    sc->CreateMacroRef(node, inv); // node.curFile null -> return

    File file;
    file.filePath = "D:/tmp/macro.cj";
    node.curFile = &file;
    inv.macroCallDiagInfo.identifier = "macro";
    inv.macroCallDiagInfo.identifierPos = Pos(LINE_3, 1);
    sc->CreateMacroRef(node, inv);
    EXPECT_FALSE(sc->symbolRefMap.empty());

    inv.fullNameDotPos.push_back(Pos(LINE_2, 1));
    sc->CreateMacroRef(node, inv);

    // invocation.decl non-macro branch.
    inv.decl = OwnedPtr<Decl>(new VarDecl());
    sc->CreateMacroRef(node, inv);
    // invocation.decl macro expand with no target recursion.
    auto *nestedNoTarget = new MacroExpandDecl();
    inv.decl = OwnedPtr<Decl>(nestedNoTarget);
    sc->CreateMacroRef(node, inv);

    // Symbol name check branch (non-Interop returns early, Interop continues).
    Cangjie::AST::Symbol symOther(0, "Other", node, 0, "");
    node.symbol = &symOther;
    sc->CreateMacroRef(node, inv);
    Cangjie::AST::Symbol symInterop(0, "Interop", node, 0, "");
    node.symbol = &symInterop;
    sc->CreateMacroRef(node, inv);

    // attrs Invisible branch.
    node.symbol = nullptr;
    Token invisibleToken(TokenKind::IDENTIFIER, "Invisible", Pos(1, 1), Pos(1, COL_10));
    inv.attrs.push_back(invisibleToken);
    sc->CreateMacroRef(node, inv);

    // attrs other value + decl null.
    inv.attrs.clear();
    inv.attrs.push_back(Token(TokenKind::IDENTIFIER, "OtherAttr", Pos(1, 1), Pos(1, COL_10)));
    inv.decl = OwnedPtr<Decl>();
    sc->CreateMacroRef(node, inv);
}

template <typename T1, typename T2, typename T3, typename T4>
static void CreateNamedArgAndResolvedFunctionRefsPart1(T1 &sc, T2 &call, T3 &ctor, T4 &outer)
{
    CallExpr ce;
    sc->CreateNamedArgRef(ce); // resolvedFunction null
    FuncDecl fd;
    ce.resolvedFunction = &fd;
    sc->CreateNamedArgRef(ce); // funcBody null
    fd.funcBody = OwnedPtr<FuncBody>(new FuncBody());
    sc->CreateNamedArgRef(ce); // paramLists empty
    auto *pl = new FuncParamList();
    auto *pUnnamed = new FuncParam();
    pUnnamed->isNamedParam = false;
    pl->params.emplace_back(OwnedPtr<FuncParam>(pUnnamed));
    auto *pNamed = new FuncParam();
    pNamed->isNamedParam = true;
    pNamed->identifier = "x";
    pNamed->exportId = "pkg$param";
    pl->params.emplace_back(OwnedPtr<FuncParam>(pNamed));
    fd.funcBody->paramLists.emplace_back(OwnedPtr<FuncParamList>(pl));
    sc->CreateNamedArgRef(ce); // ce.curFile null
    File file;
    file.filePath = "D:/tmp/named.cj";
    ce.curFile = &file;
    auto *argEmpty = new FuncArg();
    auto *argMissing = new FuncArg();
    argMissing->name = SrcIdentifier("missing", Pos(1, 1), Pos(1, COL_8), false);
    auto *argFound = new FuncArg();
    argFound->name = SrcIdentifier("x", Pos(LINE_2, 1), Pos(LINE_2, COL_2), false);
    ce.args.emplace_back(OwnedPtr<FuncArg>(argEmpty));
    ce.args.emplace_back(OwnedPtr<FuncArg>(argMissing));
    ce.args.emplace_back(OwnedPtr<FuncArg>(argFound));
    sc->CreateNamedArgRef(ce);
    EXPECT_FALSE(sc->symbolRefMap.empty());
    sc->CreateResolvedFunctionRef(call); // funcDecl null
    call.resolvedFunction = &ctor;
    sc->CreateResolvedFunctionRef(call); // outerDecl null
    SetIdentPos(outer, "C");
    outer.exportId = "pkg$C";
    ctor.outerDecl = &outer;
    sc->CreateResolvedFunctionRef(call); // curFile null
}

template <typename T1, typename T2, typename T3, typename T4>
static void CreateNamedArgAndResolvedFunctionRefsPart2(T1 &sc, T2 &call, T3 &ctor, T4 &outer)
{
    File cfile;
    cfile.filePath = "D:/tmp/ctor.cj";
    call.curFile = &cfile;
    call.begin = Pos(1, 1);
    sc->CreateResolvedFunctionRef(call); // neither CONSTRUCTOR nor PRIMARY_CONSTRUCTOR
    ctor.EnableAttr(Attribute::CONSTRUCTOR);
    sc->CreateResolvedFunctionRef(call); // outer not global/member
    outer.EnableAttr(Attribute::GLOBAL);
    sc->CreateResolvedFunctionRef(call); // creates ref
    call.begin = Pos(1, 1, FILE_ID_2);
    cfile.macroCallFilePath = "D:/tmp/macro.cj";
    sc->CreateResolvedFunctionRef(call); // macroCallFilePath branch
    cfile.filePath.clear();
    cfile.macroCallFilePath = "D:/tmp/macro.cj";
    sc->CreateResolvedFunctionRef(call);
    cfile.macroCallFilePath.clear();
    sc->CreateResolvedFunctionRef(call); // uri empty branch
    cfile.filePath = "D:/tmp/ctor.cj";
    outer.exportId.clear(); // invalid class id
    sc->CreateResolvedFunctionRef(call);
    ctor.DisableAttr(Attribute::CONSTRUCTOR);
    ctor.EnableAttr(Attribute::PRIMARY_CONSTRUCTOR);
    outer.exportId = "pkg$C";
    sc->CreateResolvedFunctionRef(call);
}

TEST_F(SymbolCollectorCoverageTest, CreateNamedArgAndResolvedFunctionRefs)
{
    auto sc = MakeSC();
    CallExpr call;
    FuncDecl ctor;
    Decl outer;
    CreateNamedArgAndResolvedFunctionRefsPart1(sc, call, ctor, outer);
    CreateNamedArgAndResolvedFunctionRefsPart2(sc, call, ctor, outer);
}

template <typename T1, typename T2, typename T3, typename T4, typename T5, typename T6>
static void CollectNamedParamsAndRelationsPart1(T1 &sc, T2 &nonFuncParent, T3 &member, T4 &parent, T5 &base, T6 &cls)
{
    sc->CollectNamedParam(&nonFuncParent, &member); // parent not func
    parent.funcBody = OwnedPtr<FuncBody>(new FuncBody());
    auto *parentPl = new FuncParamList();
    auto *p0 = new FuncParam();
    p0->isNamedParam = false;
    parentPl->params.emplace_back(OwnedPtr<FuncParam>(p0));
    auto *p1 = new FuncParam();
    p1->isNamedParam = true;
    p1->identifier = "x";
    parent.exportId = "pkg$parent";
    p1->outerDecl = &parent;
    parentPl->params.emplace_back(OwnedPtr<FuncParam>(p1));
    parent.funcBody->paramLists.emplace_back(OwnedPtr<FuncParamList>(parentPl));
    sc->CollectNamedParam(&parent, &nonFuncParent); // member not func
    member.funcBody = OwnedPtr<FuncBody>(new FuncBody());
    auto *memberPl = new FuncParamList();
    auto *m0 = new FuncParam();
    m0->isNamedParam = false;
    memberPl->params.emplace_back(OwnedPtr<FuncParam>(m0));
    auto *m1 = new FuncParam();
    m1->isNamedParam = true;
    m1->identifier = "x";
    member.exportId = "pkg$member";
    m1->outerDecl = &member;
    memberPl->params.emplace_back(OwnedPtr<FuncParam>(m1));
    auto *m2 = new FuncParam();
    m2->isNamedParam = true;
    m2->identifier = "y";
    m2->outerDecl = &member;
    memberPl->params.emplace_back(OwnedPtr<FuncParam>(m2));
    member.funcBody->paramLists.emplace_back(OwnedPtr<FuncParamList>(memberPl));
    sc->CollectNamedParam(&parent, &member);
    EXPECT_FALSE(sc->relations.empty());
    base.exportId = "pkg$base";
    base.body = OwnedPtr<ClassBody>(new ClassBody());
    cls.exportId = "pkg$cls";
}

template <typename T1, typename T2, typename T3>
static void CollectNamedParamsAndRelationsPart2(T1 &sc, T2 &base, T3 &cls)
{
    cls.body = OwnedPtr<ClassBody>(new ClassBody());
    auto *badInherit = new RefType();
    cls.inheritedTypes.emplace_back(OwnedPtr<Type>(badInherit));
    auto *baseRefTy = new RefType();
    baseRefTy->ref.target = &base;
    auto *baseClassTy = new ClassTy("Base", base, {});
    baseRefTy->SetTy(ModalTy{DataTy{baseClassTy}});
    cls.inheritedTypes.emplace_back(OwnedPtr<Type>(baseRefTy));
    auto *memberVar = new VarDecl();
    memberVar->exportId = "pkg$memberVar";
    memberVar->SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
    cls.body->decls.emplace_back(OwnedPtr<Decl>(memberVar));
    auto *memberFunc = new FuncDecl();
    memberFunc->exportId = "pkg$memberFunc";
    memberFunc->SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
    memberFunc->EnableAttr(Attribute::PUBLIC);
    cls.body->decls.emplace_back(OwnedPtr<Decl>(memberFunc));
    std::unordered_set<Ptr<InheritableDecl>> decls;
    decls.insert(Ptr<InheritableDecl>(&cls));
    sc->CollectRelations(decls);
    EXPECT_FALSE(sc->relations.empty());
    ExtendDecl ext;
    ext.exportId = "pkg$ext";
    ext.fullPackageName = "pkg";
    auto *extInherit = new RefType();
    extInherit->SetTy(ModalTy{DataTy{new ClassTy("Base", base, {})}});
    ext.inheritedTypes.emplace_back(OwnedPtr<Type>(extInherit));
    auto *extended = new RefType();
    extended->ref.target = &base;
    extended->SetTy(ModalTy{DataTy{new ClassTy("Base", base, {})}});
    ext.extendedType = OwnedPtr<Type>(extended);
    std::unordered_set<Ptr<InheritableDecl>> extDecls;
    extDecls.insert(Ptr<InheritableDecl>(&ext));
    sc->CollectRelations(extDecls);
}

TEST_F(SymbolCollectorCoverageTest, CollectNamedParamsAndRelations)
{
    auto sc = MakeSC();
    VarDecl nonFuncParent;
    FuncDecl member;
    FuncDecl parent;
    ClassDecl base;
    ClassDecl cls;
    CollectNamedParamsAndRelationsPart1(sc, nonFuncParent, member, parent, base, cls);
    CollectNamedParamsAndRelationsPart2(sc, base, cls);
}

TEST_F(SymbolCollectorCoverageTest, FindOverriddenMemberBranches)
{
    auto sc = MakeSC();
    ClassDecl id;
    id.body = OwnedPtr<ClassBody>(new ClassBody());

    auto *invalidMember = new VarDecl();
    id.body->decls.emplace_back(OwnedPtr<Decl>(invalidMember));

    auto *candidateProp = new PropDecl();
    candidateProp->identifier = "prop";
    auto *propTy = new PrimitiveTy(TypeKind::TYPE_INT32);
    candidateProp->SetTy(ModalTy{DataTy{propTy}});
    id.body->decls.emplace_back(OwnedPtr<Decl>(candidateProp));

    auto *validVar = new VarDecl();
    validVar->identifier = "v";
    validVar->SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
    id.body->decls.emplace_back(OwnedPtr<Decl>(validVar));

    PropDecl memberProp;
    memberProp.identifier = "prop";
    memberProp.SetTy(ModalTy{DataTy{propTy}});
    auto found = sc->FindOverriddenMember(memberProp, id, {}, [](const Decl &) { return true; });
    EXPECT_EQ(found.get(), static_cast<Decl *>(candidateProp));

    // satisfy false branch and non-FUNC/non-PROP member branch.
    auto notFound = sc->FindOverriddenMember(memberProp, id, {}, [](const Decl &) { return false; });
    EXPECT_EQ(notFound, nullptr);
    VarDecl memberVar;
    memberVar.identifier = "v";
    memberVar.SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
    auto foundVar = sc->FindOverriddenMember(memberVar, id, {}, [](const Decl &) { return true; });
    EXPECT_EQ(foundVar, nullptr);
}

TEST_F(SymbolCollectorCoverageTest, ReExportCompletionItem)
{
    auto sc = MakeSC();
    VarDecl vd;
    SetIdentPos(vd, "v");
    ark::lsp::ReExportSymbol sym;
    sym.id = ID_7;
    sym.name = "v";
    sc->CollectReExportCompletionItem(vd, sym);
    EXPECT_FALSE(sym.completionItems.empty());

    FuncDecl fd;
    SetIdentPos(fd, "f");
    fd.funcBody = OwnedPtr<FuncBody>(new FuncBody());
    fd.EnableAttr(Attribute::MACRO_FUNC);
    ark::lsp::ReExportSymbol sym2;
    sym2.id = ID_8;
    sym2.name = "f";
    sc->CollectReExportCompletionItem(fd, sym2);
    EXPECT_FALSE(sym2.completionItems.empty());
}

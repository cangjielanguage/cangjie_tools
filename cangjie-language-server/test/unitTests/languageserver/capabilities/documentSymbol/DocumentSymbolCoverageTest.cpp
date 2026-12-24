// Copyright (c) Huawei Technologies Co., Ltd. 2026. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <vector>

#include "cangjie/AST/Symbol.h"

#include "capabilities/documentSymbol/DocumentSymbolImpl.h"
#include "cangjie/Basic/DiagnosticEngine.h"

using namespace ark;
using namespace Cangjie;
using namespace Cangjie::AST;

namespace {
// Line/column/index literals used by the scenarios below (named for G.CNS.02).
constexpr int COL_3 = 3;
constexpr int COL_4 = 4;
constexpr int COL_5 = 5;
constexpr int COL_6 = 6;
constexpr int COL_8 = 8;
constexpr int COL_10 = 10;
constexpr int LINE_2 = 2;
constexpr int LINE_3 = 3;
constexpr int LINE_4 = 4;
} // namespace

namespace ark {
std::string GetDocumentSymbolDetail(Ptr<const Decl> decl);
void GetDocumentSymbolRange(const ArkAST &ast, const Decl &decl, const std::string &resultName, Range &range,
    Range &selectionRange);
std::string GetDocumentSymbolNameByFuncDecl(const FuncDecl &decl, bool isMain);
void GetDocumentSymbolName(std::string &identifierName, std::string &name, Ptr<Decl> decl);
DocumentSymbol GetDocumentSymbolByDecl(const ArkAST &ast, Ptr<Decl> decl);
DocumentSymbol GetDocumentSymbolByEnumDecl(const ArkAST &ast, Ptr<Decl> decl);
} // namespace ark

namespace {
constexpr unsigned int FILE_ID = 3;

Position Pos(int line, int col, unsigned int fileID = FILE_ID)
{
    return Position{fileID, line, col};
}

template <typename T> OwnedPtr<T> MakeNode()
{
    return OwnedPtr<T>(new T());
}

void SetName(Decl &decl, const std::string &name, int line = 1, int col = 1, unsigned int fileID = FILE_ID)
{
    auto begin = Pos(line, col, fileID);
    auto end = Pos(line, col + static_cast<int>(name.size()), fileID);
    decl.identifier = SrcIdentifier(name, begin, end, false);
    decl.identifier.SetPos(begin, end);
    decl.begin = begin;
    decl.end = end;
}

void SetGeneric(Decl &decl, const std::vector<std::string> &names)
{
    decl.generic = MakeNode<Generic>();
    for (const auto &name : names) {
        auto param = MakeNode<GenericParamDecl>();
        if (!name.empty()) {
            param->identifier = SrcIdentifier(name);
        }
        decl.generic->typeParameters.emplace_back(std::move(param));
    }
}

class DocumentSymbolCoverageTest : public testing::Test {
protected:
    DiagnosticEngine diag;
    ArkAST ast{{"test.cj", ""}, nullptr, diag, nullptr, nullptr};
};
} // namespace

TEST_F(DocumentSymbolCoverageTest, DetailKindsAttributesAndProps)
{
    auto classDecl = MakeNode<ClassDecl>();
    classDecl->body = MakeNode<ClassBody>();
    SetName(*classDecl, "C");
    classDecl->EnableAttr(Attribute::PUBLIC);
    EXPECT_EQ(GetDocumentSymbolDetail(classDecl.get()), "class, public");

    auto structDecl = MakeNode<StructDecl>();
    structDecl->body = MakeNode<StructBody>();
    EXPECT_EQ(GetDocumentSymbolDetail(structDecl.get()), "struct");

    auto extendDecl = MakeNode<ExtendDecl>();
    EXPECT_EQ(GetDocumentSymbolDetail(extendDecl.get()), "extend");

    auto aliasDecl = MakeNode<TypeAliasDecl>();
    EXPECT_EQ(GetDocumentSymbolDetail(aliasDecl.get()), "type alias");

    auto varDecl = MakeNode<VarDecl>();
    SetName(*varDecl, "v");
    varDecl->EnableAttr(Attribute::ENUM_CONSTRUCTOR);
    varDecl->EnableAttr(Attribute::PRIVATE);
    EXPECT_EQ(GetDocumentSymbolDetail(varDecl.get()), "private, constructor");
    auto plainPrivate = MakeNode<VarDecl>();
    SetName(*plainPrivate, "pv");
    plainPrivate->EnableAttr(Attribute::PRIVATE);
    EXPECT_EQ(GetDocumentSymbolDetail(plainPrivate.get()), "UnknownType, private");

    auto propDecl = MakeNode<PropDecl>();
    SetName(*propDecl, "p");
    propDecl->isVar = true;
    EXPECT_EQ(GetDocumentSymbolDetail(propDecl.get()), "getter and setter");
    propDecl->isVar = false;
    EXPECT_EQ(GetDocumentSymbolDetail(propDecl.get()), "only getter");
}

template <typename T1, typename T2>
static void GenericListAndNameByDeclKindsPart1(T1 &idName, T2 &name)
{
    auto classDecl = MakeNode<ClassDecl>();
    classDecl->body = MakeNode<ClassBody>();
    SetName(*classDecl, "Box");
    SetGeneric(*classDecl, {"A", "", "B"});
    GetDocumentSymbolName(idName, name, classDecl.get());
    EXPECT_EQ(idName, "Box");
    EXPECT_GE(name.find('<'), 0u);
    auto plain = MakeNode<ClassDecl>();
    plain->body = MakeNode<ClassBody>();
    SetName(*plain, "Plain");
    idName.clear();
    name.clear();
    GetDocumentSymbolName(idName, name, plain.get());
    EXPECT_EQ(name, "Plain");
    auto funcDecl = MakeNode<FuncDecl>();
    SetName(*funcDecl, "f");
    funcDecl->begin = Pos(LINE_2, 1);
    funcDecl->end = Pos(LINE_2, COL_4);
    std::string funcDetail = GetDocumentSymbolNameByFuncDecl(*funcDecl, false);
    EXPECT_EQ(funcDetail, "f");
    auto funcWithBody = MakeNode<FuncDecl>();
    SetName(*funcWithBody, "g");
    funcWithBody->funcBody = MakeNode<FuncBody>();
    funcWithBody->funcBody->retType = MakeNode<PrimitiveType>();
    static_cast<PrimitiveType &>(*funcWithBody->funcBody->retType).str = "UnknownType";
    PrimitiveTy intTy(TypeKind::TYPE_INT32);
    funcWithBody->funcBody->retType->SetTy(ModalTy{DataTy(&intTy)});
    std::string detailWithBody = GetDocumentSymbolNameByFuncDecl(*funcWithBody, false);
    EXPECT_EQ(detailWithBody, "g()");
    auto enumCtor = MakeNode<FuncDecl>();
    SetName(*enumCtor, "ctor");
    enumCtor->EnableAttr(Attribute::ENUM_CONSTRUCTOR);
    enumCtor->funcBody = MakeNode<FuncBody>();
    auto retType = MakeNode<PrimitiveType>();
    static_cast<PrimitiveType &>(*retType).str = "Int32";
    retType->SetTy(ModalTy{DataTy(&intTy)});
    enumCtor->funcBody->retType = std::move(retType);
    std::string enumDetail = GetDocumentSymbolNameByFuncDecl(*enumCtor, false);
    EXPECT_EQ(enumDetail, "ctor()");
}

template <typename T1, typename T2, typename T3>
static void GenericListAndNameByDeclKindsPart2(T1 &idName, T2 &name, T3 &mainDecl)
{
    SetName(*mainDecl, "main");
    idName.clear();
    name.clear();
    GetDocumentSymbolName(idName, name, mainDecl.get());
    EXPECT_EQ(name, "");
    auto desugar = MakeNode<FuncDecl>();
    SetName(*desugar, "main");
    desugar->funcBody = MakeNode<FuncBody>();
    mainDecl->desugarDecl = std::move(desugar);
    idName.clear();
    name.clear();
    GetDocumentSymbolName(idName, name, mainDecl.get());
    EXPECT_EQ(name, "main(): Int64");
    idName.clear();
    name.clear();
    GetDocumentSymbolName(idName, name, nullptr);
    EXPECT_EQ(name, "");
}

TEST_F(DocumentSymbolCoverageTest, GenericListAndNameByDeclKinds)
{
    std::string idName;
    std::string name;
    auto mainDecl = MakeNode<MainDecl>();
    GenericListAndNameByDeclKindsPart1(idName, name);
    GenericListAndNameByDeclKindsPart2(idName, name, mainDecl);
}

TEST_F(DocumentSymbolCoverageTest, ExtendDeclNameBranches)
{
    auto emptyExtend = MakeNode<ExtendDecl>();
    std::string idName;
    std::string name;
    GetDocumentSymbolName(idName, name, emptyExtend.get());
    EXPECT_EQ(idName, "");
    EXPECT_EQ(name, "");

    PrimitiveTy intTy(TypeKind::TYPE_INT32);
    auto primitiveExtend = MakeNode<ExtendDecl>();
    primitiveExtend->extendedType = MakeNode<PrimitiveType>();
    auto &prim = static_cast<PrimitiveType &>(*primitiveExtend->extendedType);
    prim.str = "Int32";
    prim.SetTy(ModalTy{DataTy(&intTy)});
    idName.clear();
    name.clear();
    GetDocumentSymbolName(idName, name, primitiveExtend.get());
    EXPECT_EQ(idName, "Int32");
    EXPECT_EQ(name, "Int32");

    auto parenExtend = MakeNode<ExtendDecl>();
    parenExtend->extendedType = MakeNode<ParenType>();
    PrimitiveTy customTy(TypeKind::TYPE_INT32);
    customTy.name = "Custom";
    parenExtend->extendedType->SetTy(ModalTy{DataTy(&customTy)});
    idName.clear();
    name.clear();
    GetDocumentSymbolName(idName, name, parenExtend.get());
    EXPECT_EQ(idName, "Custom");
    EXPECT_EQ(name, "Custom");
}

TEST_F(DocumentSymbolCoverageTest, RangeFallbackAndTypeAliasSelection)
{
    auto alias = MakeNode<TypeAliasDecl>();
    SetName(*alias, "Alias", LINE_3, COL_3);
    alias->identifier.SetPos(Pos(LINE_4, 1), Pos(LINE_4, COL_6));
    alias->begin = Pos(LINE_2, 1);
    alias->end = Pos(LINE_2, COL_8);
    auto symbol = GetDocumentSymbolByDecl(ast, alias.get());
    ASSERT_FALSE(symbol.name.empty());
    EXPECT_EQ(symbol.selectionRange.start.line, LINE_3);
    EXPECT_EQ(symbol.range.start.line, LINE_3);

    auto cls = MakeNode<ClassDecl>();
    cls->body = MakeNode<ClassBody>();
    SetName(*cls, "C", LINE_4, COL_4);
    cls->begin = Pos(LINE_2, 1);
    cls->end = Pos(LINE_2, COL_10);
    auto clsSymbol = GetDocumentSymbolByDecl(ast, cls.get());
    ASSERT_FALSE(clsSymbol.name.empty());
    EXPECT_EQ(clsSymbol.selectionRange.start.line, LINE_3);
}

TEST_F(DocumentSymbolCoverageTest, DeclRejectionsInvalidMembersAndEnumConstructors)
{
    EXPECT_EQ(GetDocumentSymbolByDecl(ast, nullptr).name, "");

    auto invalid = OwnedPtr<InvalidDecl>(new InvalidDecl(Pos(1, 1)));
    EXPECT_EQ(GetDocumentSymbolByDecl(ast, invalid.get()).name, "");

    auto macro = MakeNode<MacroExpandDecl>();
    auto hidden = MakeNode<ClassDecl>();
    hidden->body = MakeNode<ClassBody>();
    SetName(*hidden, "Hidden");
    hidden->curMacroCall = macro.get();
    hidden->isInMacroCall = false;
    EXPECT_EQ(GetDocumentSymbolByDecl(ast, hidden.get()).name, "");

    auto emptyName = MakeNode<ClassDecl>();
    emptyName->body = MakeNode<ClassBody>();
    EXPECT_EQ(GetDocumentSymbolByDecl(ast, emptyName.get()).name, "");

    auto invalidName = MakeNode<ClassDecl>();
    invalidName->body = MakeNode<ClassBody>();
    SetName(*invalidName, "<invalid identifier>");
    EXPECT_EQ(GetDocumentSymbolByDecl(ast, invalidName.get()).name, "");

    auto outer = MakeNode<ClassDecl>();
    outer->body = MakeNode<ClassBody>();
    SetName(*outer, "Outer");
    auto badChild = MakeNode<PrimaryCtorDecl>();
    outer->body->decls.emplace_back(std::move(badChild));
    auto goodChild = MakeNode<FuncDecl>();
    SetName(*goodChild, "method", LINE_2, COL_5);
    outer->body->decls.emplace_back(std::move(goodChild));
    auto outerSymbol = GetDocumentSymbolByDecl(ast, outer.get());
    ASSERT_EQ(outerSymbol.children.size(), 1u);
    EXPECT_EQ(outerSymbol.children[0].name, "method");

    auto enumDecl = MakeNode<EnumDecl>();
    SetName(*enumDecl, "Color");
    auto ctor = MakeNode<FuncDecl>();
    SetName(*ctor, "Red", LINE_2, COL_5);
    enumDecl->constructors.emplace_back(std::move(ctor));
    auto enumSymbol = GetDocumentSymbolByEnumDecl(ast, enumDecl.get());
    ASSERT_EQ(enumSymbol.children.size(), 1u);
    EXPECT_EQ(enumSymbol.children[0].name, "Red");

    auto notEnum = MakeNode<ClassDecl>();
    notEnum->body = MakeNode<ClassBody>();
    EXPECT_EQ(GetDocumentSymbolByEnumDecl(ast, notEnum.get()).name, "");

    auto macroEnum = MakeNode<EnumDecl>();
    SetName(*macroEnum, "MacroEnum");
    macroEnum->curMacroCall = macro.get();
    macroEnum->isInMacroCall = false;
    EXPECT_EQ(GetDocumentSymbolByEnumDecl(ast, macroEnum.get()).name, "");
}

template <typename T1, typename T2, typename T3>
static void FindDocumentSymbolsEdgesPart1(T1 &result, T2 &ast, T3 &diag)
{
    DocumentSymbolImpl::FindDocumentSymbols(ast, result);
    EXPECT_TRUE(result.empty());
    auto file = MakeNode<File>();
    ArkAST fileAst{{"test.cj", ""}, file.get(), diag, nullptr, nullptr};
    DocumentSymbolImpl::FindDocumentSymbols(fileAst, result);
    EXPECT_TRUE(result.empty());
    file->decls.emplace_back(nullptr);
    auto skippedKind = MakeNode<PrimaryCtorDecl>();
    file->decls.emplace_back(std::move(skippedKind));
    auto macroNoDecl = MakeNode<MacroExpandDecl>();
    file->decls.emplace_back(std::move(macroNoDecl));
    auto macroWithClass = MakeNode<MacroExpandDecl>();
    auto innerClass = MakeNode<ClassDecl>();
    innerClass->body = MakeNode<ClassBody>();
    SetName(*innerClass, "Generated");
    macroWithClass->invocation.decl = std::move(innerClass);
    auto macroRaw = macroWithClass.get();
    file->decls.emplace_back(std::move(macroWithClass));
    auto macroClassDecl = MakeNode<ClassDecl>();
    macroClassDecl->body = MakeNode<ClassBody>();
    SetName(*macroClassDecl, "ViaMacroCall");
    macroClassDecl->curMacroCall = macroRaw;
    macroClassDecl->isInMacroCall = false;
    file->decls.emplace_back(std::move(macroClassDecl));
    auto repeatedMacroClass = MakeNode<ClassDecl>();
    repeatedMacroClass->body = MakeNode<ClassBody>();
    SetName(*repeatedMacroClass, "Repeated");
    repeatedMacroClass->curMacroCall = macroRaw;
    repeatedMacroClass->isInMacroCall = false;
    file->decls.emplace_back(std::move(repeatedMacroClass));
    auto enumDecl = MakeNode<EnumDecl>();
    SetName(*enumDecl, "Mode");
    auto ctor = MakeNode<FuncDecl>();
    SetName(*ctor, "A", LINE_2, COL_5);
    enumDecl->constructors.emplace_back(std::move(ctor));
    file->decls.emplace_back(std::move(enumDecl));
    auto alias = MakeNode<TypeAliasDecl>();
    SetName(*alias, "Alias");
    file->decls.emplace_back(std::move(alias));
    result.clear();
    DocumentSymbolImpl::FindDocumentSymbols(fileAst, result);
}

template <typename T1>
static void FindDocumentSymbolsEdgesPart2(T1 &result)
{
    EXPECT_FALSE(result.empty());
    bool hasGenerated = false;
    bool hasMode = false;
    for (const auto &sym : result) {
        if (sym.name == "Generated") {
            hasGenerated = true;
        }
        if (sym.name == "Mode") {
            hasMode = true;
            ASSERT_EQ(sym.children.size(), 1u);
            EXPECT_EQ(sym.children[0].name, "A");
        }
    }
    EXPECT_TRUE(hasGenerated);
    EXPECT_TRUE(hasMode);
}

TEST_F(DocumentSymbolCoverageTest, FindDocumentSymbolsEdges)
{
    std::vector<DocumentSymbol> result;
    FindDocumentSymbolsEdgesPart1(result, ast, diag);
    FindDocumentSymbolsEdgesPart2(result);
}

// Copyright (c) Huawei Technologies Co., Ltd. 2026. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

// Coverage tests for UnusedSymbolDiag helpers. The implementation is included
// directly so that the static helpers can be exercised with synthetic AST nodes.

#include <gtest/gtest.h>
#include <string>
#include <unordered_set>
#include <vector>
#include "capabilities/diagnostic/UnusedSymbolDiag.cpp"

using namespace ark;
using namespace Cangjie;
using namespace Cangjie::AST;
using namespace ark::lsp;

namespace {
// Line/column/index literals used by the scenarios below (named for G.CNS.02).
constexpr int COL_3 = 3;
constexpr int COL_4 = 4;
constexpr int COL_5 = 5;
constexpr int COL_6 = 6;
constexpr int COL_8 = 8;
constexpr int COL_9 = 9;
constexpr int COL_10 = 10;
constexpr int COL_11 = 11;
constexpr int COL_20 = 20;
constexpr int COL_21 = 21;
constexpr int COL_22 = 22;
constexpr int COL_27 = 27;
constexpr int COL_28 = 28;
constexpr int COL_30 = 30;
constexpr int COL_32 = 32;
constexpr int COL_36 = 36;
constexpr int COL_100 = 100;
constexpr int LENGTH_2 = 2;
constexpr int LENGTH_3 = 3;
constexpr int LINE_2 = 2;
constexpr std::uint64_t ID_12 = 12;
constexpr std::uint64_t ID_13 = 13;
constexpr std::uint64_t ID_15 = 15;
} // namespace

namespace {
Position Pos(unsigned line, unsigned column, unsigned fileID = 1)
{
    return Position{static_cast<unsigned int>(fileID), static_cast<int>(line), static_cast<int>(column)};
}

void SetDeclPos(VarDecl &decl, const std::string &name, unsigned line = 1, unsigned column = 5,
    unsigned fileID = 1)
{
    decl.identifier = SrcIdentifier(name);
    decl.identifier.SetPos(Pos(line, column, fileID), Pos(line, column + static_cast<unsigned>(name.size()), fileID));
    decl.begin = Pos(line, column, fileID);
    decl.end = Pos(line, column + static_cast<unsigned>(name.size()), fileID);
}

void SetDeclPos(FuncParam &decl, const std::string &name, unsigned line = 1, unsigned column = 5,
    unsigned fileID = 1)
{
    decl.identifier = SrcIdentifier(name);
    decl.identifier.SetPos(Pos(line, column, fileID), Pos(line, column + static_cast<unsigned>(name.size()), fileID));
    decl.begin = Pos(line, column, fileID);
    decl.end = Pos(line, column + static_cast<unsigned>(name.size()), fileID);
}

void InitMacro(MacroExpandDecl &macro, const std::string &macroName)
{
    macro.invocation.macroCallDiagInfo.identifier = macroName;
}

void SetComponentMacro(Node &node, const std::string &macroName, bool inMacroCall = false)
{
    auto *macro = new MacroExpandDecl();
    macro->invocation.target = new Decl();
    macro->invocation.target->identifier = macroName;
    node.curMacroCall = macro;
    node.isInMacroCall = inMacroCall;
}

lsp::Symbol MakeSymbol(SymbolID id, const std::string &name, ASTKind kind, const std::string &file = "test.cj",
    unsigned line = 1, unsigned column = 1)
{
    lsp::Symbol symbol{};
    symbol.id = id;
    symbol.name = name;
    symbol.kind = kind;
    symbol.location = {Pos(line, column, 1), Pos(line, column + 1, 1), file};
    symbol.declaration = symbol.location;
    symbol.canonicalDeclaration = symbol.location;
    symbol.symInfo.kind = lsp::SymbolKind::FUNCTION;
    return symbol;
}

class UnusedSymbolDiagCoverageTest : public testing::Test {
};

TEST_F(UnusedSymbolDiagCoverageTest, MacroGeneratedFuncNamePatterns)
{
    EXPECT_TRUE(IsMacroGeneratedFuncName("init"));
    EXPECT_TRUE(IsMacroGeneratedFuncName("aboutToAppear"));
    EXPECT_TRUE(IsMacroGeneratedFuncName("aboutToDisappear"));
    EXPECT_TRUE(IsMacroGeneratedFuncName("updateWithValueParams"));
    EXPECT_TRUE(IsMacroGeneratedFuncName("get_value"));
    EXPECT_TRUE(IsMacroGeneratedFuncName("set_value"));
    EXPECT_TRUE(IsMacroGeneratedFuncName("__internal"));
    EXPECT_TRUE(IsMacroGeneratedFuncName("aboutToSomething"));
    EXPECT_TRUE(IsMacroGeneratedFuncName("purgeCache"));
    EXPECT_TRUE(IsMacroGeneratedFuncName("bb.1"));
    EXPECT_FALSE(IsMacroGeneratedFuncName("normal"));
    EXPECT_FALSE(IsMacroGeneratedFuncName("getter"));
    EXPECT_FALSE(IsMacroGeneratedFuncName("setter"));
    EXPECT_FALSE(IsMacroGeneratedFuncName(""));
}

TEST_F(UnusedSymbolDiagCoverageTest, TryAddMacroDeclSymbolBranches)
{
    std::unordered_set<SymbolID> result;
    TryAddMacroDeclSymbol(nullptr, ASTKind::CLASS_DECL, nullptr, result);
    EXPECT_TRUE(result.empty());

    MacroExpandDecl noInner;
    TryAddMacroDeclSymbol(&noInner, ASTKind::CLASS_DECL, nullptr, result);
    EXPECT_TRUE(result.empty());

    MacroExpandDecl otherMacro;
    InitMacro(otherMacro, "Other");
    otherMacro.invocation.decl = OwnedPtr<Decl>(new ClassDecl());
    ClassDecl otherDecl;
    otherDecl.exportId = "pkg.other";
    TryAddMacroDeclSymbol(&otherMacro, ASTKind::CLASS_DECL, &otherDecl, result);
    EXPECT_TRUE(result.empty());

    MacroExpandDecl entryMacro;
    InitMacro(entryMacro, "Entry");
    entryMacro.invocation.decl = OwnedPtr<Decl>(new ClassDecl());
    TryAddMacroDeclSymbol(&entryMacro, ASTKind::VAR_DECL, &otherDecl, result);
    EXPECT_TRUE(result.empty());

    TryAddMacroDeclSymbol(&entryMacro, ASTKind::CLASS_DECL, nullptr, result);
    EXPECT_TRUE(result.empty());

    ClassDecl classDecl;
    classDecl.exportId = "pkg.entry_class";
    TryAddMacroDeclSymbol(&entryMacro, ASTKind::CLASS_DECL, &classDecl, result);
    EXPECT_EQ(result.count(GetSymbolId(classDecl)), 1u);

    MacroExpandDecl testMacro;
    InitMacro(testMacro, "Test");
    testMacro.invocation.decl = OwnedPtr<Decl>(new StructDecl());
    StructDecl structDecl;
    structDecl.exportId = "pkg.test_struct";
    TryAddMacroDeclSymbol(&testMacro, ASTKind::STRUCT_DECL, &structDecl, result);
    EXPECT_EQ(result.count(GetSymbolId(structDecl)), 1u);

    MacroExpandDecl invalidId;
    InitMacro(invalidId, "Component");
    invalidId.invocation.decl = OwnedPtr<Decl>(new ClassDecl());
    ClassDecl noExportId;
    TryAddMacroDeclSymbol(&invalidId, ASTKind::CLASS_DECL, &noExportId, result);
    EXPECT_EQ(result.size(), 2u);
}

TEST_F(UnusedSymbolDiagCoverageTest, ShouldExcludeByTypeOrModifierBranches)
{
    lsp::Symbol symbol{};
    symbol.symInfo.kind = lsp::SymbolKind::FUNCTION;

    symbol.modifier = lsp::Modifier::PUBLIC;
    symbol.kind = ASTKind::CLASS_DECL;
    EXPECT_TRUE(ShouldExcludeByTypeOrModifier(symbol));
    symbol.kind = ASTKind::TYPE_ALIAS_DECL;
    EXPECT_FALSE(ShouldExcludeByTypeOrModifier(symbol));

    symbol.modifier = lsp::Modifier::PROTECTED;
    symbol.kind = ASTKind::FUNC_DECL;
    EXPECT_TRUE(ShouldExcludeByTypeOrModifier(symbol));

    symbol.modifier = lsp::Modifier::PRIVATE;
    symbol.symInfo.kind = lsp::SymbolKind::CONSTRUCTOR;
    EXPECT_TRUE(ShouldExcludeByTypeOrModifier(symbol));
    symbol.symInfo.kind = lsp::SymbolKind::DESTRUCTOR;
    EXPECT_TRUE(ShouldExcludeByTypeOrModifier(symbol));

    symbol.symInfo.kind = lsp::SymbolKind::FUNCTION;
    symbol.kind = ASTKind::MAIN_DECL;
    EXPECT_TRUE(ShouldExcludeByTypeOrModifier(symbol));
    symbol.kind = ASTKind::FUNC_DECL;
    symbol.name = "main";
    EXPECT_TRUE(ShouldExcludeByTypeOrModifier(symbol));

    symbol.name = "other";
    symbol.isMemberParam = true;
    EXPECT_TRUE(ShouldExcludeByTypeOrModifier(symbol));
    symbol.isMemberParam = false;
    symbol.isCjoSym = true;
    EXPECT_TRUE(ShouldExcludeByTypeOrModifier(symbol));
    symbol.isCjoSym = false;
    EXPECT_FALSE(ShouldExcludeByTypeOrModifier(symbol));
}

template <typename T1, typename T2, typename T3, typename T4>
static void CreateUnusedDiagAndKindDescriptionsPart1(T1 &index, const T2 &pkg, const T3 &file, T4 &id)
{
    SymbolLocation location;
    location.begin = Pos(LINE_2, COL_3);
    location.end = Pos(LINE_2, COL_8);
    location.fileUri = "test.cj";
    auto diag = UnusedSymbolDiag::CreateUnusedDiag("foo", location, "Function");
    EXPECT_EQ(diag.message, "Function 'foo' is declared but never used");
    EXPECT_EQ(diag.source, "Cangjie");
    EXPECT_EQ(diag.severity, static_cast<int>(DiagLSPSeverity::HINT));
    ASSERT_FALSE(diag.tags.empty());
    EXPECT_EQ(diag.tags[0], 1);
    ASSERT_TRUE(diag.diagFix.has_value());
    EXPECT_TRUE(diag.diagFix->removeUnusedSymbol);
    EXPECT_EQ(diag.range.start.line, 1u);
    EXPECT_EQ(diag.range.start.column, 2u);
auto addUnused = [&id, &file, &index, &pkg](ASTKind kind, const std::string &name) {
auto sym = MakeSymbol(id, name, kind, file, static_cast<unsigned>(id), 1);
        id++;
        sym.symInfo.kind = lsp::SymbolKind::VARIABLE;
        index.pkgSymsMap[pkg].push_back(sym);
    };
    addUnused(ASTKind::FUNC_DECL, "f");
    addUnused(ASTKind::VAR_DECL, "v");
    addUnused(ASTKind::LAMBDA_EXPR, "l");
    addUnused(ASTKind::CLASS_DECL, "C");
    addUnused(ASTKind::STRUCT_DECL, "S");
    addUnused(ASTKind::ENUM_DECL, "E");
    addUnused(ASTKind::INTERFACE_DECL, "I");
    addUnused(ASTKind::TYPE_ALIAS_DECL, "T");
}

template <typename T1, typename T2, typename T3>
static void CreateUnusedDiagAndKindDescriptionsPart2(T1 &index, const T2 &pkg, const T3 &file)
{
    auto diags = UnusedSymbolDiag::Analyze(index, pkg, file, nullptr);
    ASSERT_EQ(diags.size(), 8u);
    EXPECT_TRUE(std::any_of(diags.begin(), diags.end(), [](const DiagnosticToken &d) {
        return d.message == "Function 'f' is declared but never used";
    }));
    EXPECT_TRUE(std::any_of(diags.begin(), diags.end(), [](const DiagnosticToken &d) {
        return d.message == "Variable 'v' is declared but never used";
    }));
    EXPECT_TRUE(std::any_of(diags.begin(), diags.end(), [](const DiagnosticToken &d) {
        return d.message == "Lambda 'l' is declared but never used";
    }));
    EXPECT_TRUE(std::any_of(diags.begin(), diags.end(), [](const DiagnosticToken &d) {
        return d.message == "Class 'C' is declared but never used";
    }));
    EXPECT_TRUE(std::any_of(diags.begin(), diags.end(), [](const DiagnosticToken &d) {
        return d.message == "Struct 'S' is declared but never used";
    }));
    EXPECT_TRUE(std::any_of(diags.begin(), diags.end(), [](const DiagnosticToken &d) {
        return d.message == "Enum 'E' is declared but never used";
    }));
    EXPECT_TRUE(std::any_of(diags.begin(), diags.end(), [](const DiagnosticToken &d) {
        return d.message == "Interface 'I' is declared but never used";
    }));
    EXPECT_TRUE(std::any_of(diags.begin(), diags.end(), [](const DiagnosticToken &d) {
        return d.message == "Type alias 'T' is declared but never used";
    }));
}

TEST_F(UnusedSymbolDiagCoverageTest, CreateUnusedDiagAndKindDescriptions)
{
    MemIndex index;
    const std::string pkg = "pkg";
    const std::string file = "test.cj";
    SymbolID id = 10;
    CreateUnusedDiagAndKindDescriptionsPart1(index, pkg, file, id);
    CreateUnusedDiagAndKindDescriptionsPart2(index, pkg, file);
}

template <typename T1, typename T2, typename T3>
static void AnalyzeFilteringAndPackageMacroBranchesPart1(T1 &index, const T2 &pkg, const T3 &file)
{
    auto skippedKind = MakeSymbol(1, "param", ASTKind::FUNC_PARAM, file, 1, 1);
    skippedKind.symInfo.kind = lsp::SymbolKind::PARAMETER;
    index.pkgSymsMap[pkg].push_back(skippedKind);
    auto zeroLoc = MakeSymbol(2, "zero", ASTKind::VAR_DECL, file, 1, 2);
    zeroLoc.location = {Position{}, Position{}, file};
    index.pkgSymsMap[pkg].push_back(zeroLoc);
    auto invalid = MakeSymbol(INVALID_SYMBOL_ID, "invalid", ASTKind::VAR_DECL, file, 1, 3);
    index.pkgSymsMap[pkg].push_back(invalid);
    auto publicSym = MakeSymbol(3, "pub", ASTKind::VAR_DECL, file, 1, 4);
    publicSym.modifier = lsp::Modifier::PUBLIC;
    index.pkgSymsMap[pkg].push_back(publicSym);
    auto ctorSym = MakeSymbol(4, "ctor", ASTKind::VAR_DECL, file, 1, 5);
    ctorSym.symInfo.kind = lsp::SymbolKind::CONSTRUCTOR;
    index.pkgSymsMap[pkg].push_back(ctorSym);
    auto mainDecl = MakeSymbol(5, "main", ASTKind::MAIN_DECL, file, 1, 6);
    index.pkgSymsMap[pkg].push_back(mainDecl);
    auto mainFunc = MakeSymbol(6, "main", ASTKind::FUNC_DECL, file, 1, 7);
    index.pkgSymsMap[pkg].push_back(mainFunc);
    auto memberParam = MakeSymbol(7, "mp", ASTKind::VAR_DECL, file, 1, 8);
    memberParam.isMemberParam = true;
    index.pkgSymsMap[pkg].push_back(memberParam);
    auto cjoSym = MakeSymbol(8, "cjo", ASTKind::VAR_DECL, file, 1, 9);
    cjoSym.isCjoSym = true;
    index.pkgSymsMap[pkg].push_back(cjoSym);
    auto stateVar = MakeSymbol(9, "stateVarDecl_x", ASTKind::VAR_DECL, file, 1, 10);
    index.pkgSymsMap[pkg].push_back(stateVar);
    auto appVar = MakeSymbol(10, "A_P_x", ASTKind::VAR_DECL, file, 1, 11);
    index.pkgSymsMap[pkg].push_back(appVar);
    auto macroFunc = MakeSymbol(11, "get_value", ASTKind::FUNC_DECL, file, 1, 12);
    index.pkgSymsMap[pkg].push_back(macroFunc);
    auto overridden = MakeSymbol(12, "overridden", ASTKind::FUNC_DECL, file, 1, 13);
    index.pkgSymsMap[pkg].push_back(overridden);
    Relation rel{};
    rel.predicate = RelationKind::RIDDEND_BY;
    rel.object = ID_12;
    index.pkgRelationsMap[pkg].push_back(rel);
    auto referenced = MakeSymbol(13, "referenced", ASTKind::VAR_DECL, file, 1, 14);
    index.pkgSymsMap[pkg].push_back(referenced);
}

template <typename T1, typename T2, typename T3, typename T4, typename T5, typename T6, typename T7, typename T8,
typename T9, typename T10, typename T11>
static void AnalyzeFilteringAndPackageMacroBranchesPart2(T1 &index, const T2 &pkg, const T3 &file, T4 &ref,
                                                         T5 &package, T6 &fileNode, T7 &entryMacro, T8 &innerClass,
                                                         T9 &componentMacro, T10 &innerStruct, T11 &topDecl)
{
    ref.kind = RefKind::REFERENCE;
    index.pkgRefsMap[pkg][ID_13].push_back(ref);
    auto classWithCtor = MakeSymbol(14, "ClassWithCtor", ASTKind::CLASS_DECL, file, 1, 15);
    index.pkgSymsMap[pkg].push_back(classWithCtor);
    auto ctorChild = MakeSymbol(15, "ctorChild", ASTKind::VAR_DECL, file, 1, 16);
    ctorChild.symInfo.kind = lsp::SymbolKind::CONSTRUCTOR;
    index.pkgSymsMap[pkg].push_back(ctorChild);
    Relation contained{15, RelationKind::CONTAINED_BY, 14};
    index.pkgRelationsMap[pkg].push_back(contained);
    Ref ctorRef{};
    ctorRef.kind = RefKind::REFERENCE;
    index.pkgRefsMap[pkg][ID_15].push_back(ctorRef);
    package.fullPackageName = pkg;
    fileNode->filePath = file;
    fileNode->curPackage = &package;
    entryMacro->invocation.macroCallDiagInfo.identifier = "Entry";
    innerClass->exportId = "pkg.EntryClass";
    SymbolID entryId = GetSymbolId(*innerClass);
    entryMacro->invocation.decl = std::move(innerClass);
    fileNode->decls.push_back(std::move(entryMacro));
    componentMacro->invocation.macroCallDiagInfo.identifier = "Component";
    innerStruct->exportId = "pkg.ComponentStruct";
    SymbolID componentId = GetSymbolId(*innerStruct);
    componentMacro->invocation.decl = std::move(innerStruct);
    auto componentMacroPtr = componentMacro.get();
    fileNode->decls.push_back(std::move(componentMacro));
    topDecl->exportId = "pkg.TopEntry";
    topDecl->curMacroCall = componentMacroPtr;
    SymbolID topId = GetSymbolId(*topDecl);
    fileNode->decls.push_back(std::move(topDecl));
    fileNode->decls.push_back(OwnedPtr<Decl>(nullptr));
    package.files.push_back(std::move(fileNode));
    package.files.push_back(OwnedPtr<File>(nullptr));
    index.pkgSymsMap[pkg].push_back(MakeSymbol(entryId, "EntryClass", ASTKind::CLASS_DECL, file, 1, COL_20));
    index.pkgSymsMap[pkg].push_back(

        MakeSymbol(componentId, "ComponentStruct", ASTKind::STRUCT_DECL, file, 1, COL_21));
    index.pkgSymsMap[pkg].push_back(MakeSymbol(topId, "TopEntry", ASTKind::CLASS_DECL, file, 1, COL_22));
}

template <typename T1, typename T2, typename T3, typename T4>
static void AnalyzeFilteringAndPackageMacroBranchesPart3(T1 &index, const T2 &pkg, const T3 &file, T4 &package)
{
    auto diags = UnusedSymbolDiag::Analyze(index, pkg, file, &package);
    EXPECT_TRUE(diags.empty());
    auto noPackageDiags = UnusedSymbolDiag::Analyze(index, pkg, file, nullptr);
    EXPECT_EQ(noPackageDiags.size(), 3u);
}

TEST_F(UnusedSymbolDiagCoverageTest, AnalyzeFilteringAndPackageMacroBranches)
{
    MemIndex index;
    const std::string pkg = "pkg";
    const std::string file = "test.cj";
    Ref ref{};
    Package package;
    auto fileNode = OwnedPtr<File>(new File());
    auto entryMacro = OwnedPtr<MacroExpandDecl>(new MacroExpandDecl());
    auto innerClass = OwnedPtr<ClassDecl>(new ClassDecl());
    auto componentMacro = OwnedPtr<MacroExpandDecl>(new MacroExpandDecl());
    auto innerStruct = OwnedPtr<StructDecl>(new StructDecl());
    auto topDecl = OwnedPtr<ClassDecl>(new ClassDecl());
    AnalyzeFilteringAndPackageMacroBranchesPart1(index, pkg, file);
    AnalyzeFilteringAndPackageMacroBranchesPart2(index, pkg, file, ref, package, fileNode, entryMacro, innerClass,
                                                 componentMacro, innerStruct, topDecl);
    AnalyzeFilteringAndPackageMacroBranchesPart3(index, pkg, file, package);
}

static void FuncParamSkippingAndMacroChecksPart1()
{
    FuncParam named;
    named.isNamedParam = true;
    EXPECT_FALSE(ShouldSkipFuncParam(&named));
    FuncParam noOuter;
    EXPECT_FALSE(ShouldSkipFuncParam(&noOuter));
    FuncParam wrongOuter;
    VarDecl varOuter;
    wrongOuter.outerDecl = &varOuter;
    EXPECT_FALSE(ShouldSkipFuncParam(&wrongOuter));
    FuncParam redefParam;
    FuncDecl redefFunc;
    redefFunc.EnableAttr(Attribute::REDEF);
    redefParam.outerDecl = &redefFunc;
    EXPECT_TRUE(ShouldSkipFuncParam(&redefParam));
    FuncParam abstractParam;
    FuncDecl abstractFunc;
    abstractFunc.EnableAttr(Attribute::ABSTRACT);
    abstractParam.outerDecl = &abstractFunc;
    EXPECT_TRUE(ShouldSkipFuncParam(&abstractParam));
    FuncParam openParam;
    FuncDecl openFunc;
    openFunc.EnableAttr(Attribute::OPEN);
    openParam.outerDecl = &openFunc;
    EXPECT_TRUE(ShouldSkipFuncParam(&openParam));
    FuncParam enumParam;
    FuncDecl enumFunc;
    EnumDecl enumOuter;
    enumFunc.outerDecl = &enumOuter;
    enumParam.outerDecl = &enumFunc;
    EXPECT_TRUE(ShouldSkipFuncParam(&enumParam));
    FuncParam interfaceParam;
    FuncDecl interfaceFunc;
    InterfaceDecl interfaceOuter;
    interfaceFunc.outerDecl = &interfaceOuter;
    interfaceParam.outerDecl = &interfaceFunc;
    EXPECT_TRUE(ShouldSkipFuncParam(&interfaceParam));
    FuncParam normalParam;
    FuncDecl normalFunc;
    normalParam.outerDecl = &normalFunc;
    EXPECT_FALSE(ShouldSkipFuncParam(&normalParam));
    EXPECT_FALSE(IsInComponentMacro(nullptr));
}

template <typename T1, typename T2>
static void FuncParamSkippingAndMacroChecksPart2(T1 &node, T2 &regularParam)
{
    EXPECT_FALSE(IsInComponentMacro(&node));
    VarDecl inMacroNode;
    SetComponentMacro(inMacroNode, "Component");
    inMacroNode.isInMacroCall = true;
    EXPECT_FALSE(IsInComponentMacro(&inMacroNode));
    VarDecl componentNode;
    SetComponentMacro(componentNode, "Component");
    EXPECT_TRUE(IsInComponentMacro(&componentNode));
    VarDecl entryNode;
    SetComponentMacro(entryNode, "Entry");
    EXPECT_TRUE(IsInComponentMacro(&entryNode));
    VarDecl otherNode;
    SetComponentMacro(otherNode, "Other");
    EXPECT_FALSE(IsInComponentMacro(&otherNode));
    VarDecl noInvocationNode;
    MacroExpandExpr expandExpr;
    expandExpr.invocation.target = nullptr;
    noInvocationNode.curMacroCall = &expandExpr;
    EXPECT_FALSE(IsInComponentMacro(&noInvocationNode));
    VarDecl plainNode;
    VarDecl plainMacroNode;
    plainNode.curMacroCall = &plainMacroNode;
    EXPECT_FALSE(IsInComponentMacro(&plainNode));
    EXPECT_FALSE(IsComponentGeneratedParam(nullptr));
    FuncParam noMacroParam;
    EXPECT_FALSE(IsComponentGeneratedParam(&noMacroParam));
    FuncParam inMacroParam;
    SetComponentMacro(inMacroParam, "Component");
    inMacroParam.isInMacroCall = true;
    inMacroParam.identifier = "elmtId";
    EXPECT_FALSE(IsComponentGeneratedParam(&inMacroParam));
    FuncParam elmtIdParam;
    SetComponentMacro(elmtIdParam, "Component");
    elmtIdParam.identifier = "elmtId";
    EXPECT_TRUE(IsComponentGeneratedParam(&elmtIdParam));
    FuncParam renderParam;
    SetComponentMacro(renderParam, "Component");
    renderParam.identifier = "isInitialRender";
    EXPECT_TRUE(IsComponentGeneratedParam(&renderParam));
    SetComponentMacro(regularParam, "Component");
    regularParam.identifier = "regular";
}

template <typename T1>
static void FuncParamSkippingAndMacroChecksPart3(T1 &regularParam)
{
    EXPECT_FALSE(IsComponentGeneratedParam(&regularParam));
    EXPECT_FALSE(IsInMacroGeneratedFunc(nullptr));
    FuncParam noOuterFuncParam;
    EXPECT_FALSE(IsInMacroGeneratedFunc(&noOuterFuncParam));
    FuncParam badOuterParam;
    VarDecl badOuter;
    badOuterParam.outerDecl = &badOuter;
    EXPECT_FALSE(IsInMacroGeneratedFunc(&badOuterParam));
    FuncParam macroGeneratedParam;
    FuncDecl macroFunc;
    macroFunc.identifier = "get_value";
    macroGeneratedParam.outerDecl = &macroFunc;
    EXPECT_TRUE(IsInMacroGeneratedFunc(&macroGeneratedParam));
    FuncParam normalOuterParam;
    FuncDecl normalOuterFunc;
    normalOuterFunc.identifier = "normal";
    normalOuterParam.outerDecl = &normalOuterFunc;
    EXPECT_FALSE(IsInMacroGeneratedFunc(&normalOuterParam));
}

TEST_F(UnusedSymbolDiagCoverageTest, FuncParamSkippingAndMacroChecks)
{
    VarDecl node;
    FuncParam regularParam;
    FuncParamSkippingAndMacroChecksPart1();
    FuncParamSkippingAndMacroChecksPart2(node, regularParam);
    FuncParamSkippingAndMacroChecksPart3(regularParam);
}

template <typename T1, typename T2, typename T3, typename T4, typename T5, typename T6, typename T7, typename T8,
typename T9, typename T10, typename T11>
static void LocalDiagnosticHelpersPart1(T1 &usage, T2 &diagnostics, const T3 &file, T4 &localVar, T5 &globalVar,
                                        T6 &stateVar, T7 &componentVar, T8 &nonComponentVar, T9 &ownerParam,
                                        T10 &outerFunc, T11 &componentParam)
{
    SetDeclPos(localVar, "local");
    CheckUnusedVarDecl(&localVar, file, diagnostics, usage);
    ASSERT_EQ(diagnostics.size(), 1u);
    EXPECT_NE(diagnostics[0].message.find("Variable 'local'"), std::string::npos);
    usage.usedByPtr.insert(&localVar);
    CheckUnusedVarDecl(&localVar, file, diagnostics, usage);
    EXPECT_EQ(diagnostics.size(), 1u);
    SetDeclPos(globalVar, "global");
    globalVar.EnableAttr(Attribute::GLOBAL);
    CheckUnusedVarDecl(&globalVar, file, diagnostics, usage);
    EXPECT_EQ(diagnostics.size(), 1u);
    SetDeclPos(stateVar, "stateVarDecl_x");
    CheckUnusedVarDecl(&stateVar, file, diagnostics, usage);
    EXPECT_EQ(diagnostics.size(), 1u);
    SetDeclPos(componentVar, "componentVar");
    SetComponentMacro(componentVar, "Component");
    CheckUnusedVarDecl(&componentVar, file, diagnostics, usage);
    EXPECT_EQ(diagnostics.size(), 1u);
    SetDeclPos(nonComponentVar, "nonComponentVar");
    SetComponentMacro(nonComponentVar, "Other");
    CheckUnusedVarDecl(&nonComponentVar, file, diagnostics, usage);
    EXPECT_EQ(diagnostics.size(), 2u);
    diagnostics.clear();
    SetDeclPos(ownerParam, "p");
    outerFunc.ownerFunc = &outerFunc;
    ownerParam.outerDecl = &outerFunc;
    CheckUnusedFuncParam(&ownerParam, file, diagnostics, usage);
    EXPECT_TRUE(diagnostics.empty());
    SetDeclPos(componentParam, "elmtId");
    SetComponentMacro(componentParam, "Component");
    CheckUnusedFuncParam(&componentParam, file, diagnostics, usage);
}

template <typename T1, typename T2, typename T3, typename T4, typename T5, typename T6, typename T7, typename T8,
typename T9, typename T10, typename T11, typename T12, typename T13>
static void LocalDiagnosticHelpersPart2(T1 &usage, T2 &diagnostics, const T3 &file, T4 &componentMacroParam,
                                        T5 &getterFunc, T6 &usedParam, T7 &componentUserParam, T8 &userFunc,
                                        T9 &memberParam, T10 &macroGenParam, T11 &macroGenOuter, T12 &skippedParam,
                                        T13 &normalParam)
{
    EXPECT_TRUE(diagnostics.empty());
    SetDeclPos(componentMacroParam, "p");
    SetComponentMacro(componentMacroParam, "Component");
    getterFunc.identifier = "get_value";
    componentMacroParam.outerDecl = &getterFunc;
    CheckUnusedFuncParam(&componentMacroParam, file, diagnostics, usage);
    EXPECT_TRUE(diagnostics.empty());
    SetDeclPos(usedParam, "used");
    usage.usedByPtr.insert(&usedParam);
    CheckUnusedFuncParam(&usedParam, file, diagnostics, usage);
    EXPECT_TRUE(diagnostics.empty());
    SetDeclPos(componentUserParam, "userParam");
    SetComponentMacro(componentUserParam, "Component");
    userFunc.identifier = "name";
    componentUserParam.outerDecl = &userFunc;
    CheckUnusedFuncParam(&componentUserParam, file, diagnostics, usage);
    ASSERT_EQ(diagnostics.size(), 1u);
    EXPECT_NE(diagnostics[0].message.find("Parameter 'userParam'"), std::string::npos);
    diagnostics.clear();
    HandleMacroCallFuncParam(nullptr, file, diagnostics, usage);
    memberParam.isMemberParam = true;
    HandleMacroCallFuncParam(&memberParam, file, diagnostics, usage);
    SetDeclPos(macroGenParam, "m");
    macroGenOuter.identifier = "__generated";
    macroGenParam.outerDecl = &macroGenOuter;
    HandleMacroCallFuncParam(&macroGenParam, file, diagnostics, usage);
    skippedParam.isNamedParam = true;
    usage.usedByPtr.insert(&skippedParam);
    HandleMacroCallFuncParam(&skippedParam, file, diagnostics, usage);
    SetDeclPos(normalParam, "normalP");
    HandleMacroCallFuncParam(&normalParam, file, diagnostics, usage);
    ASSERT_EQ(diagnostics.size(), 1u);
}

template <typename T1, typename T2, typename T3>
static void LocalDiagnosticHelpersPart3(T1 &usage, T2 &diagnostics, const T3 &file)
{
    diagnostics.clear();
    HandleVarDecl(nullptr, file, diagnostics, usage);
    FuncDecl plainNonVar;
    HandleVarDecl(&plainNonVar, file, diagnostics, usage);
    FuncParam asVarParam;
    SetDeclPos(asVarParam, "fp");
    HandleVarDecl(&asVarParam, file, diagnostics, usage);
    VarDecl handledVar;
    SetDeclPos(handledVar, "handledVar");
    HandleVarDecl(&handledVar, file, diagnostics, usage);
    ASSERT_EQ(diagnostics.size(), 1u);
    diagnostics.clear();
    HandleFuncParam(nullptr, file, diagnostics, usage);
    FuncParam skippedByRule;
    FuncDecl abstractOuter;
    abstractOuter.EnableAttr(Attribute::ABSTRACT);
    skippedByRule.outerDecl = &abstractOuter;
    HandleFuncParam(&skippedByRule, file, diagnostics, usage);
    FuncParam handledParam;
    SetDeclPos(handledParam, "handledP");
    HandleFuncParam(&handledParam, file, diagnostics, usage);
    ASSERT_EQ(diagnostics.size(), 1u);
}

TEST_F(UnusedSymbolDiagCoverageTest, LocalDiagnosticHelpers)
{
    UsageSets usage;
    std::vector<DiagnosticToken> diagnostics;
    const std::string file = "test.cj";
    VarDecl localVar;
    VarDecl globalVar;
    VarDecl stateVar;
    VarDecl componentVar;
    VarDecl nonComponentVar;
    FuncParam ownerParam;
    FuncDecl outerFunc;
    FuncParam componentParam;
    FuncParam componentMacroParam;
    FuncDecl getterFunc;
    FuncParam usedParam;
    FuncParam componentUserParam;
    FuncDecl userFunc;
    FuncParam memberParam;
    FuncParam macroGenParam;
    FuncDecl macroGenOuter;
    FuncParam skippedParam;
    FuncParam normalParam;
    LocalDiagnosticHelpersPart1(usage, diagnostics, file, localVar, globalVar, stateVar, componentVar,
                                nonComponentVar, ownerParam, outerFunc, componentParam);
    LocalDiagnosticHelpersPart2(usage, diagnostics, file, componentMacroParam, getterFunc, usedParam,
                                componentUserParam, userFunc, memberParam, macroGenParam, macroGenOuter, skippedParam,
                                normalParam);
    LocalDiagnosticHelpersPart3(usage, diagnostics, file);
}

template <typename T1, typename T2, typename T3, typename T4, typename T5, typename T6, typename T7, typename T8,
typename T9, typename T10>
static void EnumVariantAndWalkerHelpersPart1(T1 &usage, T2 &diagnostics, const T3 &file, T4 &index, T5 &emptyIndex,
                                             T6 &externalVariant, T7 &nonEnum, T8 &enumDecl, T9 &macroCtor,
                                             T10 &goodCtor)
{
    VarDecl enumVariant;
    SetDeclPos(enumVariant, "Variant");
    enumVariant.exportId = "pkg.Variant";
    SymbolID variantId = GetSymbolId(enumVariant);
    Ref ref{};
    ref.kind = RefKind::REFERENCE;
    index.pkgRefsMap["pkg"][variantId].push_back(ref);
    CheckUnusedEnumVariantCommon(enumVariant, file, diagnostics, &index, usage);
    EXPECT_TRUE(diagnostics.empty());
    CheckUnusedEnumVariantCommon(enumVariant, file, diagnostics, &emptyIndex, usage);
    ASSERT_EQ(diagnostics.size(), 1u);
    SetDeclPos(externalVariant, "External");
    usage.usedByPtrExternal.insert(&externalVariant);
    CheckUnusedEnumVariantCommon(externalVariant, file, diagnostics, nullptr, usage);
    EXPECT_EQ(diagnostics.size(), 1u);
    VarDecl unusedVariant;
    SetDeclPos(unusedVariant, "Unused");
    CheckUnusedEnumVariantCommon(unusedVariant, file, diagnostics, nullptr, usage);
    ASSERT_EQ(diagnostics.size(), 2u);
    diagnostics.clear();
    HandleEnumDecl(&nonEnum, file, diagnostics, nullptr, usage);
    EXPECT_TRUE(diagnostics.empty());
    enumDecl.constructors.push_back(OwnedPtr<Decl>(new VarDecl()));
    enumDecl.constructors[0] = OwnedPtr<Decl>(nullptr);
    SetDeclPos(*macroCtor, "MacroCtor");
    macroCtor->isInMacroCall = true;
    enumDecl.constructors.push_back(std::move(macroCtor));
    SetDeclPos(*goodCtor, "GoodCtor");
    enumDecl.constructors.push_back(std::move(goodCtor));
    HandleEnumDecl(&enumDecl, file, diagnostics, nullptr, usage);
    ASSERT_EQ(diagnostics.size(), 1u);
    diagnostics.clear();
}

template <typename T1, typename T2, typename T3>
static void EnumVariantAndWalkerHelpersPart2(T1 &usage, T2 &diagnostics, const T3 &file)
{
    EXPECT_EQ(CollectUnusedLocalDiags(nullptr, file, diagnostics, nullptr, usage), VisitAction::WALK_CHILDREN);
    VarDecl implicitDecl;
    SetDeclPos(implicitDecl, "implicit");
    implicitDecl.EnableAttr(Attribute::IMPLICIT_ADD);
    EXPECT_EQ(CollectUnusedLocalDiags(&implicitDecl, file, diagnostics, nullptr, usage),
        VisitAction::WALK_CHILDREN);
    EXPECT_TRUE(diagnostics.empty());
    PrimaryCtorDecl primaryCtor;
    EXPECT_EQ(CollectUnusedLocalDiags(&primaryCtor, file, diagnostics, nullptr, usage),
        VisitAction::SKIP_CHILDREN);
    FuncParam macroParam;
    SetDeclPos(macroParam, "macroParam");
    macroParam.isInMacroCall = true;
    EXPECT_EQ(CollectUnusedLocalDiags(&macroParam, file, diagnostics, nullptr, usage),
        VisitAction::WALK_CHILDREN);
    ASSERT_EQ(diagnostics.size(), 1u);
    VarDecl walkedVar;
    SetDeclPos(walkedVar, "walkedVar");
    EXPECT_EQ(CollectUnusedLocalDiags(&walkedVar, file, diagnostics, nullptr, usage),
        VisitAction::WALK_CHILDREN);
    ASSERT_EQ(diagnostics.size(), 2u);
    EnumDecl walkedEnum;
    auto walkedEnumCtor = OwnedPtr<VarDecl>(new VarDecl());
    SetDeclPos(*walkedEnumCtor, "WalkedCtor");
    walkedEnum.constructors.push_back(std::move(walkedEnumCtor));
    EXPECT_EQ(CollectUnusedLocalDiags(&walkedEnum, file, diagnostics, nullptr, usage),
        VisitAction::WALK_CHILDREN);
    ASSERT_EQ(diagnostics.size(), 3u);
}

TEST_F(UnusedSymbolDiagCoverageTest, EnumVariantAndWalkerHelpers)
{
    UsageSets usage;
    std::vector<DiagnosticToken> diagnostics;
    const std::string file = "test.cj";
    MemIndex index;
    MemIndex emptyIndex;
    VarDecl externalVariant;
    VarDecl nonEnum;
    EnumDecl enumDecl;
    auto macroCtor = OwnedPtr<VarDecl>(new VarDecl());
    auto goodCtor = OwnedPtr<VarDecl>(new VarDecl());
    EnumVariantAndWalkerHelpersPart1(usage, diagnostics, file, index, emptyIndex, externalVariant, nonEnum, enumDecl,
                                     macroCtor, goodCtor);
    EnumVariantAndWalkerHelpersPart2(usage, diagnostics, file);
}

template <typename T1, typename T2>
static void UsageSetsAndPackageWalkPart1(T1 &package, T2 &file)
{
    UsageSets usage;
    VarDecl notParam;
    usage.RecordDefaultParamSource(notParam);
    EXPECT_FALSE(usage.IsUsed(notParam));
    EXPECT_FALSE(usage.IsUsedExternal(notParam));
    FuncParam param;
    FuncDecl outerFunc;
    param.outerDecl = &outerFunc;
    usage.RecordDefaultParamSource(param);
    EXPECT_FALSE(usage.IsUsed(param));
    outerFunc.ownerFunc = &outerFunc;
    usage.RecordDefaultParamSource(param);
    EXPECT_TRUE(usage.IsUsed(param));
    EXPECT_FALSE(usage.IsUsedExternal(param));
    usage.usedByPtrExternal.insert(&param);
    EXPECT_TRUE(usage.IsUsedExternal(param));
    file->filePath = "test.cj";
    file->curPackage = &package;
}

template <typename T1, typename T2>
static void UsageSetsAndPackageWalkPart2(T1 &package, T2 &file)
{
    auto filePtr = file.get();
    auto localVar = OwnedPtr<VarDecl>(new VarDecl());
    SetDeclPos(*localVar, "usedVar");
    file->decls.push_back(std::move(localVar));
    auto macroVar = OwnedPtr<VarDecl>(new VarDecl());
    SetDeclPos(*macroVar, "macroVar");
    file->decls.push_back(std::move(macroVar));
    auto unusedVar = OwnedPtr<VarDecl>(new VarDecl());
    SetDeclPos(*unusedVar, "unusedVar");
    file->decls.push_back(std::move(unusedVar));
    auto refExpr = OwnedPtr<RefExpr>(new RefExpr());
    refExpr->begin = Pos(1, COL_20);
    refExpr->end = Pos(1, COL_27);
    refExpr->SetTarget(filePtr->decls[0].get());
    refExpr->ref.target = filePtr->decls[0].get();
    file->trashBin.push_back(std::move(refExpr));
    auto macroRefExpr = OwnedPtr<RefExpr>(new RefExpr());
    macroRefExpr->begin = Pos(1, COL_28);
    macroRefExpr->end = Pos(1, COL_36);
    macroRefExpr->SetTarget(filePtr->decls[1].get());
    macroRefExpr->ref.target = filePtr->decls[1].get();
    file->originalMacroCallNodes.push_back(std::move(macroRefExpr));
    auto nullRef = OwnedPtr<RefExpr>(new RefExpr());
    nullRef->begin = Pos(1, COL_30);
    nullRef->end = Pos(1, COL_32);
    file->trashBin.push_back(std::move(nullRef));
    package.files.push_back(std::move(file));
    File standalone;
    EXPECT_TRUE(UnusedSymbolDiag::AnalyzeLocalSymbols(standalone, package, nullptr).empty());
    auto diagnostics = UnusedSymbolDiag::AnalyzeLocalSymbols(*filePtr, package, nullptr);
    EXPECT_TRUE(std::any_of(diagnostics.begin(), diagnostics.end(), [](const DiagnosticToken &diag) {
        return diag.message == "Variable 'unusedVar' is declared but never used";
    }));
    EXPECT_FALSE(std::any_of(diagnostics.begin(), diagnostics.end(), [](const DiagnosticToken &diag) {
        return diag.message == "Variable 'usedVar' is declared but never used";
    }));
    EXPECT_FALSE(std::any_of(diagnostics.begin(), diagnostics.end(), [](const DiagnosticToken &diag) {
        return diag.message == "Variable 'macroVar' is declared but never used";
    }));
}

TEST_F(UnusedSymbolDiagCoverageTest, UsageSetsAndPackageWalk)
{
    Package package("pkg");
    auto file = OwnedPtr<File>(new File());
    UsageSetsAndPackageWalkPart1(package, file);
    UsageSetsAndPackageWalkPart2(package, file);
}

// Shared setup for the raw-name-range scenarios: a package and file holding one raw (non-ASCII) variable.
struct RawNameRangeCtx {
    DiagnosticEngine diagEngine;
    TypeManager tm;
    GlobalOptions opts;
    ImportManager importManager;
    PackageInstance pkg;
    SourceManager sm;
    std::string path = "C:/temp/unused_helper.cj";
    std::string content = "let 中文 = 1";
    unsigned fileId = 0;
    File file;
    VarDecl *varPtr = nullptr;
    ArkAST ast;
    DiagnosticToken diagnostic;

    RawNameRangeCtx()
        : importManager(diagEngine, tm, opts), pkg(diagEngine, importManager),
          ast{{path, content}, nullptr, diagEngine, &pkg, &sm}
    {
        fileId = sm.GetFileId(path, content, 0, std::nullopt, false, true);
        EXPECT_NE(fileId, 0u);
        file.filePath = path;
        auto var = OwnedPtr<VarDecl>(new VarDecl());
        var->identifier = SrcIdentifier("不同", Pos(1, COL_5, fileId), Pos(1, COL_11, fileId), false);
        var->begin = Pos(1, COL_5, fileId);
        var->end = Pos(1, COL_8, fileId);
        varPtr = var.get().get();
        file.decls.push_back(std::move(var));
        ast.file = &file;
        ast.fileID = fileId;
        diagnostic.range.start = Pos(0, COL_4, fileId);
        diagnostic.range.end = Pos(0, COL_10, fileId);
        diagnostic.message = "Variable '不同' is declared but never used";
    }
};

TEST_F(UnusedSymbolDiagCoverageTest, RawNameRangeHelpers)
{
    RawNameRangeCtx ctx;
    // Basic matching paths.
    EXPECT_FALSE(MatchesUnusedVarOrRawDiagnostic(nullptr, ctx.diagnostic, ctx.ast));
    FuncDecl funcDecl;
    funcDecl.identifier = SrcIdentifier("func", Pos(1, COL_5, ctx.fileId), Pos(1, COL_9, ctx.fileId), false);
    EXPECT_FALSE(MatchesUnusedVarOrRawDiagnostic(&funcDecl, ctx.diagnostic, ctx.ast));
    funcDecl.identifier.SetRaw(true);
    EXPECT_FALSE(MatchesUnusedVarOrRawDiagnostic(&funcDecl, ctx.diagnostic, ctx.ast));
    ctx.varPtr->isInMacroCall = true;
    EXPECT_FALSE(MatchesUnusedVarOrRawDiagnostic(ctx.varPtr, ctx.diagnostic, ctx.ast));
    ctx.varPtr->isInMacroCall = false;
    MacroExpandDecl macroNode;
    ctx.varPtr->curMacroCall = &macroNode;
    EXPECT_FALSE(MatchesUnusedVarOrRawDiagnostic(ctx.varPtr, ctx.diagnostic, ctx.ast));
    ctx.varPtr->curMacroCall = nullptr;
    ctx.varPtr->identifier.SetPos(Pos(1, COL_5, ctx.fileId + 1), Pos(1, COL_11, ctx.fileId + 1));
    EXPECT_FALSE(MatchesUnusedVarOrRawDiagnostic(ctx.varPtr, ctx.diagnostic, ctx.ast));
    ctx.varPtr->identifier.SetPos(Pos(1, COL_5, ctx.fileId), Pos(1, COL_11, ctx.fileId));

    // Position / message mismatches.
    DiagnosticToken wrongPos = ctx.diagnostic;
    wrongPos.range.start = Pos(0, COL_5, ctx.fileId);
    EXPECT_FALSE(MatchesUnusedVarOrRawDiagnostic(ctx.varPtr, wrongPos, ctx.ast));
    wrongPos.range.start = Pos(0, COL_4, ctx.fileId);
    wrongPos.message = "Variable 'other' is declared but never used";
    EXPECT_FALSE(MatchesUnusedVarOrRawDiagnostic(ctx.varPtr, wrongPos, ctx.ast));
    EXPECT_TRUE(MatchesUnusedVarOrRawDiagnostic(ctx.varPtr, ctx.diagnostic, ctx.ast));

    // PositionUTF8ToIDE recursion conditions: global/member, FUNC_DECL, lambda.
    ctx.varPtr->EnableAttr(Attribute::GLOBAL);
    DiagnosticToken mismatch = ctx.diagnostic;
    mismatch.message = "Variable 'zzz' is declared but never used";
    EXPECT_FALSE(MatchesUnusedVarOrRawDiagnostic(ctx.varPtr, mismatch, ctx.ast));
    ctx.varPtr->DisableAttr(Attribute::GLOBAL);
}

TEST_F(UnusedSymbolDiagCoverageTest, RawNameRangeDeclKindMatching)
{
    RawNameRangeCtx ctx;
    FuncDecl topFunc;
    topFunc.identifier = SrcIdentifier("top", Pos(1, COL_5, ctx.fileId), Pos(1, COL_8, ctx.fileId), false);
    topFunc.begin = Pos(1, COL_5, ctx.fileId);
    topFunc.end = Pos(1, COL_8, ctx.fileId);
    DiagnosticToken funcDiag = ctx.diagnostic;
    funcDiag.message = "Function 'top' is declared but never used";
    MatchesUnusedVarOrRawDiagnostic(&topFunc, funcDiag, ctx.ast);
    funcDiag.message = "Function 'zzz' is declared but never used";
    EXPECT_FALSE(MatchesUnusedVarOrRawDiagnostic(&topFunc, funcDiag, ctx.ast));

    auto lambdaVar = OwnedPtr<VarDecl>(new VarDecl());
    lambdaVar->identifier = SrcIdentifier("lam", Pos(1, COL_5, ctx.fileId), Pos(1, COL_8, ctx.fileId), false);
    lambdaVar->begin = Pos(1, COL_5, ctx.fileId);
    lambdaVar->end = Pos(1, COL_8, ctx.fileId);
    lambdaVar->initializer = OwnedPtr<Expr>(new LambdaExpr());
    DiagnosticToken lambdaDiag = ctx.diagnostic;
    lambdaDiag.message = "Lambda 'lam' is declared but never used";
    EXPECT_TRUE(MatchesUnusedVarOrRawDiagnostic(lambdaVar.get().get(), lambdaDiag, ctx.ast));
    lambdaDiag.message = "Variable 'zzz' is declared but never used";
    EXPECT_FALSE(MatchesUnusedVarOrRawDiagnostic(lambdaVar.get().get(), lambdaDiag, ctx.ast));

    auto param = OwnedPtr<FuncParam>(new FuncParam());
    param->identifier = SrcIdentifier("p", Pos(1, COL_5, ctx.fileId), Pos(1, COL_6, ctx.fileId), false);
    param->identifier.SetRaw(true);
    param->begin = Pos(1, COL_5, ctx.fileId);
    param->end = Pos(1, COL_6, ctx.fileId);
    DiagnosticToken paramDiag = ctx.diagnostic;
    const auto paramPos = param->GetIdentifierPos();
    paramDiag.range.start = Pos(static_cast<unsigned>(paramPos.line - 1),
        static_cast<unsigned>(paramPos.column - 1), ctx.fileId);
    paramDiag.message = "Parameter 'p' is declared but never used";
    EXPECT_TRUE(MatchesUnusedVarOrRawDiagnostic(param.get().get(), paramDiag, ctx.ast));

    auto enumCtor = OwnedPtr<VarDecl>(new VarDecl());
    enumCtor->identifier = SrcIdentifier("ENUM", Pos(1, COL_5, ctx.fileId), Pos(1, COL_9, ctx.fileId), false);
    enumCtor->EnableAttr(Attribute::ENUM_CONSTRUCTOR);
    DiagnosticToken enumDiag = ctx.diagnostic;
    enumDiag.message = "Constructor 'ENUM' is declared but never used";
    EXPECT_TRUE(MatchesUnusedVarOrRawDiagnostic(enumCtor.get().get(), enumDiag, ctx.ast));
}

TEST_F(UnusedSymbolDiagCoverageTest, RawNameRangeLengthGuards)
{
    RawNameRangeCtx ctx;
    // GetUnusedVarOrRawNameLength guard branches.
    ctx.diagnostic.diagFix.reset();
    EXPECT_FALSE(GetUnusedVarOrRawNameLength(ctx.diagnostic, ctx.ast).has_value());
    ctx.diagnostic.diagFix = DiagFix{false, false};
    EXPECT_FALSE(GetUnusedVarOrRawNameLength(ctx.diagnostic, ctx.ast).has_value());
    ctx.diagnostic.diagFix->removeUnusedSymbol = true;
    SourceManager *savedSm = ctx.ast.sourceManager;
    ctx.ast.sourceManager = nullptr;
    EXPECT_FALSE(GetUnusedVarOrRawNameLength(ctx.diagnostic, ctx.ast).has_value());
    ctx.ast.sourceManager = savedSm;
    const File *savedFile = ctx.ast.file.get();
    ctx.ast.file = nullptr;
    EXPECT_FALSE(GetUnusedVarOrRawNameLength(ctx.diagnostic, ctx.ast).has_value());
    ctx.ast.file = savedFile;
    auto length = GetUnusedVarOrRawNameLength(ctx.diagnostic, ctx.ast);
    ASSERT_TRUE(length.has_value());
    EXPECT_EQ(*length, LENGTH_2);

    // Invalid identifier range branches inside the walker.
    ctx.varPtr->identifier.SetPos(Pos(0, COL_5, ctx.fileId), Pos(0, COL_11, ctx.fileId));
    EXPECT_FALSE(GetUnusedVarOrRawNameLength(ctx.diagnostic, ctx.ast).has_value());
    ctx.varPtr->identifier.SetPos(Pos(1, COL_5, ctx.fileId + 1), Pos(1, COL_11, ctx.fileId + 1));
    EXPECT_FALSE(GetUnusedVarOrRawNameLength(ctx.diagnostic, ctx.ast).has_value());
    ctx.varPtr->identifier.SetPos(Pos(1, COL_5, ctx.fileId), Pos(LINE_2, COL_11, ctx.fileId));
    EXPECT_FALSE(GetUnusedVarOrRawNameLength(ctx.diagnostic, ctx.ast).has_value());
    ctx.varPtr->identifier.SetPos(Pos(1, COL_5, ctx.fileId), Pos(1, COL_5, ctx.fileId));
    EXPECT_FALSE(GetUnusedVarOrRawNameLength(ctx.diagnostic, ctx.ast).has_value());

    // Source content mismatches.
    ctx.varPtr->identifier.SetPos(Pos(1, COL_5, ctx.fileId), Pos(1, COL_100, ctx.fileId));
    EXPECT_FALSE(GetUnusedVarOrRawNameLength(ctx.diagnostic, ctx.ast).has_value());
    ctx.varPtr->identifier.SetPos(Pos(1, COL_5, ctx.fileId), Pos(1, COL_11, ctx.fileId));
    ctx.varPtr->identifier = SrcIdentifier("中文", Pos(1, COL_5, ctx.fileId), Pos(1, COL_11, ctx.fileId), false);
    ctx.diagnostic.message = "Variable '中文' is declared but never used";
    EXPECT_FALSE(GetUnusedVarOrRawNameLength(ctx.diagnostic, ctx.ast).has_value());
    ctx.varPtr->identifier.SetRaw(true);
    auto rawLength = GetUnusedVarOrRawNameLength(ctx.diagnostic, ctx.ast);
    ASSERT_TRUE(rawLength.has_value());
    EXPECT_EQ(*rawLength, LENGTH_2);
    ctx.varPtr->identifier.SetRaw(false);
}

TEST_F(UnusedSymbolDiagCoverageTest, RawNameRangeAsciiPath)
{
    RawNameRangeCtx ctx;
    // the length helpers only run for the remove-unused-symbol fix
    ctx.diagnostic.diagFix = DiagFix{false, false};
    ctx.diagnostic.diagFix->removeUnusedSymbol = true;
    // ASCII success path.
    SourceManager asciiSm;
    const std::string asciiContent = "let abc = 1";
    const std::string asciiPath = "C:/temp/unused_ascii.cj";
    unsigned asciiId = asciiSm.GetFileId(asciiPath, asciiContent, 0, std::nullopt, false, true);
    File asciiFile;
    asciiFile.filePath = asciiPath;
    auto asciiVar = OwnedPtr<VarDecl>(new VarDecl());
    asciiVar->identifier = SrcIdentifier("xyz", Pos(1, COL_5, asciiId), Pos(1, COL_8, asciiId), false);
    asciiVar->begin = Pos(1, COL_5, asciiId);
    asciiVar->end = Pos(1, COL_8, asciiId);
    asciiFile.decls.push_back(std::move(asciiVar));
    ArkAST asciiAst{{asciiPath, asciiContent}, nullptr, ctx.diagEngine, &ctx.pkg, &asciiSm};
    asciiAst.file = &asciiFile;
    asciiAst.fileID = asciiId;
    DiagnosticToken asciiDiag = ctx.diagnostic;
    asciiDiag.range.start = Pos(0, COL_4, asciiId);
    asciiDiag.range.end = Pos(0, COL_8, asciiId);
    asciiDiag.message = "Variable 'xyz' is declared but never used";
    auto asciiLength = GetUnusedVarOrRawNameLength(asciiDiag, asciiAst);
    ASSERT_TRUE(asciiLength.has_value());
    EXPECT_EQ(*asciiLength, LENGTH_3);

    // UpdateUnusedVarOrRawNameRanges early returns.
    std::vector<DiagnosticToken> emptyDiags;
    UpdateUnusedVarOrRawNameRanges(emptyDiags, ctx.path);
    std::vector<DiagnosticToken> noAstDiags{asciiDiag};
    UpdateUnusedVarOrRawNameRanges(noAstDiags, "C:/temp/does_not_exist.cj");
}
} // namespace

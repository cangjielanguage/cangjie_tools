// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include <gtest/gtest.h>
#include <string>
#include "ItemResolverUtil.h"
#include "ItemResolverUtil.cpp"

using namespace ark;
using namespace Cangjie::AST;

namespace {
// Line/column/index literals used by the scenarios below (named for G.CNS.02).
constexpr int ITERATIONS_3 = 3;
constexpr int SIZE_5 = 5;
constexpr int VALUE_2 = 2;
constexpr int VALUE_3 = 3;
constexpr int VALUE_4 = 4;
constexpr int VALUE_6 = 6;
constexpr int VALUE_8 = 8;
} // namespace

// Test ResolveNameByNode function
TEST(ItemResolverUtilTest, ResolveNameByNode_MacroExpandDeclWithInvocation) {
    // Create MacroExpandDecl node with invocation declaration
    auto macroExpandDecl = OwnedPtr<MacroExpandDecl>(new MacroExpandDecl());
    auto invocationDecl = OwnedPtr<FuncDecl>(new FuncDecl());
    invocationDecl->identifier = "testFunction";
    macroExpandDecl->invocation.decl = std::move(invocationDecl);

    std::string result = ItemResolverUtil::ResolveNameByNode(*macroExpandDecl);
    EXPECT_EQ("testFunction", result);
}

TEST(ItemResolverUtilTest, ResolveNameByNode_MacroExpandDeclWithoutInvocation) {
    // Create MacroExpandDecl node without invocation declaration
    auto macroExpandDecl = OwnedPtr<MacroExpandDecl>(new MacroExpandDecl());
    macroExpandDecl->invocation.decl = nullptr;

    std::string result = ItemResolverUtil::ResolveNameByNode(*macroExpandDecl);
    EXPECT_EQ("", result);
}

TEST(ItemResolverUtilTest, ResolveNameByNode_DeclNode) {
    // Create Decl node
    auto decl = OwnedPtr<FuncDecl>(new FuncDecl());
    decl->identifier = "testFunction";

    std::string result = ItemResolverUtil::ResolveNameByNode(*decl);
    EXPECT_EQ("testFunction", result);
}

TEST(ItemResolverUtilTest, ResolveNameByNode_PackageNode) {
    // Create Package node
    auto package = OwnedPtr<Package>(new Package());
    package->fullPackageName = "test.package";

    std::string result = ItemResolverUtil::ResolveNameByNode(*package);
    EXPECT_EQ("test.package", result);
}

TEST(ItemResolverUtilTest, ResolveNameByNode_UnknownNode) {
    // Create unknown type node
    auto node = OwnedPtr<Node>(new Node());

    std::string result = ItemResolverUtil::ResolveNameByNode(*node);
    EXPECT_EQ("", result);
}

// Test ResolveKindByNode function
TEST(ItemResolverUtilTest, ResolveKindByNode_VarDecl) {
    // Create VarDecl node
    auto varDecl = OwnedPtr<VarDecl>(new VarDecl());

    CompletionItemKind result = ItemResolverUtil::ResolveKindByNode(*varDecl);
    EXPECT_EQ(CompletionItemKind::CIK_VARIABLE, result);
}

TEST(ItemResolverUtilTest, ResolveKindByNode_FuncDeclConstructor) {
    // Create constructor FuncDecl node
    auto funcDecl = OwnedPtr<FuncDecl>(new FuncDecl());
    funcDecl->EnableAttr(Attribute::CONSTRUCTOR);

    CompletionItemKind result = ItemResolverUtil::ResolveKindByNode(*funcDecl);
    EXPECT_EQ(CompletionItemKind::CIK_CONSTRUCTOR, result);
}

TEST(ItemResolverUtilTest, ResolveKindByNode_FuncDeclMethod) {
    // Create normal function FuncDecl node
    auto funcDecl = OwnedPtr<FuncDecl>(new FuncDecl());

    CompletionItemKind result = ItemResolverUtil::ResolveKindByNode(*funcDecl);
    EXPECT_EQ(CompletionItemKind::CIK_METHOD, result);
}

TEST(ItemResolverUtilTest, ResolveKindByNode_ClassDecl) {
    // Create ClassDecl node
    auto classDecl = OwnedPtr<ClassDecl>(new ClassDecl());

    CompletionItemKind result = ItemResolverUtil::ResolveKindByNode(*classDecl);
    EXPECT_EQ(CompletionItemKind::CIK_CLASS, result);
}

TEST(ItemResolverUtilTest, ResolveKindByNode_InterfaceDecl) {
    // Create InterfaceDecl node
    auto interfaceDecl = OwnedPtr<InterfaceDecl>(new InterfaceDecl());

    CompletionItemKind result = ItemResolverUtil::ResolveKindByNode(*interfaceDecl);
    EXPECT_EQ(CompletionItemKind::CIK_INTERFACE, result);
}

TEST(ItemResolverUtilTest, ResolveKindByNode_EnumDecl) {
    // Create EnumDecl node
    auto enumDecl = OwnedPtr<EnumDecl>(new EnumDecl());

    CompletionItemKind result = ItemResolverUtil::ResolveKindByNode(*enumDecl);
    EXPECT_EQ(CompletionItemKind::CIK_ENUM, result);
}

TEST(ItemResolverUtilTest, ResolveKindByNode_StructDecl) {
    // Create StructDecl node
    auto structDecl = OwnedPtr<StructDecl>(new StructDecl());

    CompletionItemKind result = ItemResolverUtil::ResolveKindByNode(*structDecl);
    EXPECT_EQ(CompletionItemKind::CIK_STRUCT, result);
}

TEST(ItemResolverUtilTest, ResolveKindByNode_TypeAliasDecl) {
    // Create TypeAliasDecl node
    auto typeAliasDecl = OwnedPtr<TypeAliasDecl>(new TypeAliasDecl());

    CompletionItemKind result = ItemResolverUtil::ResolveKindByNode(*typeAliasDecl);
    EXPECT_EQ(CompletionItemKind::CIK_CLASS, result);
}

TEST(ItemResolverUtilTest, ResolveKindByNode_MacroExpandDeclWithInvocation) {
    // Create MacroExpandDecl node with invocation declaration
    auto macroExpandDecl = OwnedPtr<MacroExpandDecl>(new MacroExpandDecl());
    auto invocationDecl = OwnedPtr<FuncDecl>(new FuncDecl());
    invocationDecl->identifier = "testFunction";
    macroExpandDecl->invocation.decl = std::move(invocationDecl);

    CompletionItemKind result = ItemResolverUtil::ResolveKindByNode(*macroExpandDecl);
    EXPECT_EQ(CompletionItemKind::CIK_METHOD, result);
}

TEST(ItemResolverUtilTest, ResolveKindByNode_MacroExpandDeclWithoutInvocation) {
    // Create MacroExpandDecl node without invocation declaration
    auto macroExpandDecl = OwnedPtr<MacroExpandDecl>(new MacroExpandDecl());
    macroExpandDecl->invocation.decl = nullptr;

    CompletionItemKind result = ItemResolverUtil::ResolveKindByNode(*macroExpandDecl);
    EXPECT_EQ(CompletionItemKind::CIK_MISSING, result);
}

// Test ResolveKindByASTKind function
TEST(ItemResolverUtilTest, ResolveKindByASTKind_VarDecl) {
    // Test VAR_DECL type
    ASTKind astKind = ASTKind::VAR_DECL;

    CompletionItemKind result = ItemResolverUtil::ResolveKindByASTKind(astKind);
    EXPECT_EQ(CompletionItemKind::CIK_VARIABLE, result);
}

TEST(ItemResolverUtilTest, ResolveKindByASTKind_FuncDecl) {
    // Test FUNC_DECL type
    ASTKind astKind = ASTKind::FUNC_DECL;

    CompletionItemKind result = ItemResolverUtil::ResolveKindByASTKind(astKind);
    EXPECT_EQ(CompletionItemKind::CIK_METHOD, result);
}

TEST(ItemResolverUtilTest, ResolveKindByASTKind_ClassDecl) {
    // Test CLASS_DECL type
    ASTKind astKind = ASTKind::CLASS_DECL;

    CompletionItemKind result = ItemResolverUtil::ResolveKindByASTKind(astKind);
    EXPECT_EQ(CompletionItemKind::CIK_CLASS, result);
}

TEST(ItemResolverUtilTest, ResolveKindByASTKind_InterfaceDecl) {
    // Test INTERFACE_DECL type
    ASTKind astKind = ASTKind::INTERFACE_DECL;

    CompletionItemKind result = ItemResolverUtil::ResolveKindByASTKind(astKind);
    EXPECT_EQ(CompletionItemKind::CIK_INTERFACE, result);
}

TEST(ItemResolverUtilTest, ResolveKindByASTKind_EnumDecl) {
    // Test ENUM_DECL type
    ASTKind astKind = ASTKind::ENUM_DECL;

    CompletionItemKind result = ItemResolverUtil::ResolveKindByASTKind(astKind);
    EXPECT_EQ(CompletionItemKind::CIK_ENUM, result);
}

TEST(ItemResolverUtilTest, ResolveKindByASTKind_StructDecl) {
    // Test STRUCT_DECL type
    ASTKind astKind = ASTKind::STRUCT_DECL;

    CompletionItemKind result = ItemResolverUtil::ResolveKindByASTKind(astKind);
    EXPECT_EQ(CompletionItemKind::CIK_STRUCT, result);
}

TEST(ItemResolverUtilTest, ResolveKindByASTKind_TypeAliasDecl) {
    // Test TYPE_ALIAS_DECL type
    ASTKind astKind = ASTKind::TYPE_ALIAS_DECL;

    CompletionItemKind result = ItemResolverUtil::ResolveKindByASTKind(astKind);
    EXPECT_EQ(CompletionItemKind::CIK_CLASS, result);
}

TEST(ItemResolverUtilTest, ResolveKindByASTKind_Unknown) {
    // Test unknown type
    ASTKind astKind = ASTKind::NODE;

    CompletionItemKind result = ItemResolverUtil::ResolveKindByASTKind(astKind);
    EXPECT_EQ(CompletionItemKind::CIK_MISSING, result);
}

// Test GetGenericParamByDecl function
TEST(ItemResolverUtilTest, GetGenericParamByDecl_NullGeneric) {
    // Test null Generic declaration
    Ptr<Generic> genericDecl = nullptr;

    std::string result = ItemResolverUtil::GetGenericParamByDecl(genericDecl);
    EXPECT_EQ("", result);
}

TEST(ItemResolverUtilTest, GetGenericParamByDecl_EmptyGeneric) {
    // Test empty Generic declaration (no type parameters)
    auto genericDecl = OwnedPtr<Generic>(new Generic());

    std::string result = ItemResolverUtil::GetGenericParamByDecl(genericDecl);
    EXPECT_EQ("<>", result);
}

TEST(ItemResolverUtilTest, GetGenericParamByDecl_SingleGenericParam) {
    // Test Generic declaration with single type parameter
    auto genericDecl = OwnedPtr<Generic>(new Generic());
    auto param = OwnedPtr<GenericParamDecl>(new GenericParamDecl());
    param->identifier = "T";
    genericDecl->typeParameters.emplace_back(std::move(param));

    std::string result = ItemResolverUtil::GetGenericParamByDecl(genericDecl);
    EXPECT_EQ("<T>", result);
}

TEST(ItemResolverUtilTest, GetGenericParamByDecl_MultipleGenericParams) {
    // Test Generic declaration with multiple type parameters
    auto genericDecl = OwnedPtr<Generic>(new Generic());
    auto param1 = OwnedPtr<GenericParamDecl>(new GenericParamDecl());
    param1->identifier = "T";
    auto param2 = OwnedPtr<GenericParamDecl>(new GenericParamDecl());
    param2->identifier = "U";
    genericDecl->typeParameters.emplace_back(std::move(param1));
    genericDecl->typeParameters.emplace_back(std::move(param2));

    std::string result = ItemResolverUtil::GetGenericParamByDecl(genericDecl);
    EXPECT_EQ("<T, U>", result);
}

// Test ResolveSignatureByNode function
TEST(ItemResolverUtilTest, ResolveSignatureByNode_VarDecl) {
    // Test signature resolution for VarDecl node
    auto varDecl = OwnedPtr<VarDecl>(new VarDecl());
    varDecl->identifier = "testVar";

    std::string result = ItemResolverUtil::ResolveSignatureByNode(*varDecl, nullptr);
    EXPECT_EQ("testVar", result);
}

TEST(ItemResolverUtilTest, ResolveSignatureByNode_FuncDecl) {
    // Test signature resolution for FuncDecl node
    auto funcDecl = OwnedPtr<FuncDecl>(new FuncDecl());
    funcDecl->identifier = "testFunction";

    std::string result = ItemResolverUtil::ResolveSignatureByNode(*funcDecl, nullptr);
    EXPECT_EQ("", result);
}

TEST(ItemResolverUtilTest, ResolveSignatureByNode_ClassDecl) {
    // Test signature resolution for ClassDecl node
    auto classDecl = OwnedPtr<ClassDecl>(new ClassDecl());
    classDecl->identifier = "TestClass";

    std::string result = ItemResolverUtil::ResolveSignatureByNode(*classDecl, nullptr);
    EXPECT_EQ("TestClass", result);
}

TEST(ItemResolverUtilTest, ResolveSignatureByNode_ClassDeclWithGeneric) {
    // Test signature resolution for ClassDecl node with generic parameters
    auto classDecl = OwnedPtr<ClassDecl>(new ClassDecl());
    classDecl->identifier = "TestClass";
    auto generic = OwnedPtr<Generic>(new Generic());
    auto param = OwnedPtr<GenericParamDecl>(new GenericParamDecl());
    param->identifier = "T";
    generic->typeParameters.emplace_back(std::move(param));
    classDecl->generic = std::move(generic);

    std::string result = ItemResolverUtil::ResolveSignatureByNode(*classDecl, nullptr);
    EXPECT_EQ("TestClass<T>", result);
}

// Test IsCustomAnnotation function
TEST(ItemResolverUtilTest, IsCustomAnnotation_NoOuterDecl) {
    // Test case where there is no outer declaration
    FuncDecl decl;

    bool result = ItemResolverUtil::IsCustomAnnotation(decl);
    EXPECT_FALSE(result);
}

TEST(ItemResolverUtilTest, IsCustomAnnotation_NoAnnotations) {
    // Test case where outer declaration has no annotations
    FuncDecl decl;
    auto outerDecl = OwnedPtr<FuncDecl>(new FuncDecl());
    decl.outerDecl = outerDecl.get();

    bool result = ItemResolverUtil::IsCustomAnnotation(decl);
    EXPECT_FALSE(result);
}

TEST(ItemResolverUtilTest, IsCustomAnnotation_WithCustomAnnotation) {
    // Test case with custom annotation
    FuncDecl decl;
    auto outerDecl = OwnedPtr<FuncDecl>(new FuncDecl());
    auto annotation = OwnedPtr<Annotation>(new Annotation("TestAnnotation", AnnotationKind::CUSTOM, Position{1, 1, 1}));
    outerDecl->annotations.emplace_back(std::move(annotation));
    decl.outerDecl = outerDecl.get();

    bool result = ItemResolverUtil::IsCustomAnnotation(decl);
    EXPECT_TRUE(result);
}

// Test ResolveNameByNode function - MacroExpandDecl path
TEST(ItemResolverUtilTest, ResolveNameByNode_MacroExpandDeclWithDecl) {
    // Create MacroExpandDecl node with valid declaration
    auto macroExpandDecl = OwnedPtr<MacroExpandDecl>(new MacroExpandDecl());
    auto innerDecl = OwnedPtr<VarDecl>(new VarDecl());
    innerDecl->identifier = "innerVar";
    macroExpandDecl->invocation.decl = std::move(innerDecl);

    std::string result = ItemResolverUtil::ResolveNameByNode(*macroExpandDecl);
    EXPECT_EQ("innerVar", result);
}

// Test ResolveKindByNode function - uncovered branches
TEST(ItemResolverUtilTest, ResolveKindByNode_MacroDecl) {
    // Create MacroDecl node
    auto macroDecl = OwnedPtr<MacroDecl>(new MacroDecl());

    CompletionItemKind result = ItemResolverUtil::ResolveKindByNode(*macroDecl);
    EXPECT_EQ(CompletionItemKind::CIK_METHOD, result);
}

TEST(ItemResolverUtilTest, ResolveKindByNode_GenericParamDecl) {
    // Create GenericParamDecl node
    auto genericParamDecl = OwnedPtr<GenericParamDecl>(new GenericParamDecl());

    CompletionItemKind result = ItemResolverUtil::ResolveKindByNode(*genericParamDecl);
    EXPECT_EQ(CompletionItemKind::CIK_VARIABLE, result);
}

TEST(ItemResolverUtilTest, ResolveKindByNode_PrimaryCtorDecl) {
    // Create PrimaryCtorDecl node
    auto primaryCtorDecl = OwnedPtr<PrimaryCtorDecl>(new PrimaryCtorDecl());

    CompletionItemKind result = ItemResolverUtil::ResolveKindByNode(*primaryCtorDecl);
    EXPECT_EQ(CompletionItemKind::CIK_METHOD, result);
}

TEST(ItemResolverUtilTest, ResolveKindByNode_VarWithPatternDecl) {
    // Create VarWithPatternDecl node
    auto varWithPatternDecl = OwnedPtr<VarWithPatternDecl>(new VarWithPatternDecl());

    CompletionItemKind result = ItemResolverUtil::ResolveKindByNode(*varWithPatternDecl);
    EXPECT_EQ(CompletionItemKind::CIK_VARIABLE, result);
}

// Test ResolveKindByASTKind function - uncovered branches
TEST(ItemResolverUtilTest, ResolveKindByASTKind_MacroDecl) {
    ASTKind astKind = ASTKind::MACRO_DECL;

    CompletionItemKind result = ItemResolverUtil::ResolveKindByASTKind(astKind);
    EXPECT_EQ(CompletionItemKind::CIK_METHOD, result);
}

TEST(ItemResolverUtilTest, ResolveKindByASTKind_GenericParamDecl) {
    ASTKind astKind = ASTKind::GENERIC_PARAM_DECL;

    CompletionItemKind result = ItemResolverUtil::ResolveKindByASTKind(astKind);
    EXPECT_EQ(CompletionItemKind::CIK_VARIABLE, result);
}

TEST(ItemResolverUtilTest, ResolveKindByASTKind_BuiltInDecl) {
    ASTKind astKind = ASTKind::BUILTIN_DECL;

    CompletionItemKind result = ItemResolverUtil::ResolveKindByASTKind(astKind);
    EXPECT_EQ(CompletionItemKind::CIK_CLASS, result);
}

TEST(ItemResolverUtilTest, ResolveKindByASTKind_PrimaryCtorDecl) {
    ASTKind astKind = ASTKind::PRIMARY_CTOR_DECL;

    CompletionItemKind result = ItemResolverUtil::ResolveKindByASTKind(astKind);
    EXPECT_EQ(CompletionItemKind::CIK_METHOD, result);
}

TEST(ItemResolverUtilTest, ResolveKindByASTKind_VarWithPatternDecl) {
    ASTKind astKind = ASTKind::VAR_WITH_PATTERN_DECL;

    CompletionItemKind result = ItemResolverUtil::ResolveKindByASTKind(astKind);
    EXPECT_EQ(CompletionItemKind::CIK_VARIABLE, result);
}

TEST(ItemResolverUtilTest, ResolveKindByASTKind_MacroExpandDecl) {
    ASTKind astKind = ASTKind::MACRO_EXPAND_DECL;

    CompletionItemKind result = ItemResolverUtil::ResolveKindByASTKind(astKind);
    EXPECT_EQ(CompletionItemKind::CIK_METHOD, result);
}

// Test ResolveSignatureByNode function - uncovered branches
TEST(ItemResolverUtilTest, ResolveSignatureByNode_MainDecl) {
    // Create MainDecl node
    auto mainDecl = OwnedPtr<MainDecl>(new MainDecl());
    mainDecl->identifier = "main";

    std::string result = ItemResolverUtil::ResolveSignatureByNode(*mainDecl, nullptr);
    EXPECT_EQ("main()", result);
}

TEST(ItemResolverUtilTest, ResolveSignatureByNode_Package) {
    // Create Package node
    auto package = OwnedPtr<Package>(new Package());
    package->fullPackageName = "test.package";

    std::string result = ItemResolverUtil::ResolveSignatureByNode(*package, nullptr);
    EXPECT_EQ("test.package", result);
}

TEST(ItemResolverUtilTest, ResolveSignatureByNode_TypeAliasDecl) {
    // Create TypeAliasDecl node
    auto typeAliasDecl = OwnedPtr<TypeAliasDecl>(new TypeAliasDecl());
    typeAliasDecl->identifier = "MyType";

    std::string result = ItemResolverUtil::ResolveSignatureByNode(*typeAliasDecl, nullptr);
    EXPECT_EQ("MyType", result);
}

TEST(ItemResolverUtilTest, ResolveSignatureByNode_TypeAliasDeclWithGeneric) {
    // Create TypeAliasDecl node with generic parameters
    auto typeAliasDecl = OwnedPtr<TypeAliasDecl>(new TypeAliasDecl());
    typeAliasDecl->identifier = "MyType";
    auto generic = OwnedPtr<Generic>(new Generic());
    auto param = OwnedPtr<GenericParamDecl>(new GenericParamDecl());
    param->identifier = "T";
    generic->typeParameters.emplace_back(std::move(param));
    typeAliasDecl->generic = std::move(generic);

    std::string result = ItemResolverUtil::ResolveSignatureByNode(*typeAliasDecl, nullptr);
    EXPECT_EQ("MyType<T>", result);
}

// Test ResolveInsertByNode function - basic coverage
TEST(ItemResolverUtilTest, ResolveInsertByNode_VarDecl) {
    // Create VarDecl node
    auto varDecl = OwnedPtr<VarDecl>(new VarDecl());
    varDecl->identifier = "testVar";

    std::string result = ItemResolverUtil::ResolveInsertByNode(*varDecl, nullptr);
    EXPECT_EQ("testVar", result);
}

TEST(ItemResolverUtilTest, ResolveInsertByNode_Package) {
    // Create Package node
    auto package = OwnedPtr<Package>(new Package());
    package->fullPackageName = "test.package";

    std::string result = ItemResolverUtil::ResolveInsertByNode(*package, nullptr);
    EXPECT_EQ("test.package", result);
}

TEST(ItemResolverUtilTest, IsCustomAnnotation_WithNullAnnotation) {
    // Test case with null annotation
    FuncDecl decl;
    auto outerDecl = OwnedPtr<FuncDecl>(new FuncDecl());
    outerDecl->annotations.emplace_back(nullptr);
    decl.outerDecl = outerDecl.get();

    bool result = ItemResolverUtil::IsCustomAnnotation(decl);
    EXPECT_FALSE(result);
}

// Test ResolveSourceByNode function
TEST(ItemResolverUtilTest, ResolveSourceByNode_NullDecl) {
    // Test with null declaration pointer
    Ptr<Decl> decl = nullptr;

    std::string result = ItemResolverUtil::ResolveSourceByNode(decl, "test/path");
    EXPECT_EQ("", result);
}

// Test FetchTypeString function - basic coverage
TEST(ItemResolverUtilTest, FetchTypeString_NullType) {
    // Test with null type
    Type type;
    type.SetTy(ModalTy{});

    std::string result = ItemResolverUtil::FetchTypeString(type);
    EXPECT_EQ("", result);
}

// Test AddGenericInsertByDecl function
TEST(ItemResolverUtilTest, AddGenericInsertByDecl_NullGeneric) {
    std::string detail = "test";
    int result = ItemResolverUtil::AddGenericInsertByDecl(detail, nullptr);
    EXPECT_EQ(0, result);
    EXPECT_EQ("test", detail);
}

TEST(ItemResolverUtilTest, AddGenericInsertByDecl_WithGeneric) {
    auto genericDecl = OwnedPtr<Generic>(new Generic());
    auto param = OwnedPtr<GenericParamDecl>(new GenericParamDecl());
    param->identifier = "T";
    genericDecl->typeParameters.emplace_back(std::move(param));

    std::string detail = "test";
    int result = ItemResolverUtil::AddGenericInsertByDecl(detail, genericDecl);
    EXPECT_EQ(VALUE_2, result); // Starts from 1, so with one parameter it becomes 2
    EXPECT_EQ("test<${1:T}>", detail);
}

// Test GetDeclByTy function
TEST(ItemResolverUtilTest, GetDeclByTy_NullTy) {
    Ty* ty = nullptr;
    Ptr<Decl> result = ItemResolverUtil::GetDeclByTy(ty);
    EXPECT_EQ(nullptr, result);
}

// Test ResolveDetailByNode for extend declarations.  Extend details are
// composed from the extended type, optional generic parameters and inherited
// interfaces, so keep the AST nodes minimal and position independent.
TEST(ItemResolverUtilTest, ResolveDetailByNode_ExtendDeclWithExtendedType)
{
    auto extendDecl = OwnedPtr<ExtendDecl>(new ExtendDecl());
    auto extendedType = OwnedPtr<RefType>(new RefType());
    extendedType->ref.identifier = *new SrcIdentifier("Widget");
    extendDecl->extendedType = std::move(extendedType);

    EXPECT_EQ("extend Widget", ItemResolverUtil::ResolveDetailByNode(*extendDecl));
}

TEST(ItemResolverUtilTest, ResolveDetailByNode_ExtendDeclWithGenericAndInheritedTypes)
{
    auto extendDecl = OwnedPtr<ExtendDecl>(new ExtendDecl());

    auto generic = OwnedPtr<Generic>(new Generic());
    auto genericParam = OwnedPtr<GenericParamDecl>(new GenericParamDecl());
    genericParam->identifier = "T";
    generic->typeParameters.emplace_back(std::move(genericParam));
    extendDecl->generic = std::move(generic);

    auto extendedType = OwnedPtr<RefType>(new RefType());
    extendedType->ref.identifier = *new SrcIdentifier("Box");
    extendDecl->extendedType = std::move(extendedType);

    File file;
    file.filePath = "test.cj";
    extendDecl->curFile = &file;
    auto inherited1 = OwnedPtr<RefType>(new RefType());
    inherited1->ref.identifier = *new SrcIdentifier("Printable");
    auto inherited2 = OwnedPtr<RefType>(new RefType());
    inherited2->ref.identifier = *new SrcIdentifier("Serializable");
    extendDecl->inheritedTypes.emplace_back(std::move(inherited1));
    extendDecl->inheritedTypes.emplace_back(std::move(inherited2));

    EXPECT_EQ("extend<T> Box <: Printable & Serializable",
              ItemResolverUtil::ResolveDetailByNode(*extendDecl));
}

TEST(ItemResolverUtilTest, ResolveDetailByNode_ExtendDeclSkipsNullInheritedType)
{
    auto extendDecl = OwnedPtr<ExtendDecl>(new ExtendDecl());
    File file;
    extendDecl->curFile = &file;
    extendDecl->inheritedTypes.emplace_back(nullptr);

    // A declaration with no extended type still reports the extend keyword;
    // null inherited entries are ignored by the resolver.
    EXPECT_EQ("extend <: ", ItemResolverUtil::ResolveDetailByNode(*extendDecl));
}

namespace {
struct UnknownTyForResolver : Ty {
    UnknownTyForResolver() : Ty(TypeKind::TYPE_INVALID) { name = "UnknownType"; }
    std::string String() const override { return "UnknownType"; }
};
OwnedPtr<Type> MakeRefType(const std::string &name)
{
    auto *t = new RefType();
    t->ref.identifier = SrcIdentifier(name);
    return OwnedPtr<Type>(t);
}
OwnedPtr<Type> MakePrimType(const std::string &str, TypeKind kind = TypeKind::TYPE_INT32)
{
    auto *t = new PrimitiveType();
    t->str = str;
    t->kind = kind;
    return OwnedPtr<Type>(t);
}
OwnedPtr<Type> MakeFuncTypeTree(std::vector<OwnedPtr<Type>> params, OwnedPtr<Type> ret)
{
    auto *ft = new FuncType();
    ft->paramTypes = std::move(params);
    ft->retType = std::move(ret);
    return OwnedPtr<Type>(ft);
}
void SetTyPtr(Node &node, Ty *ty)
{
    node.SetTy(ModalTy{DataTy{ty}});
}
}

template <typename T1>
static void ResolveTypeSignatureAllTypeKindsPart1(T1 &va)
{
    InvalidType invalid(Position{0, 1, 1});
    EXPECT_EQ(ItemResolverUtil::ResolveTypeSignature(invalid), "<invalid>");
    RefType emptyRef;
    emptyRef.ref.identifier = SrcIdentifier("Baz");
    EXPECT_EQ(ItemResolverUtil::ResolveTypeSignature(emptyRef), "Baz");
    RefType ref;
    ref.ref.identifier = SrcIdentifier("Foo");
    ref.typeArguments.emplace_back(MakeRefType("Bar"));
    ref.typeArguments.emplace_back(MakePrimType("Int32"));
    EXPECT_EQ(ItemResolverUtil::ResolveTypeSignature(ref), "Foo<Bar, Int32>");
    ThisType thisTy(Position{0, 1, 1});
    EXPECT_EQ(ItemResolverUtil::ResolveTypeSignature(thisTy), "This");
    PrimitiveType prim;
    prim.kind = TypeKind::TYPE_INT32;
    EXPECT_EQ(ItemResolverUtil::ResolveTypeSignature(prim), "Int32");
    prim.str = "CustomInt";
    EXPECT_EQ(ItemResolverUtil::ResolveTypeSignature(prim), "CustomInt");
    ParenType paren;
    paren.type = MakeRefType("A");
    EXPECT_EQ(ItemResolverUtil::ResolveTypeSignature(paren), "(A)");
    QualifiedType qt;
    qt.baseType = MakeRefType("pkg");
    qt.field = SrcIdentifier("T");
    EXPECT_EQ(ItemResolverUtil::ResolveTypeSignature(qt), "pkg.T");
    qt.typeArguments.emplace_back(MakeRefType("A"));
    qt.typeArguments.emplace_back(MakePrimType("Int32"));
    EXPECT_EQ(ItemResolverUtil::ResolveTypeSignature(qt), "pkg.T<A, Int32>");
    OptionType opt;
    opt.componentType = MakePrimType("Int32");
    opt.questNum = VALUE_2;
    EXPECT_EQ(ItemResolverUtil::ResolveTypeSignature(opt), "??Int32");
    opt.questNum = 0;
    opt.questVector = {Position{0, 1, 1}, Position{0, 1, 2}, Position{0, 1, 3}};
    EXPECT_EQ(ItemResolverUtil::ResolveTypeSignature(opt), "???Int32");
    ConstantType ct;
    EXPECT_EQ(ItemResolverUtil::ResolveTypeSignature(ct), "$?");
    ct.constantExpr = OwnedPtr<Expr>(new LitConstExpr(LitConstKind::INTEGER, "5"));
    EXPECT_EQ(ItemResolverUtil::ResolveTypeSignature(ct), "$5");
    va.typeArgument = MakeRefType("A");
    EXPECT_EQ(ItemResolverUtil::ResolveTypeSignature(va), "VArray<A>");
}

template <typename T1, typename T2>
static void ResolveTypeSignatureAllTypeKindsPart2(T1 &va, T2 &ct2)
{
    ct2->constantExpr = OwnedPtr<Expr>(new LitConstExpr(LitConstKind::INTEGER, "8"));
    va.constantType = OwnedPtr<Type>(ct2);
    EXPECT_EQ(ItemResolverUtil::ResolveTypeSignature(va), "VArray<A, $8>");
    FuncType ft;
    EXPECT_EQ(ItemResolverUtil::ResolveTypeSignature(ft), "()");
    ft.paramTypes.emplace_back(MakeRefType("A"));
    ft.paramTypes.emplace_back(MakePrimType("Int32"));
    EXPECT_EQ(ItemResolverUtil::ResolveTypeSignature(ft), "(A, Int32)");
    ft.retType = MakeRefType("B");
    EXPECT_EQ(ItemResolverUtil::ResolveTypeSignature(ft), "(A, Int32) -> B");
    TupleType tt;
    EXPECT_EQ(ItemResolverUtil::ResolveTypeSignature(tt), "()");
    tt.fieldTypes.emplace_back(MakeRefType("A"));
    tt.fieldTypes.emplace_back(MakePrimType("Int32"));
    EXPECT_EQ(ItemResolverUtil::ResolveTypeSignature(tt), "(A, Int32)");
    auto *plainType = new Type();
    EXPECT_EQ(ItemResolverUtil::ResolveTypeSignature(*plainType), "UnknownType");
    auto *primTy = new PrimitiveTy(TypeKind::TYPE_INT32);
    plainType->SetTy(ModalTy{DataTy{primTy}});
    EXPECT_EQ(ItemResolverUtil::ResolveTypeSignature(*plainType), "Int32");
    delete plainType;
}

TEST(ItemResolverUtilTest, ResolveTypeSignatureAllTypeKinds)
{
    VArrayType va;
    auto *ct2 = new ConstantType();
    ResolveTypeSignatureAllTypeKindsPart1(va);
    ResolveTypeSignatureAllTypeKindsPart2(va, ct2);
}

TEST(ItemResolverUtilTest, HelperFunctionsAndModifierBranches)
{
    EXPECT_FALSE(CheckSourceType(nullptr));
    auto *ref = new RefType();
    OwnedPtr<Type> refOwned(ref);
    EXPECT_FALSE(CheckSourceType(refOwned));
    auto *tuple = new TupleType();
    OwnedPtr<Type> tupleOwned(tuple);
    EXPECT_TRUE(CheckSourceType(tupleOwned));
    EXPECT_TRUE(StartsWith("Range<Int32>", "Range"));
    EXPECT_FALSE(StartsWith("Other", "Range"));
    EXPECT_EQ(EscapeSnippetText("a$b}c\\d"), "a\\$b\\}c\\\\d");

    std::string insert = "x";
    auto *ret = new PrimitiveType();
    ret->str = "Int32";
    OwnedPtr<Type> retOwned(ret);
    AppendLambdaReturnTypeInsert(insert, retOwned, VALUE_2, "", nullptr);
    EXPECT_EQ(insert, "x${2:Int32}");
    std::string unchanged = "y";
    AppendLambdaReturnTypeInsert(unchanged, nullptr, 1, "", nullptr);
    EXPECT_EQ(unchanged, "y");
    auto *emptyRet = new RefType();
    emptyRet->SetTy(ModalTy{nullptr});
    OwnedPtr<Type> emptyOwned(emptyRet);
    AppendLambdaReturnTypeInsert(unchanged, emptyOwned, 1, "", nullptr);
    EXPECT_EQ(unchanged, "y");

    VarDecl publicDecl;
    publicDecl.EnableAttr(Attribute::PUBLIC);
    publicDecl.EnableAttr(Attribute::SEALED);
    publicDecl.EnableAttr(Attribute::STATIC);
    publicDecl.EnableAttr(Attribute::UNSAFE);
    publicDecl.EnableAttr(Attribute::MUT);
    publicDecl.EnableAttr(Attribute::OPEN);
    EXPECT_EQ(GetModifierByNode(publicDecl), "public sealed static unsafe mut open ");

    VarDecl privateDecl;
    privateDecl.EnableAttr(Attribute::PRIVATE);
    privateDecl.EnableAttr(Attribute::ABSTRACT);
    EXPECT_EQ(GetModifierByNode(privateDecl), "private abstract ");
    VarDecl internalDecl;
    internalDecl.EnableAttr(Attribute::INTERNAL);
    EXPECT_EQ(GetModifierByNode(internalDecl), "internal ");
    VarDecl protectedDecl;
    protectedDecl.EnableAttr(Attribute::PROTECTED);
    EXPECT_EQ(GetModifierByNode(protectedDecl), "protected ");
    VarDecl plainDecl;
    EXPECT_EQ(GetModifierByNode(plainDecl), "");
}

template <typename T1, typename T2>
static void TypeDetailAliasAndFormattingBranchesPart1(T1 &rangeRef, T2 &rangeDetail)
{
    TupleType tuple;
    tuple.fieldTypes.emplace_back(MakeRefType("A"));
    tuple.fieldTypes.emplace_back(MakePrimType("Int32"));
    tuple.aliasTy = new PrimitiveTy(TypeKind::TYPE_INT32);
    std::string detail;
    ItemResolverUtil::DealTypeDetail(detail, Ptr<Type>(&tuple), "", nullptr);
    EXPECT_EQ(detail, "(A, Int32)");
    FuncType func;
    auto *paramPrim = new PrimitiveTy(TypeKind::TYPE_INT32);
    paramPrim->name = "Int32";
    auto *retPrim = new PrimitiveTy(TypeKind::TYPE_UNIT);
    retPrim->name = "Unit";
    func.aliasTy = new FuncTy({ModalTy{DataTy{paramPrim}}}, ModalTy{DataTy{retPrim}});
    std::string funcDetail;
    ItemResolverUtil::DealTypeDetail(funcDetail, Ptr<Type>(&func), "", nullptr);
    EXPECT_EQ(funcDetail, "(Int32, Unit)->Unit");
    RefType varrayRef;
    varrayRef.ref.identifier = SrcIdentifier("VArray");
    varrayRef.aliasTy = new PrimitiveTy(TypeKind::TYPE_INT32);
    SetTyPtr(varrayRef, new VArrayTy(new PrimitiveTy(TypeKind::TYPE_INT32), SIZE_5));
    varrayRef.typeArguments.emplace_back(MakeRefType("A"));
    std::string varrayDetail;
    ItemResolverUtil::DealTypeDetail(varrayDetail, Ptr<Type>(&varrayRef), "", nullptr);
    EXPECT_EQ(varrayDetail, "VArray<A, $5>");
    RefType rawVarray;
    rawVarray.ref.identifier = SrcIdentifier("Raw");
    rawVarray.aliasTy = new PrimitiveTy(TypeKind::TYPE_INT32);
    SetTyPtr(rawVarray, new VArrayTy(new PrimitiveTy(TypeKind::TYPE_INT32), SIZE_5));
    std::string rawDetail;
    ItemResolverUtil::DealTypeDetail(rawDetail, Ptr<Type>(&rawVarray), "", nullptr);
    EXPECT_EQ(rawDetail, "Raw");
    PrimitiveType prim;
    prim.str = "Int32";
    prim.aliasTy = new PrimitiveTy(TypeKind::TYPE_INT32);
    std::string primDetail;
    ItemResolverUtil::DealTypeDetail(primDetail, Ptr<Type>(&prim), "", nullptr);
    EXPECT_EQ(primDetail, "Int32");
    rangeRef.ref.identifier = SrcIdentifier("Range");
    rangeRef.typeArguments.emplace_back(MakeRefType("Int32"));
    ItemResolverUtil::DealTypeDetail(rangeDetail, Ptr<Type>(&rangeRef), "", nullptr);
}

template <typename T1>
static void TypeDetailAliasAndFormattingBranchesPart2(T1 &rangeDetail)
{
    EXPECT_EQ(rangeDetail, "Range<Int32>");
    RefType rangeNoArgs;
    rangeNoArgs.ref.identifier = SrcIdentifier("Range");
    std::string rangeNoArgsDetail;
    ItemResolverUtil::DealTypeDetail(rangeNoArgsDetail, Ptr<Type>(&rangeNoArgs), "", nullptr);
    EXPECT_EQ(rangeNoArgsDetail, "Range");
    RefType rangeNonRefArg;
    rangeNonRefArg.ref.identifier = SrcIdentifier("Range");
    rangeNonRefArg.typeArguments.emplace_back(MakePrimType("Int32"));
    std::string rangeNonRefDetail;
    ItemResolverUtil::DealTypeDetail(rangeNonRefDetail, Ptr<Type>(&rangeNonRefArg), "", nullptr);
    EXPECT_EQ(rangeNonRefDetail, "Range<Int32>");
    auto *plainUnknown = new Type();
    plainUnknown->SetTy(ModalTy{DataTy{new UnknownTyForResolver()}});
    std::string unknownDetail;
    ItemResolverUtil::DealTypeDetail(unknownDetail, Ptr<Type>(plainUnknown), "", nullptr);
    EXPECT_EQ(unknownDetail, "UnknownType");
    delete plainUnknown;
    TupleType plainTuple;
    plainTuple.fieldTypes.emplace_back(MakeRefType("A"));
    plainTuple.fieldTypes.emplace_back(MakePrimType("Int32"));
    std::string tupleDetail;
    ItemResolverUtil::DealTypeDetail(tupleDetail, Ptr<Type>(&plainTuple), "", nullptr);
    EXPECT_EQ(tupleDetail, "(A, Int32)");
}

TEST(ItemResolverUtilTest, TypeDetailAliasAndFormattingBranches)
{
    RefType rangeRef;
    std::string rangeDetail;
    TypeDetailAliasAndFormattingBranchesPart1(rangeRef, rangeDetail);
    TypeDetailAliasAndFormattingBranchesPart2(rangeDetail);
}

template <typename T1, typename T2>
static void VarDeclDetailAndInitializerBranchesPart1(T1 &aliased, T2 &aliasType)
{
    VarDecl enumCtor;
    enumCtor.identifier = SrcIdentifier("E");
    enumCtor.EnableAttr(Attribute::ENUM_CONSTRUCTOR);
    EXPECT_EQ(ItemResolverUtil::ResolveDetailByNode(enumCtor), "E");
    EnumDecl outer;
    outer.identifier = SrcIdentifier("Outer");
    auto *gen = new Generic();
    auto *gp = new GenericParamDecl();
    gp->identifier = SrcIdentifier("T");
    gen->typeParameters.emplace_back(OwnedPtr<GenericParamDecl>(gp));
    outer.generic = OwnedPtr<Generic>(gen);
    VarDecl enumCtor2;
    enumCtor2.identifier = SrcIdentifier("E");
    enumCtor2.EnableAttr(Attribute::ENUM_CONSTRUCTOR);
    enumCtor2.outerDecl = &outer;
    auto outerDummy = OwnedPtr<Decl>(new ClassDecl());
    enumCtor2.outerDecl = outerDummy.get();
    auto *enumOuter = new EnumDecl();
    enumOuter->identifier = SrcIdentifier("Outer");
    auto *g2 = new Generic();
    auto *gpd = new GenericParamDecl();
    gpd->identifier = SrcIdentifier("T");
    g2->typeParameters.emplace_back(OwnedPtr<GenericParamDecl>(gpd));
    enumOuter->generic = OwnedPtr<Generic>(g2);
    enumCtor2.outerDecl = enumOuter;
    EXPECT_EQ(ItemResolverUtil::ResolveDetailByNode(enumCtor2), "Outer<T>.E");
    delete enumOuter;
    VarDecl constVar;
    constVar.identifier = SrcIdentifier("c");
    constVar.isConst = true;
    EXPECT_EQ(ItemResolverUtil::ResolveDetailByNode(constVar), "const c");
    VarDecl varVar;
    varVar.identifier = SrcIdentifier("v");
    varVar.isVar = true;
    EXPECT_EQ(ItemResolverUtil::ResolveDetailByNode(varVar), "var v");
    VarDecl letVar;
    letVar.identifier = SrcIdentifier("l");
    EXPECT_EQ(ItemResolverUtil::ResolveDetailByNode(letVar), "let l");
    aliased.identifier = SrcIdentifier("a");
    aliasType->ref.identifier = SrcIdentifier("Alias");
}

template <typename T1, typename T2>
static void VarDeclDetailAndInitializerBranchesPart2(T1 &aliased, T2 &aliasType)
{
    aliasType->aliasTy = new PrimitiveTy(TypeKind::TYPE_INT32);
    aliased.type = OwnedPtr<Type>(aliasType);
    File file;
    file.filePath = "test.cj";
    aliased.curFile = &file;
    auto *lit = new LitConstExpr(LitConstKind::INTEGER, "5");
    aliased.initializer = OwnedPtr<Expr>(lit);
    EXPECT_NE(ItemResolverUtil::ResolveDetailByNode(aliased).find("let a: Alias = 5"), std::string::npos);
    VarDecl unknownVar;
    unknownVar.identifier = SrcIdentifier("u");
    unknownVar.SetTy(ModalTy{DataTy{new UnknownTyForResolver()}});
    unknownVar.type = MakeRefType("T");
    unknownVar.curFile = &file;
    unknownVar.initializer = OwnedPtr<Expr>(new LitConstExpr(LitConstKind::INTEGER, "7"));
    EXPECT_NE(ItemResolverUtil::ResolveDetailByNode(unknownVar).find("let u: T = 7"), std::string::npos);
    VarDecl funcVar;
    funcVar.identifier = SrcIdentifier("f");
    auto *ft = new FuncTy({ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}},
                              ModalTy{nullptr}}, ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_UNIT)}});
    funcVar.SetTy(ModalTy{DataTy{ft}});
    EXPECT_EQ(ItemResolverUtil::ResolveDetailByNode(funcVar), "let f(Int32, ):Unit");
    VarDecl funcVar2;
    funcVar2.identifier = SrcIdentifier("f2");
    auto *ft2 = new FuncTy({ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}}},
        ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_UNIT)}});
    funcVar2.SetTy(ModalTy{DataTy{ft2}});
    funcVar2.type = MakeRefType("MyFunc");
    EXPECT_EQ(ItemResolverUtil::ResolveDetailByNode(funcVar2), "let f2: MyFunc");
    VarDecl normalVar;
    normalVar.identifier = SrcIdentifier("n");
    normalVar.SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
    normalVar.type = MakeRefType("Int32");
    EXPECT_EQ(ItemResolverUtil::ResolveDetailByNode(normalVar), "let n: Int32");
    VarDecl fallbackVar;
    fallbackVar.identifier = SrcIdentifier("fb");
    fallbackVar.SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
    EXPECT_EQ(ItemResolverUtil::ResolveDetailByNode(fallbackVar), "let fb: Int32");
    VarDecl initOnly;
    initOnly.identifier = SrcIdentifier("io");
    initOnly.SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
    initOnly.type = OwnedPtr<Type>(new RefType());
    initOnly.curFile = &file;
    EXPECT_EQ(ItemResolverUtil::ResolveDetailByNode(initOnly), "let io: Int32");
}

TEST(ItemResolverUtilTest, VarDeclDetailAndInitializerBranches)
{
    VarDecl aliased;
    auto *aliasType = new RefType();
    VarDeclDetailAndInitializerBranchesPart1(aliased, aliasType);
    VarDeclDetailAndInitializerBranchesPart2(aliased, aliasType);
}

TEST(ItemResolverUtilTest, DetailByTyAndInitializerInfoBranches)
{
    std::string detail;
    ItemResolverUtil::GetDetailByTy(nullptr, detail);
    EXPECT_EQ(detail, "(");
    detail.clear();
    auto *prim = new PrimitiveTy(TypeKind::TYPE_INT32);
    ItemResolverUtil::GetDetailByTy(prim, detail);
    EXPECT_EQ(detail, "(");
    delete prim;
    detail.clear();
    auto *ft = new FuncTy({ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}},
                              ModalTy{nullptr}}, ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_UNIT)}});
    ItemResolverUtil::GetDetailByTy(ft, detail, true);
    EXPECT_EQ(detail, "(Int32, )->Unit");
    delete ft;
    detail.clear();
    auto *ft2 = new FuncTy({}, ModalTy{nullptr});
    ItemResolverUtil::GetDetailByTy(ft2, detail, false);
    EXPECT_EQ(detail, "()");
    delete ft2;
}

template <typename T1, typename T2, typename T3>
static void FunctionSignaturesAndMacroParamsPart1(T1 &enumFunc, T2 &outerEnum, T3 &params)
{
    FuncDecl noBody;
    noBody.identifier = SrcIdentifier("f");
    noBody.funcBody = nullptr;
    EXPECT_EQ(ItemResolverUtil::ResolveSignatureByNode(noBody), "");
    FuncDecl arrayInit;
    arrayInit.identifier = SrcIdentifier("arrayInit1");
    arrayInit.funcBody = OwnedPtr<FuncBody>(new FuncBody());
    EXPECT_EQ(ItemResolverUtil::ResolveSignatureByNode(arrayInit), "");
    FuncDecl arrayInit2;
    arrayInit2.identifier = SrcIdentifier("arrayInit2");
    arrayInit2.fullPackageName = "std.core";
    arrayInit2.funcBody = OwnedPtr<FuncBody>(new FuncBody());
    EXPECT_EQ(ItemResolverUtil::ResolveSignatureByNode(arrayInit2), "");
    FuncDecl macroFunc;
    macroFunc.identifier = SrcIdentifier("m");
    macroFunc.EnableAttr(Attribute::MACRO_FUNC);
    macroFunc.funcBody = OwnedPtr<FuncBody>(new FuncBody());
    auto *pl = new FuncParamList();
    auto *mp = new FuncParam();
    mp->identifier = SrcIdentifier("tokens");
    pl->params.emplace_back(OwnedPtr<FuncParam>(mp));
    pl->params.emplace_back(OwnedPtr<FuncParam>(new FuncParam()));
    macroFunc.funcBody->paramLists.emplace_back(OwnedPtr<FuncParamList>(pl));
    EXPECT_EQ(ItemResolverUtil::ResolveSignatureByNode(macroFunc, nullptr, true, false), "m[tokens: Tokens]");
    EXPECT_NE(ItemResolverUtil::ResolveSignatureByNode(macroFunc).find("m("), std::string::npos);
    FuncDecl genericFunc;
    genericFunc.identifier = SrcIdentifier("g");
    genericFunc.funcBody = OwnedPtr<FuncBody>(new FuncBody());
    auto *gen = new Generic();
    auto *gp = new GenericParamDecl();
    gp->identifier = SrcIdentifier("T");
    gen->typeParameters.emplace_back(OwnedPtr<GenericParamDecl>(gp));
    genericFunc.funcBody->generic = OwnedPtr<Generic>(gen);
    EXPECT_EQ(ItemResolverUtil::ResolveSignatureByNode(genericFunc), "g<T>()");
    enumFunc.identifier = SrcIdentifier("ctor");
    enumFunc.EnableAttr(Attribute::ENUM_CONSTRUCTOR);
    enumFunc.funcBody = OwnedPtr<FuncBody>(new FuncBody());
    outerEnum->identifier = SrcIdentifier("E");
}

template <typename T1, typename T2, typename T3, typename T4, typename T5, typename T6, typename T7, typename T8>
static void FunctionSignaturesAndMacroParamsPart2(T1 &enumFunc, T2 &outerEnum, T3 &gen2, T4 &gp2, T5 &complexFunc,
                                                  T6 &params, T7 &aliasedParam, T8 &aliasType)
{
    gp2->identifier = SrcIdentifier("U");
    gen2->typeParameters.emplace_back(OwnedPtr<GenericParamDecl>(gp2));
    outerEnum->generic = OwnedPtr<Generic>(gen2);
    enumFunc.outerDecl = outerEnum;
    EXPECT_EQ(ItemResolverUtil::ResolveSignatureByNode(enumFunc), "E<U>.ctor()");
    delete outerEnum;
    FuncDecl customAnno;
    customAnno.identifier = SrcIdentifier("ann");
    customAnno.funcBody = OwnedPtr<FuncBody>(new FuncBody());
    auto *outer = new ClassDecl();
    outer->annotations.emplace_back(OwnedPtr<Annotation>(new Annotation()));
    customAnno.outerDecl = outer;
    EXPECT_EQ(ItemResolverUtil::ResolveSignatureByNode(customAnno, nullptr, false, true), "ann[]");
    delete outer;
    complexFunc.identifier = SrcIdentifier("cf");
    complexFunc.funcBody = OwnedPtr<FuncBody>(new FuncBody());
    params->params.emplace_back(nullptr);
    auto *kw = new FuncParam();
    kw->identifier = SrcIdentifier("class");
    kw->SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
    params->params.emplace_back(OwnedPtr<FuncParam>(kw));
    auto *macroParam = new FuncParam();
    macroParam->identifier = SrcIdentifier("macroCallPtr");
    macroParam->EnableAttr(Attribute::COMPILER_ADD);
    params->params.emplace_back(OwnedPtr<FuncParam>(macroParam));
    auto *noTy = new FuncParam();
    noTy->identifier = SrcIdentifier("noTy");
    params->params.emplace_back(OwnedPtr<FuncParam>(noTy));
    auto *named = new FuncParam();
    named->identifier = SrcIdentifier("named");
    named->isNamedParam = true;
    named->SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
    named->type = MakeRefType("Int32");
    named->assignment = OwnedPtr<Expr>(new LitConstExpr(LitConstKind::INTEGER, "1"));
    params->params.emplace_back(OwnedPtr<FuncParam>(named));
    aliasedParam->identifier = SrcIdentifier("al");
    aliasedParam->SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
    aliasType->ref.identifier = SrcIdentifier("AliasT");
}

template <typename T1, typename T2, typename T3, typename T4>
static void FunctionSignaturesAndMacroParamsPart3(T1 &complexFunc, T2 &params, T3 &aliasedParam, T4 &aliasType)
{
    aliasType->aliasTy = new PrimitiveTy(TypeKind::TYPE_INT32);
    aliasedParam->type = OwnedPtr<Type>(aliasType);
    params->params.emplace_back(OwnedPtr<FuncParam>(aliasedParam));
    auto *unknownParam = new FuncParam();
    unknownParam->identifier = SrcIdentifier("up");
    unknownParam->SetTy(ModalTy{DataTy{new UnknownTyForResolver()}});
    unknownParam->type = MakeRefType("SomeT");
    params->params.emplace_back(OwnedPtr<FuncParam>(unknownParam));
    params->variadicArgIndex = 1;
    complexFunc.funcBody->paramLists.emplace_back(OwnedPtr<FuncParamList>(params));
    std::string complexSig = ItemResolverUtil::ResolveSignatureByNode(complexFunc);
    EXPECT_NE(complexSig.find("cf("), std::string::npos);
    EXPECT_NE(complexSig.find("`class`: Int32"), std::string::npos);
    EXPECT_NE(complexSig.find("named!: Int32 = 1"), std::string::npos);
    EXPECT_NE(complexSig.find(", ..."), std::string::npos);
    EXPECT_NE(complexSig.find("up: SomeT"), std::string::npos);
    std::string trunc;
    ItemResolverUtil::ResolveFuncParamsContext ctx{nullptr, *new std::string(""), false};
    ItemResolverUtil::ResolveFuncParams(trunc, complexFunc.funcBody->paramLists, false, ctx);
    EXPECT_EQ(trunc.find("up"), std::string::npos);
    MacroDecl macro;
    macro.identifier = SrcIdentifier("mc");
    EXPECT_EQ(ItemResolverUtil::ResolveDetailByNode(macro), "");
    EXPECT_EQ(ItemResolverUtil::ResolveSignatureByNode(macro), "");
    auto *desugar = new FuncDecl();
    desugar->identifier = SrcIdentifier("mc");
    desugar->funcBody = OwnedPtr<FuncBody>(new FuncBody());
    auto *dpl = new FuncParamList();
    auto *dp = new FuncParam();
    dp->identifier = SrcIdentifier("tokens");
    dpl->params.emplace_back(OwnedPtr<FuncParam>(dp));
    dpl->params.emplace_back(OwnedPtr<FuncParam>(new FuncParam()));
    desugar->funcBody->paramLists.emplace_back(OwnedPtr<FuncParamList>(dpl));
    macro.desugarDecl = OwnedPtr<FuncDecl>(desugar);
    EXPECT_EQ(ItemResolverUtil::ResolveDetailByNode(macro), "macro mc(tokens: UnknownType, UnknownType)");
    Cangjie::SourceManager sm;
    EXPECT_EQ(ItemResolverUtil::ResolveSignatureByNode(macro, &sm), "");
    File macroFile;
    macroFile.filePath = "m.cj";
    macro.curFile = &macroFile;
    EXPECT_EQ(ItemResolverUtil::ResolveSignatureByNode(macro, &sm), "mc[tokens: Tokens]");
    EXPECT_EQ(ItemResolverUtil::ResolveSignatureByNode(macro, nullptr), "mc(tokens: UnknownType, UnknownType)");
}

static void FunctionSignaturesAndMacroParamsPart4()
{
    auto *generic = new Generic();
    auto *p1 = new GenericParamDecl();
    p1->identifier = SrcIdentifier("T");
    auto *p2 = new GenericParamDecl();
    p2->identifier = SrcIdentifier("U");
    generic->typeParameters.emplace_back(OwnedPtr<GenericParamDecl>(nullptr));
    generic->typeParameters.emplace_back(OwnedPtr<GenericParamDecl>(p1));
    generic->typeParameters.emplace_back(OwnedPtr<GenericParamDecl>(p2));
    EXPECT_EQ(ItemResolverUtil::GetGenericInsertByDecl(Ptr<Generic>(generic)), "<${1:T}, ${2:U}>");
    delete generic;
    auto *generic2 = new Generic();
    auto *q1 = new GenericParamDecl();
    q1->identifier = SrcIdentifier("T");
    auto *q2 = new GenericParamDecl();
    q2->identifier = SrcIdentifier("U");
    generic2->typeParameters.emplace_back(OwnedPtr<GenericParamDecl>(q1));
    generic2->typeParameters.emplace_back(OwnedPtr<GenericParamDecl>(q2));
    std::string addDetail;
    EXPECT_EQ(ItemResolverUtil::AddGenericInsertByDecl(addDetail, Ptr<Generic>(generic2)), VALUE_3);
    delete generic2;
}

TEST(ItemResolverUtilTest, FunctionSignaturesAndMacroParams)
{
    FuncDecl enumFunc;
    auto *outerEnum = new EnumDecl();
    auto *gen2 = new Generic();
    auto *gp2 = new GenericParamDecl();
    FuncDecl complexFunc;
    auto *params = new FuncParamList();
    auto *aliasedParam = new FuncParam();
    auto *aliasType = new RefType();
    FunctionSignaturesAndMacroParamsPart1(enumFunc, outerEnum, params);
    FunctionSignaturesAndMacroParamsPart2(enumFunc, outerEnum, gen2, gp2, complexFunc, params, aliasedParam, aliasType);
    FunctionSignaturesAndMacroParamsPart3(complexFunc, params, aliasedParam, aliasType);
    FunctionSignaturesAndMacroParamsPart4();
}

namespace {
void SetPrimTy(Type &type, TypeKind kind = TypeKind::TYPE_INT32, const std::string &name = "")
{
    auto *ty = new PrimitiveTy(kind);
    ty->name = name;
    type.SetTy(ModalTy{DataTy{ty}});
}
OwnedPtr<Type> MakeNamedPrimType(const std::string &name, TypeKind kind = TypeKind::TYPE_INT32)
{
    auto *t = new PrimitiveType();
    t->str = name;
    t->kind = kind;
    auto *ty = new PrimitiveTy(kind);
    ty->name = name;
    SetTyPtr(*t, ty);
    return OwnedPtr<Type>(t);
}
OwnedPtr<Type> MakeIntToUnitLambda()
{
    auto *ft = new FuncType();
    ft->paramTypes.emplace_back(MakeNamedPrimType("Int32"));
    ft->retType = MakeNamedPrimType("Unit", TypeKind::TYPE_UNIT);
    return OwnedPtr<Type>(ft);
}
}

template <typename T1, typename T2, typename T3>
static void FuncTypeParamSignatureAndInsertBranchesPart1(T1 &empty, T2 &sm, T3 &d1)
{
    std::string sig = "s";
    ItemResolverUtil::ResolveFuncTypeParamSignature(sig, empty, nullptr, "");
    EXPECT_EQ(sig, "s");
    std::vector<OwnedPtr<Type>> types;
    types.emplace_back(nullptr);
    auto *p1 = new RefType();
    p1->ref.identifier = SrcIdentifier("A");
    SetPrimTy(*p1, TypeKind::TYPE_INT32, "Int32");
    p1->typeParameterName = "p";
    types.emplace_back(OwnedPtr<Type>(p1));
    auto *p2 = new RefType();
    p2->ref.identifier = SrcIdentifier("B");
    SetPrimTy(*p2, TypeKind::TYPE_INT32, "Int32");
    p2->aliasTy = new PrimitiveTy(TypeKind::TYPE_INT32);
    types.emplace_back(OwnedPtr<Type>(p2));
    auto *p3 = new RefType();
    p3->ref.identifier = SrcIdentifier("UnknownT");
    p3->SetTy(ModalTy{DataTy{new UnknownTyForResolver()}});
    types.emplace_back(OwnedPtr<Type>(p3));
    auto *ft = new FuncType();
    ft->paramTypes.emplace_back(MakeNamedPrimType("Int32"));
    ft->retType = MakeNamedPrimType("Unit", TypeKind::TYPE_UNIT);
    SetPrimTy(*ft, TypeKind::TYPE_FUNC, "func");
    types.emplace_back(OwnedPtr<Type>(ft));
    std::string detail;
    ItemResolverUtil::ResolveFuncTypeParamSignature(detail, types, &sm, "", true);
    EXPECT_NE(detail.find("p: Int32"), std::string::npos);
    EXPECT_NE(detail.find("UnknownT"), std::string::npos);
    EXPECT_NE(detail.find("(Int32) -> Unit"), std::string::npos);
    std::string detailNoLast;
    ItemResolverUtil::ResolveFuncTypeParamSignature(detailNoLast, types, nullptr, "", false);
    EXPECT_EQ(detailNoLast.find("(Int32) -> Unit"), std::string::npos);
    std::string insert;
    int num = -1;
    ItemResolverUtil::ResolveFuncTypeParamInsert(insert, types, &sm, "", num, true, false);
    EXPECT_NE(insert.find("p: Int32"), std::string::npos);
    EXPECT_EQ(num, -1);
    d1->ref.identifier = SrcIdentifier("X");
}

template <typename T1, typename T2, typename T3, typename T4>
static void FuncTypeParamSignatureAndInsertBranchesPart2(T1 &empty, T2 &sm, T3 &defaultTypes, T4 &d1)
{
    SetPrimTy(*d1);
    d1->typeParameterName = "arg1";
    defaultTypes.emplace_back(OwnedPtr<Type>(d1));
    for (int i = 0; i < ITERATIONS_3; ++i) {
        auto *d = new RefType();
        d->ref.identifier = SrcIdentifier("X");
        SetPrimTy(*d);
        defaultTypes.emplace_back(OwnedPtr<Type>(d));
    }
    auto *aliasType = new RefType();
    aliasType->ref.identifier = SrcIdentifier("Alias");
    aliasType->SetTy(ModalTy{DataTy{new UnknownTyForResolver()}});
    aliasType->aliasTy = new PrimitiveTy(TypeKind::TYPE_INT32);
    auto *aliasParam = new RefType();
    aliasParam->ref.identifier = SrcIdentifier("Alias");
    aliasParam->SetTy(ModalTy{DataTy{new UnknownTyForResolver()}});
    aliasParam->aliasTy = new PrimitiveTy(TypeKind::TYPE_INT32);
    defaultTypes.emplace_back(OwnedPtr<Type>(aliasType));
    auto *tupleType = new TupleType();
    tupleType->fieldTypes.emplace_back(MakeNamedPrimType("Int32"));
    SetPrimTy(*tupleType, TypeKind::TYPE_TUPLE, "Tuple");
    defaultTypes.emplace_back(OwnedPtr<Type>(tupleType));
    std::string insert2;
    int num2 = 1;
    ItemResolverUtil::ResolveFuncTypeParamInsert(insert2, defaultTypes, &sm, "", num2, true, true);
    EXPECT_NE(insert2.find("${2:arg2: Int32}"), std::string::npos);
    EXPECT_NE(insert2.find("${3:arg3: Int32}"), std::string::npos);
    EXPECT_NE(insert2.find("${4:arg4: Int32}"), std::string::npos);
    EXPECT_NE(insert2.find("(Int32)"), std::string::npos);
    std::string insertEmpty;
    int num3 = 2;
    ItemResolverUtil::ResolveFuncTypeParamInsert(insertEmpty, empty, nullptr, "", num3, true, true);
    EXPECT_EQ(insertEmpty, "");
    EXPECT_EQ(num3, VALUE_2);
}

TEST(ItemResolverUtilTest, FuncTypeParamSignatureAndInsertBranches)
{
    std::vector<OwnedPtr<Type>> empty;
    Cangjie::SourceManager sm;
    std::vector<OwnedPtr<Type>> defaultTypes;
    auto *d1 = new RefType();
    FuncTypeParamSignatureAndInsertBranchesPart1(empty, sm, d1);
    FuncTypeParamSignatureAndInsertBranchesPart2(empty, sm, defaultTypes, d1);
}

template <typename T1, typename T2>
static void ResolveFuncParamInsertBranchesPart1(T1 &detail, T2 &sm)
{
    {
        // Positional keyword parameter with explicit type and default value.
        auto *param = new FuncParam();
        param->identifier = SrcIdentifier("class");
        param->SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
        param->type = MakeRefType("Int32");
        param->assignment = OwnedPtr<Expr>(new LitConstExpr(LitConstKind::INTEGER, "1"));
        int num = 1;
        num = ItemResolverUtil::ResolveFuncParamInsert(detail, "", Ptr<FuncParam>(param), num, &sm, false);
        EXPECT_EQ(num, VALUE_2);
        EXPECT_NE(detail.find("${1:`class`: Int32"), std::string::npos);
        delete param;
    }
    detail.clear();
    {
        // Named parameter with default value and desugared assignment.
        auto *param = new FuncParam();
        param->identifier = SrcIdentifier("x");
        param->isNamedParam = true;
        auto *prim = new PrimitiveTy(TypeKind::TYPE_INT32);
        prim->name = "Int32";
        param->SetTy(ModalTy{DataTy{prim}});
        auto *lit = new LitConstExpr(LitConstKind::INTEGER, "2");
        auto *desugar = new LitConstExpr(LitConstKind::INTEGER, "9");
        lit->desugarExpr = OwnedPtr<Expr>(desugar);
        param->assignment = OwnedPtr<Expr>(lit);
        int num = 3;
        num = ItemResolverUtil::ResolveFuncParamInsert(detail, "", Ptr<FuncParam>(param), num, nullptr, false);
        EXPECT_EQ(num, VALUE_4);
        EXPECT_NE(detail.find("x: ${3:"), std::string::npos);
        EXPECT_NE(detail.find("Int32 = "), std::string::npos);
        delete param;
    }
    detail.clear();
}

template <typename T1, typename T2>
static void ResolveFuncParamInsertBranchesPart2(T1 &detail, T2 &sm)
{
    {
        // Null GetTy but explicit type name; enum constructor omits name.
        auto *param = new FuncParam();
        param->identifier = SrcIdentifier("e");
        param->SetTy(ModalTy{nullptr});
        param->type = MakeRefType("TEnum");
        int num = 5;
        num = ItemResolverUtil::ResolveFuncParamInsert(detail, "", Ptr<FuncParam>(param), num, nullptr, true);
        EXPECT_EQ(num, VALUE_6);
        EXPECT_EQ(detail, "${5:");
        delete param;
    }
    detail.clear();
    {
        // Alias type for positional parameter.
        auto *param = new FuncParam();
        param->identifier = SrcIdentifier("a");
        auto *alias = new RefType();
        alias->ref.identifier = SrcIdentifier("Alias");
        alias->SetTy(ModalTy{DataTy{new UnknownTyForResolver()}});
        alias->aliasTy = new PrimitiveTy(TypeKind::TYPE_INT32);
        param->SetTy(ModalTy{DataTy{new UnknownTyForResolver()}});
        param->type = OwnedPtr<Type>(alias);
        int num = 7;
        num = ItemResolverUtil::ResolveFuncParamInsert(detail, "", Ptr<FuncParam>(param), num, nullptr, false);
        EXPECT_EQ(num, VALUE_8);
        delete param;
    }
    detail.clear();
    {
        // Unknown type and tuple check disabled for positional parameters.
        auto *param = new FuncParam();
        param->identifier = SrcIdentifier("u");
        auto *unknown = new RefType();
        unknown->ref.identifier = SrcIdentifier("TUnknown");
        unknown->SetTy(ModalTy{DataTy{new UnknownTyForResolver()}});
        param->SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
        param->type = OwnedPtr<Type>(unknown);
        int num = 1;
        ItemResolverUtil::ResolveFuncParamInsert(detail, "", Ptr<FuncParam>(param), num, &sm, false);
        delete param;
    }
    detail.clear();
}

template <typename T1, typename T2>
static void ResolveFuncParamInsertBranchesPart3(T1 &detail, T2 &sm)
{
    {
        auto *param = new FuncParam();
        param->identifier = SrcIdentifier("t");
        auto *tuple = new TupleType();
        tuple->fieldTypes.emplace_back(MakeNamedPrimType("Int32"));
        param->SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
        param->type = OwnedPtr<Type>(tuple);
        int num = 1;
        ItemResolverUtil::ResolveFuncParamInsert(detail, "", Ptr<FuncParam>(param), num, &sm, false);
        delete param;
    }
}

TEST(ItemResolverUtilTest, ResolveFuncParamInsertBranches)
{
    std::string detail;
    Cangjie::SourceManager sm;
    ResolveFuncParamInsertBranchesPart1(detail, sm);
    ResolveFuncParamInsertBranchesPart2(detail, sm);
    ResolveFuncParamInsertBranchesPart3(detail, sm);
}

template <typename T1>
static void ResolveInsertByNodeDispatchAndFuncLikeBranchesPart1(T1 &macroFunc)
{
    VarDecl var;
    var.identifier = SrcIdentifier("v");
    EXPECT_EQ(ItemResolverUtil::ResolveInsertByNode(var), "v");
    Package pkg;
    pkg.fullPackageName = "a.b";
    EXPECT_EQ(ItemResolverUtil::ResolveInsertByNode(pkg), "a.b");
    GenericParamDecl gp;
    gp.identifier = SrcIdentifier("G");
    EXPECT_EQ(ItemResolverUtil::ResolveInsertByNode(gp), "G");
    Node plain;
    EXPECT_EQ(ItemResolverUtil::ResolveInsertByNode(plain), "");
    auto *func = new FuncDecl();
    func->identifier = SrcIdentifier("f");
    func->funcBody = OwnedPtr<FuncBody>(new FuncBody());
    auto *gen = new Generic();
    auto *gpd = new GenericParamDecl();
    gpd->identifier = SrcIdentifier("T");
    gen->typeParameters.emplace_back(OwnedPtr<GenericParamDecl>(gpd));
    func->funcBody->generic = OwnedPtr<Generic>(gen);
    auto *pl = new FuncParamList();
    auto *p = new FuncParam();
    p->identifier = SrcIdentifier("x");
    p->SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
    p->type = MakeRefType("Int32");
    pl->params.emplace_back(OwnedPtr<FuncParam>(p));
    pl->params.emplace_back(OwnedPtr<FuncParam>(nullptr));
    func->funcBody->paramLists.emplace_back(OwnedPtr<FuncParamList>(pl));
    EXPECT_EQ(ItemResolverUtil::ResolveInsertByNode(*func), "f<${1:T}>(${3:x: Int32}, })");
    func->EnableAttr(Attribute::HAS_INITIAL);
    EXPECT_EQ(ItemResolverUtil::ResolveInsertByNode(*func), "");
    delete func;
    macroFunc->identifier = SrcIdentifier("mf");
    macroFunc->EnableAttr(Attribute::MACRO_FUNC);
    macroFunc->funcBody = OwnedPtr<FuncBody>(new FuncBody());
    auto *mpl = new FuncParamList();
    auto *mp1 = new FuncParam();
    mp1->identifier = SrcIdentifier("tokens");
    mpl->params.emplace_back(OwnedPtr<FuncParam>(mp1));
    mpl->params.emplace_back(OwnedPtr<FuncParam>(new FuncParam()));
    macroFunc->funcBody->paramLists.emplace_back(OwnedPtr<FuncParamList>(mpl));
    EXPECT_EQ(ItemResolverUtil::ResolveInsertByNode(*macroFunc), "mf[${1:tokens: Tokens}]");
}

template <typename T1, typename T2, typename T3>
static void ResolveInsertByNodeDispatchAndFuncLikeBranchesPart2(T1 &macroFunc, T2 &annoFunc, T3 &annoOuter)
{
    delete macroFunc;
    auto *enumFunc = new FuncDecl();
    enumFunc->identifier = SrcIdentifier("e");
    enumFunc->EnableAttr(Attribute::ENUM_CONSTRUCTOR);
    enumFunc->funcBody = OwnedPtr<FuncBody>(new FuncBody());
    auto *epl = new FuncParamList();
    auto *ep = new FuncParam();
    ep->identifier = SrcIdentifier("arg");
    ep->SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
    ep->type = MakeRefType("Int32");
    epl->params.emplace_back(OwnedPtr<FuncParam>(ep));
    enumFunc->funcBody->paramLists.emplace_back(OwnedPtr<FuncParamList>(epl));
    EXPECT_EQ(ItemResolverUtil::ResolveInsertByNode(*enumFunc), "e(${1:Int32})");
    delete enumFunc;
    auto *initFunc = new FuncDecl();
    initFunc->identifier = SrcIdentifier("init");
    initFunc->funcBody = OwnedPtr<FuncBody>(new FuncBody());
    auto *outerClass = new ClassDecl();
    outerClass->identifier = SrcIdentifier("C");
    auto *ogen = new Generic();
    auto *ogp = new GenericParamDecl();
    ogp->identifier = SrcIdentifier("U");
    ogen->typeParameters.emplace_back(OwnedPtr<GenericParamDecl>(ogp));
    outerClass->generic = OwnedPtr<Generic>(ogen);
    initFunc->outerDecl = outerClass;
    auto *ipl = new FuncParamList();
    auto *ip = new FuncParam();
    ip->identifier = SrcIdentifier("p");
    ip->SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
    ip->type = MakeRefType("Int32");
    ipl->params.emplace_back(OwnedPtr<FuncParam>(ip));
    initFunc->funcBody->paramLists.emplace_back(OwnedPtr<FuncParamList>(ipl));
    EXPECT_EQ(ItemResolverUtil::ResolveInsertByNode(*initFunc), "init(${3:p: Int32})");
    delete initFunc;
    delete outerClass;
    annoFunc->identifier = SrcIdentifier("ann");
    annoFunc->funcBody = OwnedPtr<FuncBody>(new FuncBody());
    annoOuter->annotations.emplace_back(OwnedPtr<Annotation>(new Annotation()));
    annoFunc->outerDecl = annoOuter;
    EXPECT_EQ(ItemResolverUtil::ResolveInsertByNode(*annoFunc, nullptr, true), "ann[");
}

template <typename T1, typename T2>
static void ResolveInsertByNodeDispatchAndFuncLikeBranchesPart3(T1 &annoFunc, T2 &annoOuter)
{
    delete annoFunc;
    delete annoOuter;
    auto *emptyBodyFunc = new FuncDecl();
    emptyBodyFunc->identifier = SrcIdentifier("eb");
    EXPECT_EQ(ItemResolverUtil::ResolveInsertByNode(*emptyBodyFunc), "eb(");
    delete emptyBodyFunc;
    auto *ctor = new PrimaryCtorDecl();
    ctor->identifier = SrcIdentifier("init");
    ctor->funcBody = OwnedPtr<FuncBody>(new FuncBody());
    auto *ctorOuter = new ClassDecl();
    auto *cgen = new Generic();
    auto *cgp = new GenericParamDecl();
    cgp->identifier = SrcIdentifier("U");
    cgen->typeParameters.emplace_back(OwnedPtr<GenericParamDecl>(cgp));
    ctorOuter->generic = OwnedPtr<Generic>(cgen);
    ctor->outerDecl = ctorOuter;
    auto *cpl = new FuncParamList();
    auto *cp = new FuncParam();
    cp->identifier = SrcIdentifier("v");
    cp->SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
    cp->type = MakeRefType("Int32");
    cpl->params.emplace_back(OwnedPtr<FuncParam>(cp));
    ctor->funcBody->paramLists.emplace_back(OwnedPtr<FuncParamList>(cpl));
    EXPECT_EQ(ItemResolverUtil::ResolveInsertByNode(*ctor), "init(${3:v: Int32})");
    delete ctor;
    delete ctorOuter;
    auto *macro = new MacroDecl();
    macro->identifier = SrcIdentifier("mac");
    EXPECT_EQ(ItemResolverUtil::ResolveInsertByNode(*macro), "mac");
    auto *desugar = new FuncDecl();
    desugar->identifier = SrcIdentifier("mac");
    desugar->funcBody = OwnedPtr<FuncBody>(new FuncBody());
    auto *dpl = new FuncParamList();
    auto *dp = new FuncParam();
    dp->identifier = SrcIdentifier("p");
    dp->SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
    dp->type = MakeRefType("Int32");
    dpl->params.emplace_back(OwnedPtr<FuncParam>(dp));
    desugar->funcBody->paramLists.emplace_back(OwnedPtr<FuncParamList>(dpl));
    macro->desugarDecl = OwnedPtr<FuncDecl>(desugar);
    EXPECT_EQ(ItemResolverUtil::ResolveInsertByNode(*macro), "mac(${1:p: Int32})");
    delete macro;
}

static void ResolveInsertByNodeDispatchAndFuncLikeBranchesPart4()
{
    auto *macroNoBody = new MacroDecl();
    macroNoBody->identifier = SrcIdentifier("mnb");
    auto *desugarNoBody = new FuncDecl();
    desugarNoBody->identifier = SrcIdentifier("mnb");
    macroNoBody->desugarDecl = OwnedPtr<FuncDecl>(desugarNoBody);
    EXPECT_EQ(ItemResolverUtil::ResolveInsertByNode(*macroNoBody), "mnb");
    delete macroNoBody;
    auto *cls = new ClassDecl();
    cls->identifier = SrcIdentifier("C");
    auto *cgen2 = new Generic();
    auto *cgp2 = new GenericParamDecl();
    cgp2->identifier = SrcIdentifier("T");
    cgen2->typeParameters.emplace_back(OwnedPtr<GenericParamDecl>(cgp2));
    cls->generic = OwnedPtr<Generic>(cgen2);
    EXPECT_EQ(ItemResolverUtil::ResolveInsertByNode(*cls), "C<${1:T}>");
    delete cls;
    auto *iface = new InterfaceDecl();
    iface->identifier = SrcIdentifier("I");
    EXPECT_EQ(ItemResolverUtil::ResolveInsertByNode(*iface), "I");
    delete iface;
    auto *en = new EnumDecl();
    en->identifier = SrcIdentifier("E");
    EXPECT_EQ(ItemResolverUtil::ResolveInsertByNode(*en), "E");
    delete en;
    auto *st = new StructDecl();
    st->identifier = SrcIdentifier("S");
    EXPECT_EQ(ItemResolverUtil::ResolveInsertByNode(*st), "S");
    delete st;
    auto *ta = new TypeAliasDecl();
    ta->identifier = SrcIdentifier("T");
    EXPECT_EQ(ItemResolverUtil::ResolveInsertByNode(*ta), "T");
    delete ta;
    auto *builtin = new BuiltInDecl(BuiltInType::ARRAY);
    builtin->identifier = SrcIdentifier("B");
    EXPECT_EQ(ItemResolverUtil::ResolveInsertByNode(*builtin), "B");
    delete builtin;
    MacroExpandDecl expandNoDecl;
    EXPECT_EQ(ItemResolverUtil::ResolveInsertByNode(expandNoDecl), "");
    MacroExpandDecl expandWithDecl;
    auto *innerVar = new VarDecl();
    innerVar->identifier = SrcIdentifier("iv");
    expandWithDecl.invocation.decl = OwnedPtr<Decl>(innerVar);
    EXPECT_EQ(ItemResolverUtil::ResolveInsertByNode(expandWithDecl), "iv");
}

TEST(ItemResolverUtilTest, ResolveInsertByNodeDispatchAndFuncLikeBranches)
{
    auto *macroFunc = new FuncDecl();
    auto *annoFunc = new FuncDecl();
    auto *annoOuter = new ClassDecl();
    ResolveInsertByNodeDispatchAndFuncLikeBranchesPart1(macroFunc);
    ResolveInsertByNodeDispatchAndFuncLikeBranchesPart2(macroFunc, annoFunc, annoOuter);
    ResolveInsertByNodeDispatchAndFuncLikeBranchesPart3(annoFunc, annoOuter);
    ResolveInsertByNodeDispatchAndFuncLikeBranchesPart4();
}

template <typename T1, typename T2>
static void FollowLambdaSignatureAndInsertBranchesPart1(T1 &ft, T2 &emptyParams)
{
    Node plain;
    EXPECT_EQ(ItemResolverUtil::ResolveFollowLambdaSignature(plain), "");
    EXPECT_EQ(ItemResolverUtil::ResolveFollowLambdaInsert(plain), "");
    ft->paramTypes.emplace_back(MakeNamedPrimType("Int32"));
    ft->retType = MakeNamedPrimType("Unit", TypeKind::TYPE_UNIT);
    auto *func = new FuncDecl();
    func->identifier = SrcIdentifier("fl");
    func->funcBody = OwnedPtr<FuncBody>(new FuncBody());
    auto *pl = new FuncParamList();
    auto *lastParam = new FuncParam();
    lastParam->type = MakeIntToUnitLambda();
    pl->params.emplace_back(OwnedPtr<FuncParam>(lastParam));
    func->funcBody->paramLists.emplace_back(OwnedPtr<FuncParamList>(pl));
    auto sig = ItemResolverUtil::ResolveFollowLambdaSignature(*func);
    EXPECT_NE(sig.find("fl { Int32 => Unit }"), std::string::npos);
    auto ins = ItemResolverUtil::ResolveFollowLambdaInsert(*func);
    EXPECT_NE(ins.find("fl"), std::string::npos);
    EXPECT_NE(ins.find("=> "), std::string::npos);
    auto sigReplace = ItemResolverUtil::ResolveFollowLambdaSignature(*func, nullptr, "new");
    EXPECT_TRUE(sigReplace.rfind("new", 0) == 0);
    auto *macroFunc = new FuncDecl();
    macroFunc->EnableAttr(Attribute::MACRO_FUNC);
    EXPECT_EQ(ItemResolverUtil::ResolveFollowLambdaSignature(*macroFunc), "");
    EXPECT_EQ(ItemResolverUtil::ResolveFollowLambdaInsert(*macroFunc), "");
    delete macroFunc;
    auto *noBody = new FuncDecl();
    EXPECT_EQ(ItemResolverUtil::ResolveFollowLambdaSignature(*noBody), "");
    EXPECT_EQ(ItemResolverUtil::ResolveFollowLambdaInsert(*noBody), "");
    delete noBody;
    auto *badLast = new FuncDecl();
    badLast->identifier = SrcIdentifier("b");
    badLast->funcBody = OwnedPtr<FuncBody>(new FuncBody());
    auto *bpl = new FuncParamList();
    bpl->params.emplace_back(OwnedPtr<FuncParam>(new FuncParam()));
    badLast->funcBody->paramLists.emplace_back(OwnedPtr<FuncParamList>(bpl));
    EXPECT_EQ(ItemResolverUtil::ResolveFollowLambdaSignature(*badLast), "");
    EXPECT_EQ(ItemResolverUtil::ResolveFollowLambdaInsert(*badLast), "");
    delete badLast;
    emptyParams->funcBody = OwnedPtr<FuncBody>(new FuncBody());
}

template <typename T1, typename T2, typename T3>
static void FollowLambdaSignatureAndInsertBranchesPart2(T1 &emptyParams, T2 &epl, T3 &var)
{
    emptyParams->funcBody->paramLists.emplace_back(OwnedPtr<FuncParamList>(epl));
    EXPECT_EQ(ItemResolverUtil::ResolveFollowLambdaSignature(*emptyParams), "");
    EXPECT_EQ(ItemResolverUtil::ResolveFollowLambdaInsert(*emptyParams), "");
    delete emptyParams;
    auto *arrayInit = new FuncDecl();
    arrayInit->identifier = SrcIdentifier("arrayInit1");
    arrayInit->fullPackageName = "std.core";
    arrayInit->funcBody = OwnedPtr<FuncBody>(new FuncBody());
    auto *apl = new FuncParamList();
    auto *ap = new FuncParam();
    ap->type = MakeIntToUnitLambda();
    apl->params.emplace_back(OwnedPtr<FuncParam>(ap));
    arrayInit->funcBody->paramLists.emplace_back(OwnedPtr<FuncParamList>(apl));
    EXPECT_EQ(ItemResolverUtil::ResolveFollowLambdaSignature(*arrayInit), "");
    EXPECT_EQ(ItemResolverUtil::ResolveFollowLambdaInsert(*arrayInit), "");
    delete arrayInit;
    auto *twoParam = new FuncDecl();
    twoParam->identifier = SrcIdentifier("tp");
    twoParam->funcBody = OwnedPtr<FuncBody>(new FuncBody());
    auto *tgen = new Generic();
    auto *tgp = new GenericParamDecl();
    tgp->identifier = SrcIdentifier("T");
    tgen->typeParameters.emplace_back(OwnedPtr<GenericParamDecl>(tgp));
    twoParam->funcBody->generic = OwnedPtr<Generic>(tgen);
    auto *tpl = new FuncParamList();
    auto *first = new FuncParam();
    first->identifier = SrcIdentifier("a");
    first->SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
    first->type = MakeNamedPrimType("Int32");
    tpl->params.emplace_back(OwnedPtr<FuncParam>(first));
    tpl->params.emplace_back(OwnedPtr<FuncParam>(nullptr));
    auto *tlp = new FuncParam();
    tlp->type = MakeIntToUnitLambda();
    tpl->params.emplace_back(OwnedPtr<FuncParam>(tlp));
    twoParam->funcBody->paramLists.emplace_back(OwnedPtr<FuncParamList>(tpl));
    auto sig2 = ItemResolverUtil::ResolveFollowLambdaSignature(*twoParam);
    EXPECT_NE(sig2.find("tp<T>(a: Int32, ) { "), std::string::npos);
    auto ins2 = ItemResolverUtil::ResolveFollowLambdaInsert(*twoParam);
    EXPECT_NE(ins2.find("tp<${1:T}>(${3:a: Int32}) { "), std::string::npos);
    delete twoParam;
    var.identifier = SrcIdentifier("v");
}

template <typename T1, typename T2>
static void FollowLambdaSignatureAndInsertBranchesPart3(T1 &var, T2 &ctor)
{
    EXPECT_EQ(ItemResolverUtil::ResolveFollowLambdaSignature(var), "");
    EXPECT_EQ(ItemResolverUtil::ResolveFollowLambdaInsert(var), "");
    auto *varFt = new FuncType();
    auto *innerFt = new FuncType();
    innerFt->paramTypes.emplace_back(MakeNamedPrimType("Int32"));
    innerFt->retType = MakeNamedPrimType("Unit", TypeKind::TYPE_UNIT);
    varFt->paramTypes.emplace_back(OwnedPtr<Type>(innerFt));
    var.type = OwnedPtr<Type>(varFt);
    SetPrimTy(*varFt, TypeKind::TYPE_FUNC, "func");
    auto varSig = ItemResolverUtil::ResolveFollowLambdaSignature(var);
    EXPECT_NE(varSig.find("v { Int32 => Unit }"), std::string::npos);
    auto varIns = ItemResolverUtil::ResolveFollowLambdaInsert(var);
    EXPECT_NE(varIns.find("v"), std::string::npos);
    VarDecl var2;
    var2.identifier = SrcIdentifier("v2");
    auto *varFt2 = new FuncType();
    varFt2->paramTypes.emplace_back(MakeNamedPrimType("Int32"));
    auto *innerFt2 = new FuncType();
    innerFt2->paramTypes.emplace_back(MakeNamedPrimType("Int32"));
    varFt2->paramTypes.emplace_back(OwnedPtr<Type>(innerFt2));
    var2.type = OwnedPtr<Type>(varFt2);
    SetPrimTy(*varFt2, TypeKind::TYPE_FUNC, "func");
    auto varSig2 = ItemResolverUtil::ResolveFollowLambdaSignature(var2);
    EXPECT_NE(varSig2.find("v2(Int32) { Int32 =>  }"), std::string::npos);
    auto varIns2 = ItemResolverUtil::ResolveFollowLambdaInsert(var2);
    EXPECT_NE(varIns2.find("v2("), std::string::npos);
    VarDecl varEmpty;
    varEmpty.type = OwnedPtr<Type>(new FuncType());
    SetPrimTy(*varEmpty.type, TypeKind::TYPE_FUNC, "func");
    EXPECT_EQ(ItemResolverUtil::ResolveFollowLambdaSignature(varEmpty), "");
    EXPECT_EQ(ItemResolverUtil::ResolveFollowLambdaInsert(varEmpty), "");
    VarDecl varBadLast;
    auto *badLastFt = new FuncType();
    badLastFt->paramTypes.emplace_back(MakeNamedPrimType("Int32"));
    varBadLast.type = OwnedPtr<Type>(badLastFt);
    SetPrimTy(*badLastFt, TypeKind::TYPE_FUNC, "func");
    EXPECT_EQ(ItemResolverUtil::ResolveFollowLambdaSignature(varBadLast), "");
    EXPECT_EQ(ItemResolverUtil::ResolveFollowLambdaInsert(varBadLast), "");
    ctor->identifier = SrcIdentifier("pc");
    ctor->funcBody = OwnedPtr<FuncBody>(new FuncBody());
}

template <typename T1, typename T2, typename T3>
static void FollowLambdaSignatureAndInsertBranchesPart4(T1 &ft, T2 &ctor, T3 &cpl)
{
    auto *cp = new FuncParam();
    auto *cpft = new FuncType();
    cpft->paramTypes.emplace_back(MakeNamedPrimType("Int32"));
    cp->type = OwnedPtr<Type>(cpft);
    cpl->params.emplace_back(OwnedPtr<FuncParam>(cp));
    ctor->funcBody->paramLists.emplace_back(OwnedPtr<FuncParamList>(cpl));
    EXPECT_NE(ItemResolverUtil::ResolveFollowLambdaSignature(*ctor).find("pc { "), std::string::npos);
    EXPECT_NE(ItemResolverUtil::ResolveFollowLambdaInsert(*ctor).find("pc"), std::string::npos);
    delete ctor;
    delete ft;
}

TEST(ItemResolverUtilTest, FollowLambdaSignatureAndInsertBranches)
{
    auto *ft = new FuncType();
    auto *emptyParams = new FuncDecl();
    auto *epl = new FuncParamList();
    VarDecl var;
    auto *ctor = new PrimaryCtorDecl();
    auto *cpl = new FuncParamList();
    FollowLambdaSignatureAndInsertBranchesPart1(ft, emptyParams);
    FollowLambdaSignatureAndInsertBranchesPart2(emptyParams, epl, var);
    FollowLambdaSignatureAndInsertBranchesPart3(var, ctor);
    FollowLambdaSignatureAndInsertBranchesPart4(ft, ctor, cpl);
}

TEST(ItemResolverUtilTest, ResolveParamListFuncTypeVarDeclBranches)
{
    std::string label = "L";
    std::string insert = "I";
    Node plain;
    ItemResolverUtil::ResolveParamListFuncTypeVarDecl(plain, label, insert, nullptr);
    EXPECT_EQ(label, "L");
    EXPECT_EQ(insert, "I");

    VarDecl noType;
    noType.identifier = SrcIdentifier("v");
    ItemResolverUtil::ResolveParamListFuncTypeVarDecl(noType, label, insert, nullptr);
    EXPECT_EQ(label, "L");

    VarDecl refVar;
    refVar.identifier = SrcIdentifier("r");
    refVar.type = MakeRefType("R");
    ItemResolverUtil::ResolveParamListFuncTypeVarDecl(refVar, label, insert, nullptr);
    EXPECT_EQ(label, "L");

    VarDecl funcVar;
    funcVar.identifier = SrcIdentifier("f");
    auto *ft = new FuncType();
    ft->paramTypes.emplace_back(MakeNamedPrimType("Int32"));
    ft->retType = MakeNamedPrimType("Unit", TypeKind::TYPE_UNIT);
    funcVar.type = OwnedPtr<Type>(ft);
    SetPrimTy(*ft, TypeKind::TYPE_FUNC, "func");
    File outerFile;
    outerFile.filePath = "outer.cj";
    ClassDecl outer;
    outer.curFile = &outerFile;
    funcVar.outerDecl = &outer;
    Cangjie::SourceManager sm;
    ItemResolverUtil::ResolveParamListFuncTypeVarDecl(funcVar, label, insert, &sm);
    EXPECT_NE(label.find("f(Int32)"), std::string::npos);
    EXPECT_NE(insert.find("f(${1:Int32})"), std::string::npos);
}

template <typename T1>
static void MacroExpandAndPrimaryCtorDetailEdgesPart1(T1 &enumCtor)
{
    MacroExpandDecl medNull;
    EXPECT_EQ(ItemResolverUtil::ResolveKindByNode(medNull), CompletionItemKind::CIK_MISSING);
    EXPECT_EQ(ItemResolverUtil::ResolveDetailByNode(medNull, nullptr), "");
    EXPECT_EQ(ItemResolverUtil::ResolveSignatureByNode(medNull, nullptr), "");
    EXPECT_EQ(ItemResolverUtil::ResolveInsertByNode(medNull, nullptr), "");
    MacroExpandDecl medWithDecl;
    auto *innerVar = new VarDecl();
    innerVar->identifier = SrcIdentifier("iv");
    medWithDecl.invocation.decl = OwnedPtr<Decl>(innerVar);
    EXPECT_EQ(ItemResolverUtil::ResolveKindByNode(medWithDecl), CompletionItemKind::CIK_VARIABLE);
    EXPECT_EQ(ItemResolverUtil::ResolveDetailByNode(medWithDecl, nullptr), "let iv");
    EXPECT_EQ(ItemResolverUtil::ResolveSignatureByNode(medWithDecl, nullptr), "iv");
    EXPECT_EQ(ItemResolverUtil::ResolveInsertByNode(medWithDecl, nullptr), "iv");
    MacroDecl macroDecl;
    macroDecl.identifier = SrcIdentifier("m");
    macroDecl.EnableAttr(Attribute::HAS_INITIAL);
    EXPECT_EQ(ItemResolverUtil::ResolveSignatureByNode(macroDecl, nullptr), "");
    EXPECT_EQ(ItemResolverUtil::ResolveInsertByNode(macroDecl, nullptr), "m");
    macroDecl.desugarDecl = OwnedPtr<FuncDecl>(new FuncDecl());
    macroDecl.desugarDecl->identifier = SrcIdentifier("m");
    EXPECT_EQ(ItemResolverUtil::ResolveInsertByNode(macroDecl, nullptr), "m");
    macroDecl.desugarDecl->funcBody = OwnedPtr<FuncBody>(new FuncBody());
    auto withBody = ItemResolverUtil::ResolveInsertByNode(macroDecl, nullptr);
    EXPECT_FALSE(withBody.empty());
    FuncDecl funcWithInitial;
    funcWithInitial.identifier = SrcIdentifier("fi");
    funcWithInitial.EnableAttr(Attribute::HAS_INITIAL);
    EXPECT_EQ(ItemResolverUtil::ResolveInsertByNode(funcWithInitial, nullptr), "");
    std::string detail = "D";
    ItemResolverUtil::AddTypeByNodeAndType(detail, "", nullptr, nullptr);
    EXPECT_EQ(detail, "D");
    Node plainNode;
    ItemResolverUtil::AddTypeByNodeAndType(detail, "", &plainNode, nullptr);
    EXPECT_EQ(detail, "D");
    VarDecl noFileVar;
    noFileVar.fullPackageName = "pkg";
    auto src = ItemResolverUtil::ResolveSourceByNode(&noFileVar, "path");
    EXPECT_NE(src.find("pkg"), std::string::npos);
    enumCtor.EnableAttr(Attribute::ENUM_CONSTRUCTOR);
    enumCtor.identifier = SrcIdentifier("e");
}

template <typename T1, typename T2>
static void MacroExpandAndPrimaryCtorDetailEdgesPart2(T1 &enumCtor, T2 &owner)
{
    owner.identifier = SrcIdentifier("E");
    enumCtor.outerDecl = &owner;
    EXPECT_EQ(ItemResolverUtil::ResolveSignatureByNode(enumCtor, nullptr), "E.e");
    PrimaryCtorDecl pc;
    pc.identifier = SrcIdentifier("pc");
    std::string pcDetail;
    ItemResolverUtil::ResolvePrimaryCtorDeclDetail(pcDetail, pc, nullptr); // funcBody null
    pc.funcBody = OwnedPtr<FuncBody>(new FuncBody());
    std::string pcDetail2;
    ItemResolverUtil::ResolvePrimaryCtorDeclDetail(pcDetail2, pc, nullptr); // retType null
    pc.funcBody->retType = MakeNamedPrimType("Int32");
    std::string pcDetail3;
    ItemResolverUtil::ResolvePrimaryCtorDeclDetail(pcDetail3, pc, nullptr); // empty file path
    File pcFile;
    pcFile.filePath = "D:/tmp/pc.cj";
    pc.curFile = &pcFile;
    std::string pcDetail4;
    ItemResolverUtil::ResolvePrimaryCtorDeclDetail(pcDetail4, pc, nullptr);
    EXPECT_NE(pcDetail4.find("Int32"), std::string::npos);
    auto *pcGen = new Generic();
    auto *pcGp = new GenericParamDecl();
    pcGp->identifier = SrcIdentifier("T");
    pcGen->typeParameters.emplace_back(OwnedPtr<GenericParamDecl>(pcGp));
    pc.funcBody->generic = OwnedPtr<Generic>(pcGen);
    std::string pcSig;
    ItemResolverUtil::ResolvePrimaryCtorDeclSignature(pcSig, pc, nullptr);
    EXPECT_NE(pcSig.find("pc<T>"), std::string::npos);
    ClassDecl annotatedOuter;
    auto *anno = new Annotation();
    annotatedOuter.annotations.emplace_back(OwnedPtr<Annotation>(anno));
    pc.outerDecl = &annotatedOuter;
    std::string pcSigAnno;
    ItemResolverUtil::ResolvePrimaryCtorDeclSignature(pcSigAnno, pc, nullptr, true);
    EXPECT_NE(pcSigAnno.find("["), std::string::npos);
    std::string pcSigAnno2;
    ItemResolverUtil::ResolvePrimaryCtorDeclSignature(pcSigAnno2, pc, nullptr, false);
    EXPECT_NE(pcSigAnno2.find("("), std::string::npos);
    pc.EnableAttr(Attribute::ENUM_CONSTRUCTOR);
    std::string pcSigEnum;
    ItemResolverUtil::ResolvePrimaryCtorDeclDetail(pcSigEnum, pc, nullptr);
    EXPECT_FALSE(pcSigEnum.empty());
}

template <typename T1>
static void MacroExpandAndPrimaryCtorDetailEdgesPart3(T1 &enumDeclVar)
{
    enumDeclVar.EnableAttr(Attribute::ENUM_CONSTRUCTOR);
    enumDeclVar.identifier = SrcIdentifier("ev");
    std::string evDetail;
    ItemResolverUtil::ResolveVarDeclDetail(evDetail, enumDeclVar, nullptr);
    EXPECT_NE(evDetail.find("ev"), std::string::npos);
    VarDecl noTyVar;
    noTyVar.identifier = SrcIdentifier("nv");
    noTyVar.isVar = true;
    std::string nvDetail;
    ItemResolverUtil::ResolveVarDeclDetail(nvDetail, noTyVar, nullptr);
    EXPECT_NE(nvDetail.find("var nv"), std::string::npos);
    std::string d1 = "x";
    ItemResolverUtil::GetDetailByTy(nullptr, d1);
    EXPECT_EQ(d1, "x(");
    std::string d2 = "x";
    auto *ftNoParams = new FuncTy({}, ModalTy{nullptr});
    ItemResolverUtil::GetDetailByTy(ftNoParams, d2, true);
    EXPECT_EQ(d2, "x()");
    delete ftNoParams;
    FuncDecl quick;
    quick.identifier = SrcIdentifier("init");
    quick.funcBody = OwnedPtr<FuncBody>(new FuncBody());
    quick.funcBody->retType = MakeNamedPrimType("Int32");
    std::string ql;
    ItemResolverUtil::ResolveFuncDeclQuickLook(ql, quick, nullptr);
    EXPECT_FALSE(ql.empty());
    FuncDecl quick2;
    quick2.identifier = SrcIdentifier("q2");
    quick2.funcBody = OwnedPtr<FuncBody>(new FuncBody());
    quick2.funcBody->retType = MakeNamedPrimType("Int32");
    std::string ql2;
    ItemResolverUtil::ResolveFuncDeclQuickLook(ql2, quick2, nullptr);
    File qf;
    qf.filePath = "D:/tmp/q.cj";
    quick2.curFile = &qf;
    std::string ql3;
    ItemResolverUtil::ResolveFuncDeclQuickLook(ql3, quick2, nullptr);
    EXPECT_NE(ql3.find("Int32"), std::string::npos);
}

TEST(ItemResolverUtilTest, MacroExpandAndPrimaryCtorDetailEdges)
{
    VarDecl enumCtor;
    EnumDecl owner;
    VarDecl enumDeclVar;
    MacroExpandAndPrimaryCtorDetailEdgesPart1(enumCtor);
    MacroExpandAndPrimaryCtorDetailEdgesPart2(enumCtor, owner);
    MacroExpandAndPrimaryCtorDetailEdgesPart3(enumDeclVar);
}

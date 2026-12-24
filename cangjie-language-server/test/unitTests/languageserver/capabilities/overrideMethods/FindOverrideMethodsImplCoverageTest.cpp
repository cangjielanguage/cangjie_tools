// Copyright (c) Huawei Technologies Co., Ltd. 2026. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include <gtest/gtest.h>
#include <memory>
#include "FindOverrideMethodsImpl.h"
#include "ArkAST.h"

using namespace ark;
using namespace Cangjie;
using namespace Cangjie::AST;

namespace ark {
bool IsOverrideable(const Ptr<ClassLikeDecl> owner, const Ptr<Decl> member);
Ptr<ClassLikeDecl> GetInheritedDeclFromType(const Ptr<Ty>& type);
}

namespace {
OwnedPtr<FuncDecl> MakeFunc()
{
    return OwnedPtr<FuncDecl>(new FuncDecl());
}

OwnedPtr<PropDecl> MakeProp()
{
    return OwnedPtr<PropDecl>(new PropDecl());
}

void AddMixedMembers(InheritableDecl &decl)
{
    auto &members = decl.GetMemberDecls();
    members.emplace_back(MakeFunc());
    members.emplace_back(MakeProp());
    members.emplace_back(OwnedPtr<VarDecl>(new VarDecl()));
    members.emplace_back(nullptr);
}

ArkAST MakeAst()
{
    std::pair<std::string, std::string> paths = {"test.cj", ""};
    DiagnosticEngine diag;
    return ArkAST(paths, nullptr, diag, nullptr, nullptr);
}
} // namespace

TEST(FindOverrideMethodsImplCoverageTest, GetImplementedMethodsAndPropsForAllDeclKinds)
{
    ArkAST ast = MakeAst();

    ClassDecl classDecl;
    classDecl.body = OwnedPtr<ClassBody>(new ClassBody());
    AddMixedMembers(classDecl);
    std::vector<FuncDecl*> methods;
    std::vector<PropDecl*> props;
    FindOverrideMethodsImpl::GetImplementedMethodsAndProps(
        ast, Ptr<InheritableDecl>(&classDecl), methods, props);
    EXPECT_EQ(methods.size(), 1u);
    EXPECT_EQ(props.size(), 1u);

    methods.clear();
    props.clear();
    StructDecl structDecl;
    structDecl.body = OwnedPtr<StructBody>(new StructBody());
    AddMixedMembers(structDecl);
    FindOverrideMethodsImpl::GetImplementedMethodsAndProps(
        ast, Ptr<InheritableDecl>(&structDecl), methods, props);
    EXPECT_EQ(methods.size(), 1u);
    EXPECT_EQ(props.size(), 1u);

    methods.clear();
    props.clear();
    EnumDecl enumDecl;
    AddMixedMembers(enumDecl);
    FindOverrideMethodsImpl::GetImplementedMethodsAndProps(
        ast, Ptr<InheritableDecl>(&enumDecl), methods, props);
    EXPECT_EQ(methods.size(), 1u);
    EXPECT_EQ(props.size(), 1u);

    methods.clear();
    props.clear();
    ExtendDecl extendDecl;
    AddMixedMembers(extendDecl);
    FindOverrideMethodsImpl::GetImplementedMethodsAndProps(
        ast, Ptr<InheritableDecl>(&extendDecl), methods, props);
    EXPECT_EQ(methods.size(), 1u);
    EXPECT_EQ(props.size(), 1u);

    methods.clear();
    props.clear();
    InterfaceDecl interfaceDecl;
    FindOverrideMethodsImpl::GetImplementedMethodsAndProps(
        ast, Ptr<InheritableDecl>(&interfaceDecl), methods, props);
    EXPECT_TRUE(methods.empty());
    EXPECT_TRUE(props.empty());
}

TEST(FindOverrideMethodsImplCoverageTest, IsOverrideableMatrix)
{
    ClassDecl owner;
    ClassDecl abstractOwner;
    abstractOwner.EnableAttr(Attribute::ABSTRACT);

    FuncDecl plainFunc;
    EXPECT_FALSE(IsOverrideable(Ptr<ClassLikeDecl>(&owner), Ptr<Decl>(&plainFunc)));

    FuncDecl openFunc;
    openFunc.EnableAttr(Attribute::OPEN);
    EXPECT_TRUE(IsOverrideable(Ptr<ClassLikeDecl>(&owner), Ptr<Decl>(&openFunc)));

    FuncDecl abstractFunc;
    abstractFunc.EnableAttr(Attribute::ABSTRACT);
    EXPECT_TRUE(IsOverrideable(Ptr<ClassLikeDecl>(&abstractOwner), Ptr<Decl>(&abstractFunc)));
    EXPECT_FALSE(IsOverrideable(Ptr<ClassLikeDecl>(&owner), Ptr<Decl>(&abstractFunc)));

    FuncDecl abstractCtor;
    abstractCtor.EnableAttr(Attribute::ABSTRACT);
    abstractCtor.EnableAttr(Attribute::CONSTRUCTOR);
    EXPECT_FALSE(IsOverrideable(Ptr<ClassLikeDecl>(&abstractOwner), Ptr<Decl>(&abstractCtor)));

    PropDecl plainProp;
    EXPECT_FALSE(IsOverrideable(Ptr<ClassLikeDecl>(&owner), Ptr<Decl>(&plainProp)));

    PropDecl openProp;
    openProp.EnableAttr(Attribute::OPEN);
    EXPECT_TRUE(IsOverrideable(Ptr<ClassLikeDecl>(&owner), Ptr<Decl>(&openProp)));

    PropDecl abstractProp;
    abstractProp.EnableAttr(Attribute::ABSTRACT);
    EXPECT_TRUE(IsOverrideable(Ptr<ClassLikeDecl>(&abstractOwner), Ptr<Decl>(&abstractProp)));
    EXPECT_FALSE(IsOverrideable(Ptr<ClassLikeDecl>(&owner), Ptr<Decl>(&abstractProp)));

    VarDecl varDecl;
    EXPECT_FALSE(IsOverrideable(Ptr<ClassLikeDecl>(&owner), Ptr<Decl>(&varDecl)));
}

TEST(FindOverrideMethodsImplCoverageTest, GetInheritedDeclFromTypeScenarios)
{
    PrimitiveTy prim(TypeKind::TYPE_INT32);
    EXPECT_EQ(GetInheritedDeclFromType(Ptr<Ty>(&prim)), nullptr);

    ClassDecl classDecl;
    ClassTy classTy("C", classDecl, {});
    EXPECT_EQ(GetInheritedDeclFromType(Ptr<Ty>(&classTy)), Ptr<ClassLikeDecl>(&classDecl));

    InterfaceDecl interfaceDecl;
    InterfaceTy interfaceTy("I", interfaceDecl, {});
    EXPECT_EQ(GetInheritedDeclFromType(Ptr<Ty>(&interfaceTy)), Ptr<ClassLikeDecl>(&interfaceDecl));
}

template <typename T1, typename T2, typename T3, typename T4, typename T5, typename T6, typename T7, typename T8,
typename T9, typename T10, typename T11>
static void AddFuncAndPropItemsScenariosPart1(T1 &owner, T2 &ownerAbstract, T3 &item, T4 &noSuper, T5 &func, T6 &param,
                                              T7 &secondParam, T8 &unnamedParam, T9 &abstractFunc, T10 &staticFunc,
                                              T11 &prop)
{
    owner.identifier = "Owner";
    ownerAbstract.EnableAttr(Attribute::ABSTRACT);
    func.identifier = "f";
    func.funcBody = OwnedPtr<FuncBody>(new FuncBody());
    func.funcBody->paramLists.emplace_back(OwnedPtr<FuncParamList>(new FuncParamList()));
    param->identifier = "x";
    param->isNamedParam = true;
    param->SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
    func.funcBody->paramLists[0]->params.emplace_back(std::move(param));
    secondParam->identifier = "macroCallPtr";
    secondParam->EnableAttr(Attribute::COMPILER_ADD);
    func.funcBody->paramLists[0]->params.emplace_back(std::move(secondParam));
    unnamedParam->SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
    func.funcBody->paramLists[0]->params.emplace_back(std::move(unnamedParam));
    func.EnableAttr(Attribute::OPEN);
    FindOverrideMethodsImpl::AddFuncItemsToResult(Ptr<Decl>(&owner), Ptr<InheritableDecl>(&owner), item,
        {&func}, noSuper);
    abstractFunc.identifier = "af";
    abstractFunc.funcBody = OwnedPtr<FuncBody>(new FuncBody());
    abstractFunc.funcBody->paramLists.emplace_back(OwnedPtr<FuncParamList>(new FuncParamList()));
    abstractFunc.EnableAttr(Attribute::ABSTRACT);
    FindOverrideMethodsImpl::AddFuncItemsToResult(Ptr<Decl>(&ownerAbstract),
        Ptr<InheritableDecl>(&ownerAbstract), item, {&abstractFunc}, noSuper);
    staticFunc.identifier = "sf";
    staticFunc.funcBody = OwnedPtr<FuncBody>(new FuncBody());
    staticFunc.funcBody->paramLists.emplace_back(OwnedPtr<FuncParamList>(new FuncParamList()));
    staticFunc.EnableAttr(Attribute::STATIC);
    FindOverrideMethodsImpl::AddFuncItemsToResult(Ptr<Decl>(&owner), Ptr<InheritableDecl>(&owner), item,
        {&staticFunc}, noSuper);
    prop.identifier = "p";
    prop.SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
}

template <typename T1, typename T2, typename T3, typename T4, typename T5>
static void AddFuncAndPropItemsScenariosPart2(T1 &owner, T2 &item, T3 &noSuper, T4 &func, T5 &prop)
{
    FindOverrideMethodsImpl::AddPropItemsToResult(Ptr<Decl>(&owner), Ptr<InheritableDecl>(&owner), item,
        {&prop}, noSuper);
    EXPECT_GT(item.overrideMethodInfos.size(), 3u);
    PropDecl staticProp;
    staticProp.identifier = "sp";
    staticProp.SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
    staticProp.EnableAttr(Attribute::STATIC);
    FindOverrideMethodsImpl::AddPropItemsToResult(Ptr<Decl>(&owner), Ptr<InheritableDecl>(&owner), item,
        {&staticProp}, noSuper);
    PropDecl abstractProp;
    abstractProp.identifier = "ap";
    abstractProp.SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
    abstractProp.EnableAttr(Attribute::ABSTRACT);
    FindOverrideMethodsImpl::AddPropItemsToResult(Ptr<Decl>(&owner), Ptr<InheritableDecl>(&owner), item,
        {&abstractProp}, noSuper);
    ClassDecl structOwner;
    structOwner.astKind;
    StructDecl structDecl;
    FindOverrideMethodsImpl::AddFuncItemsToResult(Ptr<Decl>(&structDecl), Ptr<InheritableDecl>(&structDecl),
        item, {&func}, noSuper);
    FindOverrideMethodsImpl::AddPropItemsToResult(Ptr<Decl>(&structDecl), Ptr<InheritableDecl>(&structDecl),
        item, {&prop}, noSuper);
}

TEST(FindOverrideMethodsImplCoverageTest, AddFuncAndPropItemsScenarios)
{
    ClassDecl owner;
    ClassDecl ownerAbstract;
    OverrideMethodsItem item;
    std::vector<Ptr<ClassLikeDecl>> noSuper;
    FuncDecl func;
    auto param = OwnedPtr<FuncParam>(new FuncParam());
    auto secondParam = OwnedPtr<FuncParam>(new FuncParam());
    auto unnamedParam = OwnedPtr<FuncParam>(new FuncParam());
    FuncDecl abstractFunc;
    FuncDecl staticFunc;
    PropDecl prop;
    AddFuncAndPropItemsScenariosPart1(owner, ownerAbstract, item, noSuper, func, param, secondParam, unnamedParam,
                                      abstractFunc, staticFunc, prop);
    AddFuncAndPropItemsScenariosPart2(owner, item, noSuper, func, prop);
}

TEST(FindOverrideMethodsImplCoverageTest, GetOverridableMethodsAndPropsMapEmptyScenarios)
{
    ClassDecl classDecl;
    classDecl.body = OwnedPtr<ClassBody>(new ClassBody());
    OverridableFuncAndPropMap map;
    std::vector<FuncDecl*> implemented;
    std::vector<PropDecl*> implementedProps;
    FindOverrideMethodsImpl::GetOverridableMethodsAndPropsMap(
        Ptr<InheritableDecl>(&classDecl), map, implemented, implementedProps);
    EXPECT_TRUE(map.empty());
}

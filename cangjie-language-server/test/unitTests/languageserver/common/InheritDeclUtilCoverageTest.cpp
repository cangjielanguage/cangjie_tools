// Copyright (c) Huawei Technologies Co., Ltd. 2026. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <vector>

#include "cangjie/AST/Node.h"
#include "../json-rpc/Common.h"
#include "../json-rpc/CompletionType.h"
#include "common/Inherit/InheritDeclUtil.h"
#include "CompilerCangjieProject.h"
#include "Callbacks.h"
#include "ProjectTestCallbacks.h"

using namespace ark;
using namespace Cangjie;
using namespace Cangjie::AST;

// Minimal Callbacks implementation so CompilerCangjieProject singleton can exist.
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

namespace {
template <typename T> OwnedPtr<T> MakeNode()
{
    return OwnedPtr<T>(new T());
}

void SetName(Decl &decl, const char *name)
{
    decl.identifier = SrcIdentifier(name, Position{0, 1, 1},
        Position{0, 1, 1 + static_cast<int>(std::string(name).size())},
        false);
}

template <typename T>
void AddMember(T *decl, OwnedPtr<Decl> member);
template <>
void AddMember<ClassDecl>(ClassDecl *decl, OwnedPtr<Decl> member)
{
    if (!decl->body) {
        decl->body = MakeNode<ClassBody>();
    }
    decl->body->decls.push_back(std::move(member));
}
template <>
void AddMember<StructDecl>(StructDecl *decl, OwnedPtr<Decl> member)
{
    if (!decl->body) {
        decl->body = MakeNode<StructBody>();
    }
    decl->body->decls.push_back(std::move(member));
}
template <>
void AddMember<EnumDecl>(EnumDecl *decl, OwnedPtr<Decl> member)
{
    decl->members.push_back(std::move(member));
}
template <>
void AddMember<ExtendDecl>(ExtendDecl *decl, OwnedPtr<Decl> member)
{
    decl->members.push_back(std::move(member));
}
template <>
void AddMember<InterfaceDecl>(InterfaceDecl *decl, OwnedPtr<Decl> member)
{
    if (!decl->body) {
        decl->body = MakeNode<InterfaceBody>();
    }
    decl->body->decls.push_back(std::move(member));
}

template <typename T>
void ExerciseDeclBodyTemplate()
{
    auto decl = MakeNode<T>();
    FuncDecl funcDecl;
    SetName(funcDecl, "foo");
    PropDecl propDecl;
    SetName(propDecl, "prop");
    VarDecl nonProp;
    InheritDeclUtil util(nullptr);

    // null decl, and PROP_DECL branch.
    util.inDecl = &nonProp;
    util.defaultFuncDecl = nullptr;
    util.HandleDeclBody<T>(nullptr);
    util.inDecl = &propDecl;
    util.HandleDeclBody<T>(decl.get());

    // No members and non-func members.
    util.inDecl = &nonProp;
    util.HandleDeclBody<T>(decl.get());
    AddMember<T>(decl.get(), MakeNode<VarDecl>());
    util.HandleDeclBody<T>(decl.get());

    // Func member with no defaultFuncDecl and then with a mismatching signature.
    auto rawFunc = MakeNode<FuncDecl>();
    AddMember<T>(decl.get(), std::move(rawFunc));
    util.HandleDeclBody<T>(decl.get());
    util.defaultFuncDecl = &funcDecl;
    util.HandleDeclBody<T>(decl.get());
}

class InheritDeclUtilCoverageTest : public ::testing::Test {
protected:
    void SetUp() override
    {
        // the shared callbacks keep CompilerCangjieProjectTest's assertion valid in any suite order
        CompilerCangjieProject::InitInstance(&GetProjectTestCallbacks(), nullptr);
        ASSERT_NE(CompilerCangjieProject::GetInstance(), nullptr);
    }
};

TEST_F(InheritDeclUtilCoverageTest, HandleDeclBodyTemplateScenarios)
{
    ExerciseDeclBodyTemplate<ClassDecl>();
    ExerciseDeclBodyTemplate<StructDecl>();
    ExerciseDeclBodyTemplate<EnumDecl>();
    ExerciseDeclBodyTemplate<ExtendDecl>();
    ExerciseDeclBodyTemplate<InterfaceDecl>();
}

TEST_F(InheritDeclUtilCoverageTest, HandleRelatedTopLevelScenarios)
{
    FuncDecl inFunc;
    SetName(inFunc, "foo");
    VarDecl inVar;
    InheritDeclUtil util(&inVar);
    util.inDecl = &inVar;
    util.defaultFuncDecl = nullptr;

    // Null / empty identifier.
    util.HandleRelatedFuncDeclsFromTopLevel(nullptr);
    auto emptyDecl = MakeNode<VarDecl>();
    util.HandleRelatedFuncDeclsFromTopLevel(emptyDecl);

    // Class with sub decl, and needSub == false.
    auto cls = MakeNode<ClassDecl>();
    SetName(*cls, "C");
    auto subCls = MakeNode<ClassDecl>();
    SetName(*subCls, "Sub");
    auto subFunc = MakeNode<FuncDecl>();
    SetName(*subFunc, "helper");
    AddMember<ClassDecl>(cls.get(), std::move(subFunc));
    cls->subDecls.insert(subCls.get());
    util.HandleRelatedFuncDeclsFromTopLevel(cls);
    util.HandleRelatedFuncDeclsFromTopLevel(cls, false);

    // Struct / enum / extend dispatch branches.
    auto st = MakeNode<StructDecl>();
    SetName(*st, "S");
    util.HandleRelatedFuncDeclsFromTopLevel(st);
    auto en = MakeNode<EnumDecl>();
    SetName(*en, "E");
    util.HandleRelatedFuncDeclsFromTopLevel(en);
    auto ex = MakeNode<ExtendDecl>();
    SetName(*ex, "Ext");
    util.HandleRelatedFuncDeclsFromTopLevel(ex);

    // Interface body null / non-interface nonempty / interface with sub decls.
    auto ifaceNoBody = MakeNode<InterfaceDecl>();
    SetName(*ifaceNoBody, "INone");
    util.HandleRelatedFuncDeclsFromTopLevel(ifaceNoBody);

    auto nonIface = MakeNode<VarDecl>();
    SetName(*nonIface, "notIface");
    util.HandleRelatedFuncDeclsFromTopLevel(nonIface);

    auto iface = MakeNode<InterfaceDecl>();
    SetName(*iface, "I");
    iface->body = MakeNode<InterfaceBody>();
    auto ifaceSub = MakeNode<ClassDecl>();
    SetName(*ifaceSub, "Impl");
    iface->subDecls.insert(ifaceSub.get());
    util.HandleRelatedFuncDeclsFromTopLevel(iface);
    util.HandleRelatedFuncDeclsFromTopLevel(iface, false);

    // Map insertion when the top-level identifier already exists.
    util.HandleRelatedFuncDeclsFromTopLevel(cls);
}

template <typename T1, typename T2>
static void HandleFuncDeclScenariosPart1(T1 &outerClass, T2 &structChild)
{
    InheritDeclUtil nullUtil(nullptr);
    nullUtil.HandleFuncDecl(true);
    auto noOuter = MakeNode<FuncDecl>();
    SetName(*noOuter, "f");
    InheritDeclUtil noOuterUtil(noOuter.get());
    noOuterUtil.HandleFuncDecl(true);
    auto wrongOuter = MakeNode<VarDecl>();
    SetName(*wrongOuter, "outer");
    auto wrongKind = MakeNode<VarDecl>();
    SetName(*wrongKind, "v");
    wrongKind->outerDecl = wrongOuter.get();
    InheritDeclUtil wrongKindUtil(wrongKind.get());
    wrongKindUtil.HandleFuncDecl(true);
    SetName(*outerClass, "C");
    auto noBody = MakeNode<FuncDecl>();
    SetName(*noBody, "f");
    noBody->outerDecl = outerClass.get();
    InheritDeclUtil noBodyUtil(noBody.get());
    noBodyUtil.HandleFuncDecl(true);
    auto orphanBody = MakeNode<FuncDecl>();
    SetName(*orphanBody, "f");
    orphanBody->outerDecl = outerClass.get();
    orphanBody->funcBody = MakeNode<FuncBody>();
    InheritDeclUtil orphanUtil(orphanBody.get());
    orphanUtil.HandleFuncDecl(true);
    auto enumOuter = MakeNode<EnumDecl>();
    SetName(*enumOuter, "E");
    auto enumChild = MakeNode<FuncDecl>();
    SetName(*enumChild, "f");
    enumChild->outerDecl = outerClass.get();
    enumChild->funcBody = MakeNode<FuncBody>();
    enumChild->funcBody->parentEnum = enumOuter.get();
    InheritDeclUtil enumChildUtil(enumChild.get());
    enumChildUtil.HandleFuncDecl(true);
    auto structOuter = MakeNode<StructDecl>();
    SetName(*structOuter, "S");
    SetName(*structChild, "f");
    structChild->outerDecl = outerClass.get();
    structChild->funcBody = MakeNode<FuncBody>();
    structChild->funcBody->parentStruct = structOuter.get();
}

template <typename T1, typename T2>
static void HandleFuncDeclScenariosPart2(T1 &outerClass, T2 &structChild)
{
    InheritDeclUtil structChildUtil(structChild.get());
    structChildUtil.HandleFuncDecl(true);
    auto badOuter = MakeNode<VarDecl>();
    SetName(*badOuter, "badOuter");
    auto goodBody = MakeNode<FuncDecl>();
    SetName(*goodBody, "f");
    goodBody->outerDecl = badOuter.get();
    goodBody->funcBody = MakeNode<FuncBody>();
    goodBody->funcBody->parentClassLike = outerClass.get();
    InheritDeclUtil badOuterUtil(goodBody.get());
    badOuterUtil.HandleFuncDecl(true);
    auto validFunc = MakeNode<FuncDecl>();
    SetName(*validFunc, "f");
    validFunc->outerDecl = outerClass.get();
    validFunc->funcBody = MakeNode<FuncBody>();
    validFunc->funcBody->parentClassLike = outerClass.get();
    InheritDeclUtil validFuncUtil(validFunc.get());
    validFuncUtil.HandleFuncDecl(true);
    auto validProp = MakeNode<PropDecl>();
    SetName(*validProp, "p");
    validProp->outerDecl = outerClass.get();
    InheritDeclUtil validPropUtil(validProp.get());
    validPropUtil.HandleFuncDecl(true);
}

TEST_F(InheritDeclUtilCoverageTest, HandleFuncDeclScenarios)
{
    auto outerClass = MakeNode<ClassDecl>();
    auto structChild = MakeNode<FuncDecl>();
    HandleFuncDeclScenariosPart1(outerClass, structChild);
    HandleFuncDeclScenariosPart2(outerClass, structChild);
}
} // namespace

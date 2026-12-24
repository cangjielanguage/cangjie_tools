// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include "capabilities/breakpoints/BreakpointsImpl.h"
#include "cangjie/Basic/DiagnosticEngine.h"
#include "cangjie/Modules/ImportManager.h"
#include "cangjie/Option/Option.h"
#include "cangjie/Sema/TypeManager.h"
#include <gtest/gtest.h>
#include <memory>
#include <set>
#include <vector>

using namespace ark;
using namespace Cangjie;
using namespace Cangjie::AST;

namespace ark {
void HandlePos(std::set<BreakpointLocation> &result, const ArkAST &ast, Position pos, const Node &token);
bool containExpr(const Block &funcBody);
void HandleReturnExpr(std::set<BreakpointLocation> &result, const ArkAST &ast);
void HandleIfExpr(std::set<BreakpointLocation> &result, const Node &expr);
void HandleMatchExpr(std::set<BreakpointLocation> &result, const Node &expr);
void HandleTryExpr(std::set<BreakpointLocation> &result, const Node &expr);
void HandleSynchronizedExpr(std::set<BreakpointLocation> &result, const Node &expr);
void HandleFuncBodyEntryAndExit(std::set<BreakpointLocation> &result, const Block &funcBody, const ArkAST &ast,
                                const Type &retType);
void HandleLambda(std::set<BreakpointLocation> &result, const ArkAST &ast);
void HandleFuncDecl(std::set<BreakpointLocation> &result, const ArkAST &ast);
} // namespace ark

namespace {
OwnedPtr<Block> MakeReturnBlock()
{
    auto block = OwnedPtr<Block>(new Block());
    block->body.emplace_back(OwnedPtr<ReturnExpr>(new ReturnExpr()));
    return block;
}

OwnedPtr<Block> MakeEmptyBlock()
{
    return OwnedPtr<Block>(new Block());
}

OwnedPtr<Block> MakeAssignReturnBlock()
{
    auto block = OwnedPtr<Block>(new Block());
    block->body.emplace_back(OwnedPtr<AssignExpr>(new AssignExpr()));
    block->body.emplace_back(OwnedPtr<ReturnExpr>(new ReturnExpr()));
    return block;
}

struct BreakpointsEnv {
    DiagnosticEngine diag;
    TypeManager tm;
    GlobalOptions opts;
    ImportManager importManager{diag, tm, opts};
    PackageInstance pkg{diag, importManager};
    ArkAST ast{{"test.cj", ""}, nullptr, diag, &pkg, nullptr};
    std::set<BreakpointLocation> result;

    BreakpointsEnv()
    {
        BreakpointsImpl::curFilePath = "D:/temp/test.cj";
    }
};
} // namespace

TEST(BreakpointsImplCoverageTest, HandlePosAndContainExpr)
{
    BreakpointsEnv env;
    ReturnExpr ret;
    HandlePos(env.result, env.ast, Position{0, 5, 1}, ret);
    ASSERT_EQ(env.result.size(), 1U);
    EXPECT_EQ(env.result.begin()->range.start.line, 4U);

    Block returnOnly;
    returnOnly.body.emplace_back(OwnedPtr<ReturnExpr>(new ReturnExpr()));
    returnOnly.body.emplace_back(OwnedPtr<LitConstExpr>(new LitConstExpr()));
    returnOnly.body.emplace_back(OwnedPtr<FuncDecl>(new FuncDecl()));
    EXPECT_FALSE(containExpr(returnOnly));
    EXPECT_TRUE(containExpr(*MakeAssignReturnBlock()));
    EXPECT_FALSE(containExpr(*MakeEmptyBlock()));
}

TEST(BreakpointsImplCoverageTest, HandleIfBranches)
{
    std::set<BreakpointLocation> result;
    ReturnExpr notIf;
    HandleIfExpr(result, notIf);
    EXPECT_TRUE(result.empty());

    IfExpr ifNoElse;
    HandleIfExpr(result, ifNoElse);

    IfExpr withThen;
    withThen.thenBody = MakeReturnBlock();
    HandleIfExpr(result, withThen);

    IfExpr withBlockElse;
    withBlockElse.thenBody = MakeReturnBlock();
    withBlockElse.elseBody = MakeReturnBlock();
    HandleIfExpr(result, withBlockElse);

    IfExpr withElseIf;
    withElseIf.thenBody = MakeReturnBlock();
    withElseIf.elseBody = OwnedPtr<Expr>(new IfExpr());
    HandleIfExpr(result, withElseIf);

    IfExpr withElseIfAndBlock;
    withElseIfAndBlock.thenBody = MakeReturnBlock();
    auto nested = OwnedPtr<IfExpr>(new IfExpr());
    nested->thenBody = MakeReturnBlock();
    nested->elseBody = MakeReturnBlock();
    withElseIfAndBlock.elseBody = std::move(nested);
    HandleIfExpr(result, withElseIfAndBlock);
}

template <typename T1>
static void HandleMatchTryAndSyncBranchesPart1(T1 &result)
{
    ReturnExpr notMatch;
    HandleMatchExpr(result, notMatch);
    MatchExpr match;
    match.matchCases.emplace_back(nullptr);
    auto matchCase = OwnedPtr<MatchCase>(new MatchCase());
    matchCase->exprOrDecls = MakeReturnBlock();
    match.matchCases.emplace_back(std::move(matchCase));
    match.matchCaseOthers.emplace_back(nullptr);
    auto other = OwnedPtr<MatchCaseOther>(new MatchCaseOther());
    other->exprOrDecls = MakeReturnBlock();
    match.matchCaseOthers.emplace_back(std::move(other));
    auto otherNested = OwnedPtr<MatchCaseOther>(new MatchCaseOther());
    otherNested->exprOrDecls = MakeEmptyBlock();
    auto innerMatch = OwnedPtr<MatchExpr>(new MatchExpr());
    auto innerCase = OwnedPtr<MatchCase>(new MatchCase());
    innerCase->exprOrDecls = MakeReturnBlock();
    innerMatch->matchCases.emplace_back(std::move(innerCase));
    otherNested->matchExpr = std::move(innerMatch);
    match.matchCaseOthers.emplace_back(std::move(otherNested));
    HandleMatchExpr(result, match);
    ReturnExpr notTry;
    HandleTryExpr(result, notTry);
    TryExpr tryExpr;
    tryExpr.tryBlock = MakeReturnBlock();
    tryExpr.catchBlocks.emplace_back(nullptr);
    tryExpr.catchBlocks.emplace_back(MakeReturnBlock());
    tryExpr.finallyBlock = MakeEmptyBlock();
    HandleTryExpr(result, tryExpr);
    TryExpr tryNoFinally;
    tryNoFinally.tryBlock = MakeEmptyBlock();
    HandleTryExpr(result, tryNoFinally);
    ReturnExpr notSync;
    HandleSynchronizedExpr(result, notSync);
    SynchronizedExpr noDesugar;
    HandleSynchronizedExpr(result, noDesugar);
    SynchronizedExpr nonBlockDesugar;
    nonBlockDesugar.desugarExpr = OwnedPtr<Expr>(new ReturnExpr());
    HandleSynchronizedExpr(result, nonBlockDesugar);
    SynchronizedExpr blockNoTry;
    blockNoTry.desugarExpr = MakeEmptyBlock();
    HandleSynchronizedExpr(result, blockNoTry);
}

template <typename T1>
static void HandleMatchTryAndSyncBranchesPart2(T1 &result)
{
    SynchronizedExpr validSync;
    auto block = OwnedPtr<Block>(new Block());
    auto tryNode = OwnedPtr<TryExpr>(new TryExpr());
    tryNode->tryBlock = MakeReturnBlock();
    block->body.emplace_back(std::move(tryNode));
    validSync.desugarExpr = std::move(block);
    HandleSynchronizedExpr(result, validSync);
}

TEST(BreakpointsImplCoverageTest, HandleMatchTryAndSyncBranches)
{
    std::set<BreakpointLocation> result;
    HandleMatchTryAndSyncBranchesPart1(result);
    HandleMatchTryAndSyncBranchesPart2(result);
}

TEST(BreakpointsImplCoverageTest, HandleFuncBodyEntryAndExitBranches)
{
    BreakpointsEnv env;
    Block empty;
    PrimitiveTy intTyNode(TypeKind::TYPE_INT64);
    Type intTy;
    intTy.SetTy(ModalTy{DataTy{&intTyNode}});
    HandleFuncBodyEntryAndExit(env.result, empty, env.ast, intTy);

    Block skipped;
    skipped.body.emplace_back(nullptr);
    skipped.body.emplace_back(OwnedPtr<ReturnExpr>(new ReturnExpr()));
    skipped.body.emplace_back(OwnedPtr<LitConstExpr>(new LitConstExpr()));
    skipped.body.emplace_back(OwnedPtr<FuncDecl>(new FuncDecl()));
    HandleFuncBodyEntryAndExit(env.result, skipped, env.ast, intTy);

    Block nonUnit;
    auto desugar = OwnedPtr<AssignExpr>(new AssignExpr());
    desugar->EnableAttr(Attribute::COMPILER_ADD);
    nonUnit.body.emplace_back(std::move(desugar));
    nonUnit.body.emplace_back(OwnedPtr<AssignExpr>(new AssignExpr()));
    nonUnit.body.emplace_back(OwnedPtr<ReturnExpr>(new ReturnExpr()));
    HandleFuncBodyEntryAndExit(env.result, nonUnit, env.ast, intTy);

    Block unitBody;
    unitBody.body.emplace_back(OwnedPtr<AssignExpr>(new AssignExpr()));
    unitBody.body.emplace_back(OwnedPtr<ReturnExpr>(new ReturnExpr()));
    unitBody.end = {0, 9, 1};
    auto unitNode = OwnedPtr<PrimitiveTy>(new PrimitiveTy(TypeKind::TYPE_UNIT));
    unitNode->name = "Unit";
    unitBody.body.emplace_back(nullptr);
    Type unitType;
    unitType.SetTy(ModalTy{DataTy{unitNode.get()}});
    HandleFuncBodyEntryAndExit(env.result, unitBody, env.ast, unitType);
    EXPECT_FALSE(env.result.empty());

    // Cloned compiler-added node is not skipped.
    Block cloned;
    auto clonedNode = OwnedPtr<AssignExpr>(new AssignExpr());
    clonedNode->EnableAttr(Attribute::COMPILER_ADD);
    clonedNode->EnableAttr(Attribute::IS_CLONED_SOURCE_CODE);
    cloned.body.emplace_back(std::move(clonedNode));
    cloned.body.emplace_back(OwnedPtr<ReturnExpr>(new ReturnExpr()));
    HandleFuncBodyEntryAndExit(env.result, cloned, env.ast, intTy);
}

TEST(BreakpointsImplCoverageTest, HandleBlockExitDispatchAndTopLevelBranches)
{
    std::set<BreakpointLocation> result;
    BreakpointsImpl::HandleBlockExit(result, nullptr);
    Block empty;
    BreakpointsImpl::HandleBlockExit(result, &empty);

    auto ifBlock = OwnedPtr<Block>(new Block());
    ifBlock->body.emplace_back(OwnedPtr<IfExpr>(new IfExpr()));
    ifBlock->body.emplace_back(OwnedPtr<ReturnExpr>(new ReturnExpr()));
    BreakpointsImpl::HandleBlockExit(result, ifBlock.get());

    auto matchBlock = OwnedPtr<Block>(new Block());
    matchBlock->body.emplace_back(OwnedPtr<MatchExpr>(new MatchExpr()));
    matchBlock->body.emplace_back(OwnedPtr<ReturnExpr>(new ReturnExpr()));
    BreakpointsImpl::HandleBlockExit(result, matchBlock.get());

    auto tryBlock = OwnedPtr<Block>(new Block());
    tryBlock->body.emplace_back(OwnedPtr<TryExpr>(new TryExpr()));
    tryBlock->body.emplace_back(OwnedPtr<ReturnExpr>(new ReturnExpr()));
    BreakpointsImpl::HandleBlockExit(result, tryBlock.get());

    auto syncBlock = OwnedPtr<Block>(new Block());
    syncBlock->body.emplace_back(OwnedPtr<SynchronizedExpr>(new SynchronizedExpr()));
    syncBlock->body.emplace_back(OwnedPtr<ReturnExpr>(new ReturnExpr()));
    BreakpointsImpl::HandleBlockExit(result, syncBlock.get());

    auto returnBlock = OwnedPtr<Block>(new Block());
    returnBlock->body.emplace_back(OwnedPtr<ReturnExpr>(new ReturnExpr()));
    BreakpointsImpl::HandleBlockExit(result, returnBlock.get());

    // Exercise the HandleLambda/HandleFuncDecl/HandleReturnExpr early guard and Breakpoints invalid path.
    BreakpointsEnv env;
    BreakpointsImpl::Breakpoints(env.ast, result);
    HandleReturnExpr(result, env.ast);
    HandleLambda(result, env.ast);
    HandleFuncDecl(result, env.ast);

    ArkAST invalidAst{{"test.cj", ""}, nullptr, env.diag, nullptr, nullptr};
    BreakpointsImpl::Breakpoints(invalidAst, result);
}

// Copyright (c) Huawei Technologies Co., Ltd. 2026. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Language Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include <gtest/gtest.h>
#include <memory>

#include "cangjie/AST/Node.h"
#include "../../../../../src/json-rpc/Protocol.h"
#include "../../../../../src/languageserver/common/SyscapCheck.h"
#include "../../../../../src/languageserver/CompilerCangjieProject.h"
#include "../../../../../src/languageserver/capabilities/completion/CompletionImpl.h"

#include "capabilities/completion/CompletionEnv.h"

using namespace ark;
using namespace Cangjie;
using namespace Cangjie::AST;

namespace {
// Line/column/index literals used by the scenarios below (named for G.CNS.02).
constexpr int COL_4 = 4;
constexpr int COL_10 = 10;
constexpr int COL_50 = 50;
constexpr int COL_100 = 100;
constexpr int LINE_100 = 100;
} // namespace

namespace {
Position FarPos()
{
    return Position(0, LINE_100, COL_100);
}

template <typename T>
OwnedPtr<T> MakeNode2()
{
    return OwnedPtr<T>(new T());
}
}

TEST(CompletionEnvCoverageTest, DealMethodsRejectWrongNode)
{
    CompletionEnv env;
    auto wrong = OwnedPtr<InvalidExpr>(new InvalidExpr());
    Position pos = FarPos();
    env.DealFuncDecl(wrong.get(), pos);
    env.DealMainDecl(wrong.get(), pos);
    env.DealMacroDecl(wrong.get(), pos);
    env.DealMacroExpandDecl(wrong.get(), pos);
    env.DealMacroExpandExpr(wrong.get(), pos);
    env.DealPrimaryCtorDecl(wrong.get(), pos);
    env.DealLambdaExpr(wrong.get(), pos);
    env.DealClassDecl(wrong.get(), pos);
    env.DealStructDecl(wrong.get(), pos);
    env.DealInterfaceDecl(wrong.get(), pos);
    env.DealExtendDecl(wrong.get(), pos);
    env.DealEnumDecl(wrong.get(), pos);
    env.DealIfExpr(wrong.get(), pos);
    env.DealWhileExpr(wrong.get(), pos);
    env.DealDoWhileExpr(wrong.get(), pos);
    env.DealForInExpr(wrong.get(), pos);
    env.DealSynchronizedExpr(wrong.get(), pos);
    env.DealReturnExpr(wrong.get(), pos);
    env.DealTryExpr(wrong.get(), pos);
    env.DealFuncBody(wrong.get(), pos);
    env.DealVarDecl(wrong.get(), pos);
    env.DealVarWithPatternDecl(wrong.get(), pos);
    env.DealPropDecl(wrong.get(), pos);
    env.DealLetPatternDestructor(wrong.get(), pos);
    env.DealMatchExpr(wrong.get(), pos);
    env.DealMatchCase(wrong.get(), pos);
    env.DealTrailingClosureExpr(wrong.get(), pos);
    env.DealFuncParamList(wrong.get(), pos);
    env.DealGeneric(wrong.get(), pos);
    env.DealBlock(wrong.get(), pos);
    env.DealTuplePattern(wrong.get(), pos);
    env.DealEnumPattern(wrong.get(), pos);
    env.DealParenExpr(wrong.get(), pos);
    env.DealFuncArg(wrong.get(), pos);
    env.DealCallExpr(wrong.get(), pos);
    env.DealBinaryExpr(wrong.get(), pos);
    env.DealMemberAccess(wrong.get(), pos);
    env.DealRefExpr(wrong.get(), pos);
    env.DealTupleLit(wrong.get(), pos);
    env.DealSpawnExpr(wrong.get(), pos);
    env.DealPrimaryMemberParam(nullptr, false);
    auto typeAliasWrong = OwnedPtr<InvalidExpr>(new InvalidExpr());
    env.DealTypeAlias(typeAliasWrong.get());
}

template <typename T1, typename T2>
static void DealMethodsAcceptEmptyNodesPart1(T1 &env, T2 &pos)
{
    auto fd = MakeNode2<FuncDecl>();
    env.DealFuncDecl(fd.get(), pos);
    auto md = MakeNode2<MainDecl>();
    env.DealMainDecl(md.get(), pos);
    auto me = MakeNode2<MacroExpandDecl>();
    env.DealMacroExpandDecl(me.get(), pos);
    auto mx = MakeNode2<MacroExpandExpr>();
    env.DealMacroExpandExpr(mx.get(), pos);
    auto pc = MakeNode2<PrimaryCtorDecl>();
    env.DealPrimaryCtorDecl(pc.get(), pos);
    auto le = MakeNode2<LambdaExpr>();
    env.DealLambdaExpr(le.get(), pos);
    auto ifExpr = MakeNode2<IfExpr>();
    ifExpr->condExpr = OwnedPtr<Expr>(new InvalidExpr());
    env.DealIfExpr(ifExpr.get(), pos);
    auto whileExpr = MakeNode2<WhileExpr>();
    env.DealWhileExpr(whileExpr.get(), pos);
    auto doWhile = MakeNode2<DoWhileExpr>();
    env.DealDoWhileExpr(doWhile.get(), pos);
    auto forIn = MakeNode2<ForInExpr>();
    env.DealForInExpr(forIn.get(), pos);
    auto sync = MakeNode2<SynchronizedExpr>();
    env.DealSynchronizedExpr(sync.get(), pos);
    auto ret = MakeNode2<ReturnExpr>();
    env.DealReturnExpr(ret.get(), pos);
    auto tryExpr = MakeNode2<TryExpr>();
    env.DealTryExpr(tryExpr.get(), pos);
    auto fb = MakeNode2<FuncBody>();
    env.DealFuncBody(fb.get(), pos);
    auto vd = MakeNode2<VarDecl>();
    env.DealVarDecl(vd.get(), pos);
    auto vwp = MakeNode2<VarWithPatternDecl>();
    env.DealVarWithPatternDecl(vwp.get(), pos);
    auto prop1 = MakeNode2<PropDecl>();
    prop1->isVar = false;
    env.DealPropDecl(prop1.get(), pos);
    auto prop2 = MakeNode2<PropDecl>();
    prop2->isVar = true;
    env.DealPropDecl(prop2.get(), pos);
}

template <typename T1, typename T2, typename T3>
static void DealMethodsAcceptEmptyNodesPart2(T1 &env, T2 &pos, T3 &letPat)
{
    env.DealLetPatternDestructor(letPat.get(), pos);
    auto matchExpr = MakeNode2<MatchExpr>();
    env.DealMatchExpr(matchExpr.get(), pos);
    auto matchCase = MakeNode2<MatchCase>();
    env.DealMatchCase(matchCase.get(), pos);
    auto trailing = MakeNode2<TrailingClosureExpr>();
    env.DealTrailingClosureExpr(trailing.get(), pos);
    auto paramList = MakeNode2<FuncParamList>();
    env.DealFuncParamList(paramList.get(), pos);
    auto generic = MakeNode2<Generic>();
    env.DealGeneric(generic.get(), pos);
    auto block = MakeNode2<Block>();
    env.DealBlock(block.get(), pos);
    auto tuplePat = MakeNode2<TuplePattern>();
    env.DealTuplePattern(tuplePat.get(), pos);
    auto enumPat = MakeNode2<EnumPattern>();
    env.DealEnumPattern(enumPat.get(), pos);
    auto paren = MakeNode2<ParenExpr>();
    env.DealParenExpr(paren.get(), pos);
    auto farg = MakeNode2<FuncArg>();
    env.DealFuncArg(farg.get(), pos);
    auto call = MakeNode2<CallExpr>();
    env.DealCallExpr(call.get(), pos);
    auto binary = MakeNode2<BinaryExpr>();
    env.DealBinaryExpr(binary.get(), pos);
    auto ma = MakeNode2<MemberAccess>();
    env.DealMemberAccess(ma.get(), pos);
    auto re = MakeNode2<RefExpr>();
    env.DealRefExpr(re.get(), pos);
    auto tupleLit = MakeNode2<TupleLit>();
    env.DealTupleLit(tupleLit.get(), pos);
    auto spawn = MakeNode2<SpawnExpr>();
    env.DealSpawnExpr(spawn.get(), pos);
    env.DealPrimaryMemberParam(nullptr, true);
    auto typeAlias = MakeNode2<TypeAliasDecl>();
    env.DealTypeAlias(typeAlias.get());
}

TEST(CompletionEnvCoverageTest, DealMethodsAcceptEmptyNodes)
{
    CompletionEnv env;
    Position pos = FarPos();
    auto letPat = MakeNode2<LetPatternDestructor>();
    DealMethodsAcceptEmptyNodesPart1(env, pos);
    DealMethodsAcceptEmptyNodesPart2(env, pos, letPat);
}

TEST(CompletionEnvCoverageTest, FilterAndMiscEdges)
{
    CompletionEnv env;
    env.SetValue(FILTER::IS_THIS, true);
    EXPECT_TRUE(env.GetValue(FILTER::IS_THIS));
    env.SetValue(FILTER::IS_THIS, false);
    EXPECT_FALSE(env.GetValue(FILTER::IS_THIS));
    env.AddVArrayItem();
    CompletionResult result;
    env.OutputResult(result);
    EXPECT_FALSE(result.completions.empty());
}

template <typename T1, typename T2, typename T3, typename T4, typename T5, typename T6>
static void DealChildNodeEdgesPart1(T1 &env, T2 &pos, T3 &inner, T4 &fb, T5 &mc, T6 &mcEnum)
{
    fb->paramLists.push_back(MakeNode2<FuncParamList>());
    fb->generic = MakeNode2<Generic>();
    fb->body = MakeNode2<Block>();
    env.DealFuncBody(fb.get(), pos);
    auto vd = MakeNode2<VarDecl>();
    vd->initializer = inner();
    env.DealVarDecl(vd.get(), pos);
    auto vwp = MakeNode2<VarWithPatternDecl>();
    vwp->initializer = inner();
    env.DealVarWithPatternDecl(vwp.get(), pos);
    auto prop = MakeNode2<PropDecl>();
    prop->isVar = true;
    prop->setters.push_back(OwnedPtr<FuncDecl>(new FuncDecl()));
    env.DealPropDecl(prop.get(), pos);
    auto lpd = MakeNode2<LetPatternDestructor>();
    auto ep = MakeNode2<EnumPattern>();
    ep->patterns.push_back(MakeNode2<ConstPattern>());
    lpd->patterns.push_back(OwnedPtr<Pattern>(new EnumPattern()));
    lpd->patterns.push_back(OwnedPtr<Pattern>(new TuplePattern()));
    lpd->patterns.push_back(std::move(ep));
    env.DealLetPatternDestructor(lpd.get(), pos);
    mc->patterns.push_back(MakeNode2<ConstPattern>());
    mc->patterns.push_back(MakeNode2<TuplePattern>());
    mcEnum->patterns.push_back(nullptr);
    mcEnum->patterns.push_back(MakeNode2<ConstPattern>());
    mc->patterns.push_back(std::move(mcEnum));
    mc->exprOrDecls = OwnedPtr<Block>(new Block());
}

template <typename T1, typename T2, typename T3, typename T4, typename T5, typename T6>
static void DealChildNodeEdgesPart2(T1 &env, T2 &pos, T3 &makeSpan, T4 &inner, T5 &mc, T6 &ep2)
{
    makeSpan(mc->exprOrDecls.get(), Position(0, 1, 1), Position(0, 1, COL_10));
    env.DealMatchCase(mc.get(), pos);
    auto tc = MakeNode2<TrailingClosureExpr>();
    tc->expr = inner();
    tc->lambda = MakeNode2<LambdaExpr>();
    env.DealTrailingClosureExpr(tc.get(), pos);
    auto fpl = MakeNode2<FuncParamList>();
    fpl->params.push_back(nullptr);
    auto fp = MakeNode2<FuncParam>();
    fp->commaPos = Position(0, 1, COL_4);
    makeSpan(fp.get(), Position(0, 1, 1), Position(0, 1, COL_10));
    fpl->params.push_back(std::move(fp));
    env.DealFuncParamList(fpl.get(), Position(0, 1, COL_50));
    auto fpl2 = MakeNode2<FuncParamList>();
    fpl2->begin = Position(0, 1, 1);
    fpl2->end = Position(0, 1, COL_10);
    fpl2->params.push_back(nullptr);
    auto fp2 = MakeNode2<FuncParam>();
    fp2->commaPos = Position(0, 1, COL_4);
    makeSpan(fp2.get(), Position(0, 1, 1), Position(0, 1, COL_10));
    fpl2->params.push_back(std::move(fp2));
    env.DealFuncParamList(fpl2.get(), pos);
    auto generic = MakeNode2<Generic>();
    generic->typeParameters.push_back(nullptr);
    auto gpd = MakeNode2<GenericParamDecl>();
    makeSpan(gpd.get(), Position(0, 1, 1), Position(0, 1, COL_10));
    generic->typeParameters.push_back(std::move(gpd));
    generic->genericConstraints.push_back(nullptr);
    auto gc = MakeNode2<GenericConstraint>();
    makeSpan(gc.get(), Position(0, 1, 1), Position(0, 1, COL_10));
    generic->genericConstraints.push_back(std::move(gc));
    env.DealGeneric(generic.get(), pos);
    auto block = MakeNode2<Block>();
    block->body.push_back(nullptr);
    block->body.push_back(inner());
    env.DealBlock(block.get(), pos);
    auto tp = MakeNode2<TuplePattern>();
    tp->patterns.push_back(nullptr);
    tp->patterns.push_back(MakeNode2<ConstPattern>());
    env.DealTuplePattern(tp.get(), pos);
    ep2->patterns.push_back(nullptr);
}

template <typename T1, typename T2, typename T3, typename T4>
static void DealChildNodeEdgesPart3(T1 &env, T2 &pos, T3 &inner, T4 &ep2)
{
    ep2->patterns.push_back(MakeNode2<ConstPattern>());
    env.DealEnumPattern(ep2.get(), pos);
    auto paren = MakeNode2<ParenExpr>();
    paren->expr = inner();
    env.DealParenExpr(paren.get(), pos);
    auto farg = MakeNode2<FuncArg>();
    farg->expr = inner();
    env.DealFuncArg(farg.get(), pos);
    auto call = MakeNode2<CallExpr>();
    call->baseFunc = OwnedPtr<Expr>(inner().release());
    call->args.push_back(nullptr);
    call->args.push_back(OwnedPtr<FuncArg>(MakeNode2<FuncArg>().release()));
    env.DealCallExpr(call.get(), pos);
    auto bin = MakeNode2<BinaryExpr>();
    bin->leftExpr = inner();
    env.DealBinaryExpr(bin.get(), pos);
    auto bin2 = MakeNode2<BinaryExpr>();
    bin2->rightExpr = inner();
    env.DealBinaryExpr(bin2.get(), pos);
    auto ma = MakeNode2<MemberAccess>();
    ma->baseExpr = OwnedPtr<Expr>(inner().release());
    env.DealMemberAccess(ma.get(), pos);
    auto re = MakeNode2<RefExpr>();
    env.DealRefExpr(re.get(), pos);
    auto tl = MakeNode2<TupleLit>();
    tl->children.push_back(nullptr);
    tl->children.push_back(OwnedPtr<Expr>(inner().release()));
    env.DealTupleLit(tl.get(), pos);
    auto spawn = MakeNode2<SpawnExpr>();
    spawn->task = OwnedPtr<Expr>(new LambdaExpr());
    env.DealSpawnExpr(spawn.get(), pos);
    auto ext = MakeNode2<ExtendDecl>();
    env.DealExtendDecl(ext.get(), pos);
    auto en = MakeNode2<EnumDecl>();
    env.DealEnumDecl(en.get(), pos);
}

TEST(CompletionEnvCoverageTest, DealChildNodeEdges)
{
    CompletionEnv env;
    Position pos(0, 1, 5);
    auto makeSpan = [](Node *n, Position b, Position e) {
        n->begin = b;
        n->end = e;
        return n;
    };
auto inner = [&makeSpan]() {
        auto n = MakeNode2<InvalidExpr>();
        makeSpan(n.get(), Position(0, 1, 1), Position(0, 1, COL_10));
        return n;
    };
    auto fb = MakeNode2<FuncBody>();
    auto mc = MakeNode2<MatchCase>();
    auto mcEnum = MakeNode2<EnumPattern>();
    auto ep2 = MakeNode2<EnumPattern>();
    DealChildNodeEdgesPart1(env, pos, inner, fb, mc, mcEnum);
    DealChildNodeEdgesPart2(env, pos, makeSpan, inner, mc, ep2);
    DealChildNodeEdgesPart3(env, pos, inner, ep2);
}

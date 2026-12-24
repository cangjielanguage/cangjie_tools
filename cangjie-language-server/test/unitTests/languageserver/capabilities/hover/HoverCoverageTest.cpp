// Copyright (c) Huawei Technologies Co., Ltd. 2026. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <vector>

#include "ArkAST.h"
#include "CompilerCangjieProject.h"
#include "common/ItemResolverUtil.h"
#include "common/Utils.h"
#include "logger/Logger.h"
#include "cangjie/AST/Searcher.h"
#include "cangjie/Basic/Match.h"
#include "capabilities/hover/HoverImpl.h"

using namespace ark;
using namespace Cangjie;
using namespace Cangjie::AST;

namespace {
// Line/column/index literals used by the scenarios below (named for G.CNS.02).
constexpr int COMMENT_KIND_99 = 99;
} // namespace

namespace {
template <typename T> OwnedPtr<T> MakeNode()
{
    return OwnedPtr<T>(new T());
}

class HoverCoverageTest : public ::testing::Test {
};
} // namespace

TEST_F(HoverCoverageTest, TrimSpaceAndRemoveHelpers)
{
    std::string s;
    HoverImpl::TrimSpaceAndTab(s);
    EXPECT_TRUE(s.empty());

    s = " \t\r";
    HoverImpl::TrimSpaceAndTab(s);
    EXPECT_TRUE(s.empty());

    s = "\u3000abc\u3000";
    HoverImpl::TrimSpaceAndTab(s);
    EXPECT_EQ(s, "abc");

    s = "  a b\t\r";
    HoverImpl::TrimSpaceAndTab(s);
    EXPECT_EQ(s, "a b");

    s = "\u3000\u3000 x \u3000";
    HoverImpl::TrimSpaceAndTab(s);
    EXPECT_EQ(s, "x");

    std::string result;
    HoverImpl::RemoveStar("* first\n * second\nplain\n *", result);
    EXPECT_EQ(result, "first\nsecond\nplain\n");

    result.clear();
    HoverImpl::RemoveStar("*noSpace", result);
    EXPECT_EQ(result, "noSpace");

    std::vector<std::string> lines;
    size_t minIndent = 0;
    HoverImpl::RemoveAboveBlank("  a\n\tb\n   \n", lines, minIndent);
    EXPECT_EQ(lines.size(), 3u);
    EXPECT_EQ(minIndent, 1u);

    lines.clear();
    HoverImpl::RemoveAboveBlank("", lines, minIndent);
    EXPECT_TRUE(lines.empty());
    EXPECT_EQ(minIndent, std::string::npos);

    result.clear();
    HoverImpl::RemoveBlankAndStar("  * a\n    * b   \n", result);
    EXPECT_NE(result, "");

    result.clear();
    HoverImpl::RemoveBlankAndStar("  \n\t\n", result);
    EXPECT_EQ(result, "  \n");
}

TEST_F(HoverCoverageTest, ResolveCommentScenarios)
{
    EXPECT_EQ(HoverImpl::ResolveComment("", ark::CommentKind::LINE_COMMENT), "");
    EXPECT_EQ(HoverImpl::ResolveComment("plain", ark::CommentKind::NO_COMMENT), "");
    EXPECT_EQ(HoverImpl::ResolveComment("plain", static_cast<ark::CommentKind>(COMMENT_KIND_99)), "");

    EXPECT_EQ(HoverImpl::ResolveComment("//  hello  ", ark::CommentKind::LINE_COMMENT), "hello");
    EXPECT_EQ(HoverImpl::ResolveComment("no marker", ark::CommentKind::LINE_COMMENT), "no marker");

    EXPECT_EQ(HoverImpl::ResolveComment("/*\n * a\n * b\n */", ark::CommentKind::BLOCK_COMMENT),
        "\na\nb\n");
    EXPECT_EQ(HoverImpl::ResolveComment("/**/", ark::CommentKind::BLOCK_COMMENT), "/**/");
    EXPECT_EQ(HoverImpl::ResolveComment("/* short */", ark::CommentKind::BLOCK_COMMENT), "short");
    EXPECT_EQ(HoverImpl::ResolveComment("/*missing end", ark::CommentKind::BLOCK_COMMENT), "/*missing end");
    EXPECT_EQ(HoverImpl::ResolveComment("no start*/", ark::CommentKind::BLOCK_COMMENT), "no start*/");

    EXPECT_EQ(HoverImpl::ResolveComment("/**\n * doc line\n */", ark::CommentKind::DOC_COMMENT), "\ndoc line\n");
    EXPECT_EQ(HoverImpl::ResolveComment("/**/", ark::CommentKind::DOC_COMMENT), "/**/");
    EXPECT_EQ(HoverImpl::ResolveComment("/** missing", ark::CommentKind::DOC_COMMENT), "/** missing");
    EXPECT_EQ(HoverImpl::ResolveComment("missing */", ark::CommentKind::DOC_COMMENT), "missing */");
}

TEST_F(HoverCoverageTest, GetRealDeclScenarios)
{
    auto param = MakeNode<FuncParam>();
    auto var = MakeNode<VarDecl>();
    auto func = MakeNode<FuncDecl>();
    std::vector<Ptr<Decl>> decls = {param.get(), var.get()};
    EXPECT_EQ(HoverImpl::GetRealDecl(decls), var.get());

    std::vector<Ptr<Decl>> funcDecls = {func.get()};
    EXPECT_EQ(HoverImpl::GetRealDecl(funcDecls), func.get());

    std::vector<Ptr<Decl>> paramOnly = {param.get()};
    EXPECT_EQ(HoverImpl::GetRealDecl(paramOnly), param.get());
}

TEST_F(HoverCoverageTest, BuildFuncDeclSignatureScenarios)
{
    FuncDecl fd;
    fd.identifier = "foo";
    EXPECT_EQ(HoverImpl::BuildFuncDeclSignature(&fd), "foo");

    fd.funcBody = MakeNode<FuncBody>();
    EXPECT_EQ(HoverImpl::BuildFuncDeclSignature(&fd), "foo");

    fd.funcBody->paramLists.push_back(OwnedPtr<FuncParamList>());
    EXPECT_EQ(HoverImpl::BuildFuncDeclSignature(&fd), "foo");

    fd.funcBody->paramLists[0] = MakeNode<FuncParamList>();
    auto generic = MakeNode<Generic>();
    auto t1 = MakeNode<GenericParamDecl>();
    t1->identifier = "T";
    auto t2 = MakeNode<GenericParamDecl>();
    t2->identifier = "U";
    generic->typeParameters.push_back(std::move(t1));
    generic->typeParameters.push_back(std::move(t2));
    fd.funcBody->generic = std::move(generic);

    auto p1 = MakeNode<FuncParam>();
    auto p1Type = MakeNode<RefType>();
    p1->type = std::move(p1Type);
    auto p2 = MakeNode<FuncParam>();
    p2->SetTy(ModalTy{DataTy{new PrimitiveTy(TypeKind::TYPE_INT32)}});
    auto p3 = MakeNode<FuncParam>();
    fd.funcBody->paramLists[0]->params.push_back(std::move(p1));
    fd.funcBody->paramLists[0]->params.push_back(std::move(p2));
    fd.funcBody->paramLists[0]->params.push_back(std::move(p3));

    const std::string sig = HoverImpl::BuildFuncDeclSignature(&fd);
    EXPECT_EQ(sig.rfind("foo<T, U>(", 0), 0u);
    EXPECT_EQ(sig.back(), ')');
}

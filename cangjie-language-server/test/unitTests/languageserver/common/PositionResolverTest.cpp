// Copyright (c) Huawei Technologies Co., Ltd. 2026. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include "PositionResolver.h"

#include "gtest/gtest.h"

using namespace Cangjie;
using namespace Cangjie::AST;

namespace {
// Line/column/index literals used by the scenarios below (named for G.CNS.02).
constexpr int COL_2 = 2;
constexpr int COL_3 = 3;
constexpr int COL_6 = 6;
constexpr int COL_12 = 12;
constexpr int COL_13 = 13;
constexpr int COL_14 = 14;
constexpr int COL_15 = 15;
constexpr int COL_16 = 16;
constexpr int COL_17 = 17;
constexpr int LINE_2 = 2;
constexpr int LINE_3 = 3;
constexpr int LINE_4 = 4;
constexpr int LINE_5 = 5;
constexpr int VALUE_2 = 2;
constexpr int VALUE_3 = 3;
constexpr int VALUE_4 = 4;
constexpr int VALUE_6 = 6;
} // namespace

namespace ark {
namespace {
class FakeNode : public Node {
public:
    FakeNode() : Node(ASTKind::DECL) {}
};

Token MakeStringToken(const std::string &value, int beginColumn)
{
    Position begin{1, 1, beginColumn};
    Position end{1, 1, beginColumn + static_cast<int>(value.size()) + 2};
    return Token(TokenKind::STRING_LITERAL, value, begin, end);
}

TEST(PositionResolverTest, ConvertsPositionAtUnicodeInterpolationStartInBothDirections)
{
    auto token = MakeStringToken("${清风明月}", 10);
    std::vector<Token> tokens{token};
    FakeNode node;

    Position astPosition{1, 1, 13};
    PositionUTF8ToIDE(tokens, astPosition, node);
    EXPECT_EQ(astPosition.column, COL_13);

    Position idePosition{1, 1, 13};
    PositionIDEToUTF8(tokens, idePosition, node);
    EXPECT_EQ(idePosition.column, COL_13);
}

TEST(PositionResolverTest, ConvertsPositionInsideUnicodeInterpolationInBothDirections)
{
    auto token = MakeStringToken("${清风明月}", 10);
    std::vector<Token> tokens{token};
    FakeNode node;

    Position astPosition{1, 1, 16};
    PositionUTF8ToIDE(tokens, astPosition, node);
    EXPECT_EQ(astPosition.column, COL_14);

    Position idePosition{1, 1, 14};
    PositionIDEToUTF8(tokens, idePosition, node);
    EXPECT_EQ(idePosition.column, COL_16);
}

TEST(PositionResolverTest, ConvertsUnicodeInterpolationAfterSupplementaryCharacter)
{
    auto token = MakeStringToken("😀${清风明月}", 10);
    std::vector<Token> tokens{token};
    FakeNode node;

    Position astPosition{1, 1, 17};
    PositionUTF8ToIDE(tokens, astPosition, node);
    EXPECT_EQ(astPosition.column, COL_15);

    Position idePosition{1, 1, 15};
    PositionIDEToUTF8(tokens, idePosition, node);
    EXPECT_EQ(idePosition.column, COL_17);
}

TEST(PositionResolverTest, DoesNotApplyLiteralDelimiterOffsetToIdentifier)
{
    Position begin{1, 1, 10};
    Position end{1, 1, 22};
    Token token(TokenKind::IDENTIFIER, "清风明月", begin, end);
    std::vector<Token> tokens{token};
    FakeNode node;

    Position astPosition{1, 1, 16};
    PositionUTF8ToIDE(tokens, astPosition, node);
    EXPECT_EQ(astPosition.column, COL_12);

    Position idePosition{1, 1, 12};
    PositionIDEToUTF8(tokens, idePosition, node);
    EXPECT_EQ(idePosition.column, COL_16);
}
TEST(PositionResolverTest, Utf8ConversionAndInvalidInputEdges)
{
    EXPECT_TRUE(IsUTF8("abc"));
    EXPECT_TRUE(IsUTF8("中"));
    EXPECT_TRUE(IsUTF8("😀"));
    EXPECT_FALSE(IsUTF8(std::string("\x80", 1)));
    EXPECT_FALSE(IsUTF8(std::string("\xC2", 1)));
    EXPECT_FALSE(IsUTF8(std::string("\xC2\x20", VALUE_2)));
    EXPECT_FALSE(IsUTF8(std::string("\xE4\xB8", VALUE_2)));
    EXPECT_FALSE(IsUTF8(std::string("\xED\xA0\x80", VALUE_3)));
    EXPECT_FALSE(IsUTF8(std::string("\xF8\x88\x80\x80", VALUE_4)));
    EXPECT_FALSE(IsUTF8(std::string("\xF0\x9F\x98", VALUE_3)));

    EXPECT_TRUE(UTF8ToChar32("").empty());
    EXPECT_EQ(UTF8ToChar32("abc").size(), 3u);
    EXPECT_TRUE(UTF8ToChar32(std::string("\xFF", 1)).empty());

    EXPECT_EQ(Char32ToUTF8(U"abc"), "abc");
    EXPECT_EQ(Char32ToUTF8(std::u32string{static_cast<char32_t>(0xD800)}), "");
}

template <typename T1>
static void TokenLineSearchAndPositionHelpersPart1(T1 &empty)
{
    EXPECT_EQ(GetFirstTokenOnCurLine(empty, 1), -1);
    EXPECT_EQ(GetLastTokenOnCurLine(empty, 1), -1);
    Token t1(TokenKind::IDENTIFIER, "a", Position{1, 2, 1}, Position{1, 2, 2});
    Token t2(TokenKind::IDENTIFIER, "b", Position{1, 4, 1}, Position{1, 4, 2});
    std::vector<Token> tokens{t1, t2};
    EXPECT_EQ(GetFirstTokenOnCurLine(tokens, LINE_2), 0);
    EXPECT_EQ(GetFirstTokenOnCurLine(tokens, 1), -1);
    EXPECT_EQ(GetFirstTokenOnCurLine(tokens, LINE_3), -1);
    EXPECT_EQ(GetLastTokenOnCurLine(tokens, LINE_4), 1);
    EXPECT_EQ(GetLastTokenOnCurLine(tokens, LINE_3), -1);
    EXPECT_EQ(GetLastTokenOnCurLine(tokens, LINE_5), -1);
    Position zeroLine{1, 0, 5};
    EXPECT_EQ(TransformFromChar2IDE(zeroLine).line, 0);
    Position zeroCol{1, 2, 0};
    EXPECT_EQ(TransformFromChar2IDE(zeroCol).column, 0);
    Range r = TransformFromIDE2Char(Range{Position{1, 2, 3}, Position{1, 4, 5}});
    EXPECT_EQ(r.start.line, LINE_3);
    EXPECT_EQ(r.end.column, COL_6);
    Token multi(TokenKind::MULTILINE_STRING, "a\nb", Position{1, 1, 1}, Position{1, 3, 2});
    EXPECT_TRUE(PositionInCurToken(LINE_2, 1, multi));
    EXPECT_FALSE(PositionInCurToken(LINE_4, 1, multi));
    EXPECT_FALSE(PositionInCurToken(1, 1, t1));
    EXPECT_TRUE(PositionInCurToken(LINE_2, 1, t1));
    EXPECT_FALSE(PositionInCurToken(LINE_2, COL_3, t1));
    std::string lastString;
    EXPECT_EQ(LineOfCommentEnd(multi, lastString), VALUE_3);
    EXPECT_EQ(lastString, "b");
    Token comment(TokenKind::COMMENT, "x\ny", Position{1, 5, 1}, Position{1, 6, 2});
    EXPECT_EQ(LineOfCommentEnd(comment, lastString), VALUE_6);
    EXPECT_EQ(lastString, "y");
    EXPECT_TRUE(IsMultiLine(comment));
    EXPECT_TRUE(IsMultiLine(multi));
    EXPECT_FALSE(IsMultiLine(t1));
    Token unicodeMulti(TokenKind::MULTILINE_STRING, "a\n中文", Position{1, 1, 1}, Position{1, 3, 7});
    std::vector<Token> multiTokens{unicodeMulti};
    EXPECT_EQ(RedundantCharacterOfMultiLineString(multiTokens, Position{1, 3, 1}, -1), 0);
    EXPECT_EQ(RedundantCharacterOfMultiLineString(multiTokens, Position{1, 3, 1}, 0), VALUE_4);
    EXPECT_EQ(RedundantCharacterOfMultiLineString(multiTokens, Position{1, 2, 1}, 0), 0);
}

template <typename T1, typename T2, typename T3>
static void TokenLineSearchAndPositionHelpersPart2(T1 &empty, T2 &badTokens, T3 &node)
{
    Position badPos{1, 1, 2};
    PositionUTF8ToIDE(badTokens, badPos, node);
    EXPECT_EQ(badPos.column, COL_2);
    Position badIdePos{1, 1, 2};
    PositionIDEToUTF8(badTokens, badIdePos, node);
    EXPECT_EQ(badIdePos.column, COL_2);
    Position emptyPos{1, 1, 2};
    PositionUTF8ToIDE(empty, emptyPos, node);
    EXPECT_EQ(emptyPos.column, COL_2);
    Position emptyIdePos{1, 1, 2};
    PositionIDEToUTF8(empty, emptyIdePos, node);
    EXPECT_EQ(emptyIdePos.column, COL_2);
    Token prevComment(TokenKind::COMMENT, "x", Position{1, 1, 1}, Position{1, 2, 2});
    Token ident(TokenKind::IDENTIFIER, "abc", Position{1, 2, 1}, Position{1, 2, 4});
    std::vector<Token> mixed{prevComment, ident};
    Position p{1, 2, 2};
    PositionUTF8ToIDE(mixed, p, node);
    EXPECT_EQ(p.column, COL_2);
    Position p2{1, 2, 2};
    PositionIDEToUTF8(mixed, p2, node);
    EXPECT_EQ(p2.column, COL_2);
}

TEST(PositionResolverTest, TokenLineSearchAndPositionHelpers)
{
    std::vector<Token> empty;
    Token bad(TokenKind::IDENTIFIER, std::string("\xFF", 1), Position{1, 1, 1}, Position{1, 1, 4});
    std::vector<Token> badTokens{bad};
    FakeNode node;
    TokenLineSearchAndPositionHelpersPart1(empty);
    TokenLineSearchAndPositionHelpersPart2(empty, badTokens, node);
}
} // namespace
} // namespace ark

// Copyright (c) Huawei Technologies Co., Ltd. 2026. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Language Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include "capabilities/refactor/tweaks/ExtractInterface.h"
#include "capabilities/refactor/TweakUtils.h"
#include "gtest/gtest.h"
#include <memory>
#include <optional>
#include <string>

using namespace ark;
using namespace Cangjie;
using namespace Cangjie::AST;

namespace {
// Line/column/index literals used by the scenarios below (named for G.CNS.02).
constexpr int COL_5 = 5;
constexpr int COL_7 = 7;
constexpr int COL_8 = 8;
constexpr int COL_9 = 9;
constexpr int COL_10 = 10;
constexpr int LINE_2 = 2;
constexpr int LINE_9 = 9;
constexpr int VALUE_8 = 8;
} // namespace

namespace ark {
enum class TargetKind {
    CLASS,
    STRUCT,
    INTERFACE,
    ENUM,
    EXTEND
};

struct TargetDecl {
    TargetKind kind;
    Cangjie::AST::InheritableDecl *inheritableDecl = nullptr;
    Cangjie::AST::ClassDecl *classDecl = nullptr;
    Cangjie::AST::StructDecl *structDecl = nullptr;
    Cangjie::AST::InterfaceDecl *interfaceDecl = nullptr;
    Cangjie::AST::EnumDecl *enumDecl = nullptr;
    Cangjie::AST::ExtendDecl *extendDecl = nullptr;
    std::string name;
};

std::optional<TextEdit> BuildInternalToPublicEdit(const FuncDecl &func, SourceManager *sm);
std::optional<TextEdit> BuildDefaultVisibilityToPublicEdit(const FuncDecl &func, SourceManager *sm);
std::optional<TextEdit> BuildRedefStaticOrderEdit(const FuncDecl &func, SourceManager *sm);
std::optional<TextEdit> BuildRemoveVisibilityEdit(const FuncDecl &func, SourceManager *sm);
std::optional<TextEdit> BuildOverrideBeforeFuncEdit(const FuncDecl &func, SourceManager *sm);
std::optional<TextEdit> BuildRedefAfterStaticEdit(const FuncDecl &func, SourceManager *sm);
std::optional<Cangjie::Position> FindHeaderClauseInsertPosition(const Cangjie::AST::Decl &decl,
    SourceManager *sm);
TextEdit BuildInsertAtDeclTail(const Cangjie::AST::Decl &decl, SourceManager *sm,
    const std::string &appendText);
std::optional<TargetDecl> BuildClassTargetDecl(Cangjie::AST::ClassDecl *decl);
std::optional<TargetDecl> BuildStructTargetDecl(Cangjie::AST::StructDecl *decl);
std::optional<TargetDecl> BuildInterfaceTargetDecl(Cangjie::AST::InterfaceDecl *decl);
std::optional<TargetDecl> BuildEnumTargetDecl(Cangjie::AST::EnumDecl *decl);
std::string ResolveTargetGenericParams(const TargetDecl &target);
std::string ResolveTargetGenericWhereClause(const TargetDecl &target, SourceManager *sm);

struct InterfaceInfo {
    struct MemberMeta {
        std::string signature;
        bool isStatic = false;
        bool isMut = false;
        bool isOperator = false;
        bool isOverride = false;
        std::string visibility;
    };

    std::string name;
    std::string genericParams;
    std::string genericWhereClause;
    std::vector<std::string> inheritedTypes;
    std::vector<std::string> members;
    std::vector<MemberMeta> metas;
    std::unordered_map<std::string, std::string> implBodies;
    std::unordered_map<std::string, std::string> memberComments;
};

std::string ToSnakeCaseFileName(const std::string &name);
std::string ResolveTargetFilePath(const std::string &targetPath, const std::string &interfaceName);
std::optional<Range> GetTypeReferenceRange(const Type &type);
std::unordered_set<std::string> BuildAllowedMemberNames(const std::vector<std::string> &members);
bool IsSameSelectedTypeReference(const Location &lhs, const Location &rhs);
std::optional<std::string> ParseInheritedMemberSignature(const std::string &signature);
std::string NormalizeTypeNameForCompare(std::string name);
std::unordered_set<std::string> ParseSelectedInheritedMemberTypes(
    const std::unordered_set<std::string> &chosen);
std::string BuildInterfaceHeaderText(const InterfaceInfo &info, const std::string &packageName);
std::string BuildInterfaceMemberHeader(const std::string &member, const InterfaceInfo::MemberMeta *meta);
void AppendInterfaceMemberText(std::string &text, const InterfaceInfo &info, const std::string &member,
    const InterfaceInfo::MemberMeta *meta, bool withMethodBodies);
std::string BuildInterfaceDeclText(const InterfaceInfo &info, const std::string &packageName,
    bool withMethodBodies);
std::string ResolveFuncSignature(const FuncDecl &func, SourceManager *sm);
} // namespace ark

namespace {
template <typename T> OwnedPtr<T> MakeOwner()
{
    return OwnedPtr<T>(new T());
}

struct SourceLines {
    SourceManager sm;
    unsigned int fileId = 0;

    SourceLines()
    {
        std::string content =
            "public static func foo()\n"              // 1
            "public func bar()\n"                      // 2
            "func baz()\n"                             // 3
            "internal func internalFn()\n"             // 4
            "override public func ov()\n"              // 5
            "static func st()\n"                       // 6
            "protected func pro()\n"                   // 7
            "private func pri()\n"                     // 8
            "public redef static func rs()\n"          // 9
            "public static redef func sr()\n"          // 10
            "operator func + (a: Int64): Int64\n"      // 11
            "public operator func - (a: Int64): Int64\n" // 12
            "override func of()\n"                     // 13
            "redef func rf()\n"                        // 14
            "redef static func srf()\n"                // 15
            "func longname()\n"                        // 16
            "public internal private func multi()\n"   // 17
            "public\tfunc tabbed()\n"                  // 18
            "redef static   func spaced()\n"           // 19
            "static   func stspaced()\n"               // 20
            "func override ov2()\n"                    // 21
            "func redef rf2()\n"                       // 22
            "func static st2()\n"                      // 23
            "public foo\n"                             // 24
            "class Box<T>   where T <: ToString {}\n"  // 25
            "class Box2<T> where T <: ToString, U <: Equatable<U> {}\n" // 26
            "class Empty {}\n"                         // 27
            "    where T <: ToString {}\n"             // 28
            "class Tail   \n"                          // 29
            "\n"                                       // 30
            "public internal func comb()\n";           // 31
        fileId = sm.AddSource("extract_helper.cj", content);
    }

    OwnedPtr<FuncDecl> MakeFunc(int line, const std::string &header, const std::string &name,
        bool withIdentifier = true)
    {
        auto func = MakeOwner<FuncDecl>();
        func->begin = {fileId, line, 1};
        int col = static_cast<int>(header.size() + 1);
        if (withIdentifier) {
            func->identifier = SrcIdentifier(name, {fileId, line, col},
                {fileId, line, col + static_cast<int>(name.size())}, false);
        }
        return func;
    }
};
} // namespace

template <typename T1, typename T2>
static void VisibilityTokenEditsCoverAllBranchesPart1(T1 &src, T2 &sm)
{
    auto publicStatic = src.MakeFunc(1, "public static func ", "foo");
    EXPECT_FALSE(BuildDefaultVisibilityToPublicEdit(*publicStatic, sm).has_value());
    EXPECT_FALSE(BuildDefaultVisibilityToPublicEdit(*publicStatic, nullptr).has_value());
    EXPECT_FALSE(BuildRemoveVisibilityEdit(*publicStatic, nullptr).has_value());
    EXPECT_TRUE(BuildRemoveVisibilityEdit(*publicStatic, sm).has_value());
    EXPECT_TRUE(BuildOverrideBeforeFuncEdit(*publicStatic, sm).has_value());
    EXPECT_FALSE(BuildOverrideBeforeFuncEdit(*publicStatic, nullptr).has_value());
    EXPECT_FALSE(BuildRedefAfterStaticEdit(*publicStatic, nullptr).has_value());
    EXPECT_TRUE(BuildRedefAfterStaticEdit(*publicStatic, sm).has_value());
    EXPECT_FALSE(BuildRedefStaticOrderEdit(*publicStatic, sm).has_value());
    auto publicBar = src.MakeFunc(2, "public func ", "bar");
    EXPECT_FALSE(BuildDefaultVisibilityToPublicEdit(*publicBar, sm).has_value());
    EXPECT_FALSE(BuildDefaultVisibilityToPublicEdit(*publicBar, nullptr).has_value());
    EXPECT_FALSE(BuildRedefStaticOrderEdit(*publicBar, nullptr).has_value());
    auto plainBaz = src.MakeFunc(3, "func ", "baz");
    EXPECT_TRUE(BuildDefaultVisibilityToPublicEdit(*plainBaz, sm).has_value());
    EXPECT_FALSE(BuildRemoveVisibilityEdit(*plainBaz, sm).has_value());
    EXPECT_FALSE(BuildRedefStaticOrderEdit(*plainBaz, sm).has_value());
    EXPECT_TRUE(BuildOverrideBeforeFuncEdit(*plainBaz, sm).has_value());
    EXPECT_FALSE(BuildRedefAfterStaticEdit(*plainBaz, sm).has_value());
    auto internalFn = src.MakeFunc(4, "internal func ", "internalFn");
    internalFn->EnableAttr(Attribute::INTERNAL);
    EXPECT_TRUE(BuildInternalToPublicEdit(*internalFn, sm).has_value());
    EXPECT_FALSE(BuildInternalToPublicEdit(*internalFn, nullptr).has_value());
    EXPECT_FALSE(BuildDefaultVisibilityToPublicEdit(*internalFn, sm).has_value());
    EXPECT_TRUE(BuildRemoveVisibilityEdit(*internalFn, sm).has_value());
    FuncDecl notInternal;
    EXPECT_FALSE(BuildInternalToPublicEdit(notInternal, sm).has_value());
    auto overridePublic = src.MakeFunc(5, "override public func ", "ov");
    EXPECT_FALSE(BuildDefaultVisibilityToPublicEdit(*overridePublic, sm).has_value());
    EXPECT_FALSE(BuildOverrideBeforeFuncEdit(*overridePublic, sm).has_value());
    auto staticFunc = src.MakeFunc(6, "static func ", "st");
    EXPECT_TRUE(BuildDefaultVisibilityToPublicEdit(*staticFunc, sm).has_value());
    EXPECT_TRUE(BuildRedefAfterStaticEdit(*staticFunc, sm).has_value());
    auto protectedFunc = src.MakeFunc(7, "protected func ", "pro");
    EXPECT_FALSE(BuildDefaultVisibilityToPublicEdit(*protectedFunc, sm).has_value());
    EXPECT_TRUE(BuildRemoveVisibilityEdit(*protectedFunc, sm).has_value());
    auto privateFunc = src.MakeFunc(8, "private func ", "pri");
    EXPECT_FALSE(BuildDefaultVisibilityToPublicEdit(*privateFunc, sm).has_value());
    EXPECT_TRUE(BuildRemoveVisibilityEdit(*privateFunc, sm).has_value());
}

template <typename T1, typename T2>
static void VisibilityTokenEditsCoverAllBranchesPart2(T1 &src, T2 &sm)
{
    auto redefStatic = src.MakeFunc(9, "public redef static func ", "rs");
    EXPECT_TRUE(BuildRedefStaticOrderEdit(*redefStatic, sm).has_value());
    auto staticRedef = src.MakeFunc(10, "public static redef func ", "sr");
    EXPECT_FALSE(BuildRedefStaticOrderEdit(*staticRedef, sm).has_value());
    EXPECT_FALSE(BuildRedefAfterStaticEdit(*staticRedef, sm).has_value());
    auto operatorFunc = src.MakeFunc(11, "operator func ", "+");
    EXPECT_TRUE(BuildOverrideBeforeFuncEdit(*operatorFunc, sm).has_value());
    auto publicOperator = src.MakeFunc(12, "public operator func ", "-");
    EXPECT_TRUE(BuildOverrideBeforeFuncEdit(*publicOperator, sm).has_value());
    EXPECT_FALSE(BuildDefaultVisibilityToPublicEdit(*publicOperator, sm).has_value());
    auto overrideFunc = src.MakeFunc(13, "override func ", "of");
    EXPECT_FALSE(BuildOverrideBeforeFuncEdit(*overrideFunc, sm).has_value());
    EXPECT_FALSE(BuildOverrideBeforeFuncEdit(*overrideFunc, nullptr).has_value());
    auto redefFunc = src.MakeFunc(14, "redef func ", "rf");
    EXPECT_FALSE(BuildRedefStaticOrderEdit(*redefFunc, sm).has_value());
    EXPECT_FALSE(BuildRedefAfterStaticEdit(*redefFunc, sm).has_value());
    auto redefStaticFunc = src.MakeFunc(15, "redef static func ", "srf");
    EXPECT_FALSE(BuildRedefAfterStaticEdit(*redefStaticFunc, sm).has_value());
    EXPECT_TRUE(BuildRedefStaticOrderEdit(*redefStaticFunc, sm).has_value());
    auto multiVis = src.MakeFunc(17, "public internal private func ", "multi");
    EXPECT_TRUE(BuildRemoveVisibilityEdit(*multiVis, sm).has_value());
    auto tabbed = src.MakeFunc(18, "public\tfunc ", "tabbed");
    EXPECT_TRUE(BuildRemoveVisibilityEdit(*tabbed, sm).has_value());
    auto spaced = src.MakeFunc(19, "redef static   func ", "spaced");
    EXPECT_TRUE(BuildRedefStaticOrderEdit(*spaced, sm).has_value());
    auto stspaced = src.MakeFunc(20, "static   func ", "stspaced");
    EXPECT_TRUE(BuildRedefAfterStaticEdit(*stspaced, sm).has_value());
    auto overrideAfter = src.MakeFunc(21, "func override ", "ov2");
    EXPECT_TRUE(BuildOverrideBeforeFuncEdit(*overrideAfter, sm).has_value());
    auto redefAfter = src.MakeFunc(22, "func redef ", "rf2");
    EXPECT_FALSE(BuildRedefAfterStaticEdit(*redefAfter, sm).has_value());
    auto staticAfter = src.MakeFunc(23, "func static ", "st2");
    EXPECT_FALSE(BuildRedefAfterStaticEdit(*staticAfter, sm).has_value());
    auto noFuncToken = src.MakeFunc(24, "public foo", "foo");
    EXPECT_FALSE(BuildDefaultVisibilityToPublicEdit(*noFuncToken, sm).has_value());
    EXPECT_FALSE(BuildOverrideBeforeFuncEdit(*noFuncToken, sm).has_value());
    EXPECT_FALSE(BuildRedefAfterStaticEdit(*noFuncToken, sm).has_value());
    EXPECT_FALSE(BuildRedefStaticOrderEdit(*noFuncToken, sm).has_value());
    noFuncToken->EnableAttr(Attribute::INTERNAL);
    EXPECT_FALSE(BuildInternalToPublicEdit(*noFuncToken, sm).has_value());
    auto comb = src.MakeFunc(31, "public internal func ", "comb");
    EXPECT_TRUE(BuildRemoveVisibilityEdit(*comb, sm).has_value());
}

TEST(ExtractInterfaceHelperTest, VisibilityTokenEditsCoverAllBranches)
{
    SourceLines src;
    SourceManager *sm = &src.sm;
    VisibilityTokenEditsCoverAllBranchesPart1(src, sm);
    VisibilityTokenEditsCoverAllBranchesPart2(src, sm);
}

TEST(ExtractInterfaceHelperTest, HeaderClauseAndDeclTailBranches)
{
    SourceLines src;
    SourceManager *sm = &src.sm;

    auto withWhere = src.MakeFunc(25, "class Box<T>   where T <: ToString {}", "Box");
    withWhere->end = {src.fileId, 25, 34};
    auto wherePos = FindHeaderClauseInsertPosition(*withWhere, sm);
    EXPECT_TRUE(wherePos.has_value());
    auto tailEdit = BuildInsertAtDeclTail(*withWhere, sm, " where T <: ToString");
    EXPECT_EQ(tailEdit.newText, " where T <: ToString");

    auto multiWhere = src.MakeFunc(26, "class Box2<T> where T <: ToString, U <: Equatable<U> {}", "Box2");
    multiWhere->end = {src.fileId, 26, 54};
    EXPECT_TRUE(FindHeaderClauseInsertPosition(*multiWhere, sm).has_value());

    auto bodyOnly = src.MakeFunc(27, "class Empty {}", "Empty");
    bodyOnly->end = {src.fileId, 27, 16};
    EXPECT_TRUE(FindHeaderClauseInsertPosition(*bodyOnly, sm).has_value());

    auto noClause = src.MakeFunc(29, "class Tail   ", "Tail");
    noClause->end = {src.fileId, 29, 14};
    EXPECT_TRUE(FindHeaderClauseInsertPosition(*noClause, sm).has_value());
    EXPECT_FALSE(FindHeaderClauseInsertPosition(*noClause, nullptr).has_value());

    auto emptyDecl = src.MakeFunc(30, "", "x");
    emptyDecl->begin = {src.fileId, 30, 1};
    emptyDecl->end = {src.fileId, 30, 1};
    EXPECT_FALSE(FindHeaderClauseInsertPosition(*emptyDecl, sm).has_value());
    auto fallbackTail = BuildInsertAtDeclTail(*emptyDecl, sm, " where X");
    EXPECT_EQ(fallbackTail.newText, " where X");

    auto nullSmTail = BuildInsertAtDeclTail(*withWhere, nullptr, " tail");
    EXPECT_EQ(nullSmTail.newText, " tail");
}

TEST(ExtractInterfaceHelperTest, TargetDeclBuilders)
{
    EXPECT_FALSE(BuildClassTargetDecl(nullptr).has_value());
    EXPECT_FALSE(BuildStructTargetDecl(nullptr).has_value());
    EXPECT_FALSE(BuildInterfaceTargetDecl(nullptr).has_value());
    EXPECT_FALSE(BuildEnumTargetDecl(nullptr).has_value());

    auto classDecl = MakeOwner<ClassDecl>();
    classDecl->identifier = "C";
    auto classTarget = BuildClassTargetDecl(classDecl.get());
    ASSERT_TRUE(classTarget.has_value());
    EXPECT_EQ(classTarget->kind, TargetKind::CLASS);
    EXPECT_EQ(classTarget->name, "C");

    auto structDecl = MakeOwner<StructDecl>();
    structDecl->identifier = "S";
    auto structTarget = BuildStructTargetDecl(structDecl.get());
    ASSERT_TRUE(structTarget.has_value());
    EXPECT_EQ(structTarget->kind, TargetKind::STRUCT);

    auto interfaceDecl = MakeOwner<InterfaceDecl>();
    interfaceDecl->identifier = "I";
    auto interfaceTarget = BuildInterfaceTargetDecl(interfaceDecl.get());
    ASSERT_TRUE(interfaceTarget.has_value());
    EXPECT_EQ(interfaceTarget->kind, TargetKind::INTERFACE);

    auto enumDecl = MakeOwner<EnumDecl>();
    enumDecl->identifier = "E";
    auto enumTarget = BuildEnumTargetDecl(enumDecl.get());
    ASSERT_TRUE(enumTarget.has_value());
    EXPECT_EQ(enumTarget->kind, TargetKind::ENUM);

    auto extendDecl = MakeOwner<ExtendDecl>();
    auto extendTarget = std::optional<TargetDecl>(TargetDecl{TargetKind::EXTEND, extendDecl.get(),
        nullptr, nullptr, nullptr, nullptr, extendDecl.get(), "X"});
}

TEST(ExtractInterfaceHelperTest, TargetDeclGenericWhereClause)
{
    auto classDecl = MakeOwner<ClassDecl>();
    classDecl->identifier = "C";
    auto classTarget = BuildClassTargetDecl(classDecl.get());
    auto structDecl = MakeOwner<StructDecl>();
    structDecl->identifier = "S";
    auto interfaceDecl = MakeOwner<InterfaceDecl>();
    interfaceDecl->identifier = "I";
    auto enumDecl = MakeOwner<EnumDecl>();
    enumDecl->identifier = "E";
    auto extendDecl = MakeOwner<ExtendDecl>();
    auto extendTarget = std::optional<TargetDecl>(TargetDecl{TargetKind::EXTEND, extendDecl.get(),
        nullptr, nullptr, nullptr, nullptr, extendDecl.get(), "X"});
    SourceLines src;
    SourceManager *sm = &src.sm;

    classDecl->generic = MakeOwner<Generic>();
    EXPECT_EQ(ResolveTargetGenericParams(*classTarget), "<>");
    EXPECT_EQ(ResolveTargetGenericWhereClause(*classTarget, sm), "");

    const auto &content = src.sm.GetSource(src.fileId).buffer;
auto makeConstraint = [&src](size_t from, size_t to) {
        auto c = MakeOwner<GenericConstraint>();
        c->begin = {src.fileId, 25, static_cast<int>(from + 1)};
        c->end = {src.fileId, 25, static_cast<int>(to + 1)};
        return c;
    };
    ASSERT_FALSE(content.empty());
    auto where = content.find("where");
    auto toString = content.find("ToString");
    classDecl->generic->genericConstraints.emplace_back(makeConstraint(where, toString + VALUE_8));
    classDecl->generic->genericConstraints.emplace_back(nullptr);
    auto second = src.MakeFunc(28, "", "y");
    second->begin = {src.fileId, 28, 1};
    second->end = {src.fileId, 28, 25};
    auto clsWithWhere = MakeOwner<ClassDecl>();
    clsWithWhere->generic = MakeOwner<Generic>();
    auto c1 = makeConstraint(where, toString + 8);
    c1->begin = {src.fileId, 28, 9};
    c1->end = {src.fileId, 28, 26};
    clsWithWhere->generic->genericConstraints.emplace_back(std::move(c1));
    auto whereClauseTarget = std::optional<TargetDecl>(TargetDecl{TargetKind::CLASS, clsWithWhere.get(),
        clsWithWhere.get(), nullptr, nullptr, nullptr, nullptr, "W"});
    EXPECT_FALSE(ResolveTargetGenericWhereClause(*whereClauseTarget, sm).empty());
}

template <typename T1, typename T2, typename T3, typename T4, typename T5>
static void TargetDeclGenericParamsPart1(T1 &classDecl, T2 &structDecl, T3 &interfaceDecl, T4 &enumDecl, T5 &sm)
{
    classDecl->identifier = "C";
    auto classTarget = BuildClassTargetDecl(classDecl.get());
    structDecl->identifier = "S";
    interfaceDecl->identifier = "I";
    enumDecl->identifier = "E";
    classDecl->generic = MakeOwner<Generic>();
    EXPECT_EQ(ResolveTargetGenericParams(*classTarget), "<>");
    EXPECT_EQ(ResolveTargetGenericWhereClause(*classTarget, sm), "");
}

template <typename T1, typename T2, typename T3, typename T4, typename T5, typename T6, typename T7>
static void TargetDeclGenericParamsPart2(T1 &classDecl, T2 &structDecl, T3 &interfaceDecl, T4 &enumDecl,
                                         T5 &extendTarget, T6 &src, T7 &sm)
{
    const auto &content = src.sm.GetSource(src.fileId).buffer;
auto makeConstraint = [&src](size_t from, size_t to) {
        auto c = MakeOwner<GenericConstraint>();
        c->begin = {src.fileId, 25, static_cast<int>(from + 1)};
        c->end = {src.fileId, 25, static_cast<int>(to + 1)};
        return c;
    };
    ASSERT_FALSE(content.empty());
    auto where = content.find("where");
    auto toString = content.find("ToString");
    classDecl->generic->genericConstraints.emplace_back(makeConstraint(where, toString + VALUE_8));
    classDecl->generic->genericConstraints.emplace_back(nullptr);
    auto second = src.MakeFunc(28, "", "y");
    second->begin = {src.fileId, 28, 1};
    second->end = {src.fileId, 28, 25};
    auto classGenericTarget = TargetDecl{TargetKind::CLASS, classDecl.get(), classDecl.get(),
        nullptr, nullptr, nullptr, nullptr, "C"};
    EXPECT_FALSE(ResolveTargetGenericParams(classGenericTarget).empty() &&
        ResolveTargetGenericWhereClause(classGenericTarget, sm).empty());
    auto structGenericTarget = TargetDecl{TargetKind::STRUCT, structDecl.get(), nullptr,
        structDecl.get(), nullptr, nullptr, nullptr, "S"};
    structDecl->generic = MakeOwner<Generic>();
    EXPECT_EQ(ResolveTargetGenericParams(structGenericTarget), "<>");
    EXPECT_EQ(ResolveTargetGenericWhereClause(structGenericTarget, sm), "");
    auto ifaceGenericTarget = TargetDecl{TargetKind::INTERFACE, interfaceDecl.get(), nullptr,
        nullptr, interfaceDecl.get(), nullptr, nullptr, "I"};
    interfaceDecl->generic = nullptr;
    EXPECT_EQ(ResolveTargetGenericParams(ifaceGenericTarget), "");
    EXPECT_EQ(ResolveTargetGenericWhereClause(ifaceGenericTarget, sm), "");
    auto enumGenericTarget = TargetDecl{TargetKind::ENUM, enumDecl.get(), nullptr,
        nullptr, nullptr, enumDecl.get(), nullptr, "E"};
    enumDecl->generic = MakeOwner<Generic>();
    EXPECT_EQ(ResolveTargetGenericParams(enumGenericTarget), "<>");
    EXPECT_EQ(ResolveTargetGenericWhereClause(enumGenericTarget, sm), "");
    EXPECT_EQ(ResolveTargetGenericParams(*extendTarget), "");
    EXPECT_EQ(ResolveTargetGenericWhereClause(*extendTarget, sm), "");
}

TEST(ExtractInterfaceHelperTest, TargetDeclGenericParams)
{
    auto classDecl = MakeOwner<ClassDecl>();
    auto structDecl = MakeOwner<StructDecl>();
    auto interfaceDecl = MakeOwner<InterfaceDecl>();
    auto enumDecl = MakeOwner<EnumDecl>();
    auto extendDecl = MakeOwner<ExtendDecl>();
    auto extendTarget = std::optional<TargetDecl>(TargetDecl{TargetKind::EXTEND, extendDecl.get(),
        nullptr, nullptr, nullptr, nullptr, extendDecl.get(), "X"});
    SourceLines src;
    SourceManager *sm = &src.sm;
    TargetDeclGenericParamsPart1(classDecl, structDecl, interfaceDecl, enumDecl, sm);
    TargetDeclGenericParamsPart2(classDecl, structDecl, interfaceDecl, enumDecl, extendTarget, src, sm);
}

template <typename T1>
static void StringAndRangeHelperBranchesPart1(T1 &names)
{
    EXPECT_EQ(ToSnakeCaseFileName(""), "");
    EXPECT_EQ(ToSnakeCaseFileName("!!!"), "!!!");
    EXPECT_EQ(ToSnakeCaseFileName("ABC"), "abc");
    EXPECT_EQ(ToSnakeCaseFileName("HTTPRequest"), "http_request");
    EXPECT_EQ(ToSnakeCaseFileName("fooBar"), "foo_bar");
    EXPECT_EQ(ToSnakeCaseFileName("foo_bar"), "foo_bar");
    EXPECT_EQ(ToSnakeCaseFileName(" foo__bar "), "foo_bar");
    EXPECT_EQ(ToSnakeCaseFileName("foo1Bar"), "foo1_bar");
    EXPECT_EQ(ToSnakeCaseFileName("abc!def"), "abc_def");
    EXPECT_EQ(ToSnakeCaseFileName("___abc"), "abc");
    EXPECT_EQ(ToSnakeCaseFileName("abc___"), "abc");
    EXPECT_EQ(ToSnakeCaseFileName("A1B"), "a1_b");
    EXPECT_EQ(ToSnakeCaseFileName("Ab"), "ab");
    EXPECT_EQ(ToSnakeCaseFileName("aB"), "a_b");
    EXPECT_EQ(ResolveTargetFilePath("", "Iface"), "");
    EXPECT_EQ(ResolveTargetFilePath("foo.cj", "Iface"), "foo.cj");
    EXPECT_EQ(ResolveTargetFilePath("dir", ""), "dir");
    auto path = ResolveTargetFilePath("dir", "MyInterface");
    EXPECT_NE(path.find("my_interface.cj"), std::string::npos);
    QualifiedType qt;
    qt.begin = {0, 2, 1};
    qt.end = {0, 2, 10};
    qt.field = SrcIdentifier("Foo");
    auto qtRange = GetTypeReferenceRange(qt);
    ASSERT_TRUE(qtRange.has_value());
    EXPECT_EQ(qtRange->start.line, LINE_2);
    EXPECT_EQ(qtRange->start.column, COL_7);
    EXPECT_EQ(qtRange->end.column, COL_10);
    RefType rt;
    rt.ref.identifier = SrcIdentifier("Foo", {0, 3, 5}, {0, 3, 8}, false);
    auto rtRange = GetTypeReferenceRange(rt);
    ASSERT_TRUE(rtRange.has_value());
    EXPECT_EQ(rtRange->start.column, COL_5);
    EXPECT_EQ(rtRange->end.column, COL_8);
    RefType emptyRef;
    EXPECT_FALSE(GetTypeReferenceRange(emptyRef).has_value());
    PrimitiveType prim;
    EXPECT_FALSE(GetTypeReferenceRange(prim).has_value());
    EXPECT_EQ(names.count("func foo"), 1U);
    EXPECT_EQ(names.count("func baz"), 1U);
}

template <typename T1>
static void StringAndRangeHelperBranchesPart2(T1 &names)
{
    EXPECT_EQ(names.count("foo"), 0U);
    EXPECT_EQ(names.count(""), 0U);
    ASSERT_FALSE(BuildAllowedMemberNames({}).size());
    EXPECT_FALSE(ParseInheritedMemberSignature("Foo").has_value());
    EXPECT_FALSE(ParseInheritedMemberSignature("<:   ").has_value());
    EXPECT_EQ(ParseInheritedMemberSignature("<: Foo<Bar>").value(), "Foo<Bar>");
    EXPECT_EQ(ParseInheritedMemberSignature(" <:   Foo.Bar ").value(), "Foo.Bar");
    EXPECT_EQ(NormalizeTypeNameForCompare(""), "");
    EXPECT_EQ(NormalizeTypeNameForCompare("  Foo<T>  "), "Foo");
    EXPECT_EQ(NormalizeTypeNameForCompare("pkg.Foo<T>"), "Foo");
    EXPECT_EQ(NormalizeTypeNameForCompare("pkg."), "pkg.");
    EXPECT_EQ(NormalizeTypeNameForCompare(".Foo"), "Foo");
    EXPECT_EQ(NormalizeTypeNameForCompare("A.B.C"), "C");
    auto parsed = ParseSelectedInheritedMemberTypes({"bad", "<: Foo<T>", " <: pkg.Bar "});
    EXPECT_EQ(parsed.count("Foo"), 1U);
    EXPECT_EQ(parsed.count("Bar"), 1U);
    EXPECT_EQ(parsed.size(), 2U);
    Location lhs;
    lhs.uri.file = "file:///a.cj";
    lhs.range = {{0, 1, 2}, {0, 3, 4}};
    Location rhs = lhs;
    EXPECT_TRUE(IsSameSelectedTypeReference(lhs, rhs));
    rhs.uri.file = "file:///b.cj";
    EXPECT_FALSE(IsSameSelectedTypeReference(lhs, rhs));
    rhs = lhs;
    rhs.range.start.line = LINE_9;
    EXPECT_FALSE(IsSameSelectedTypeReference(lhs, rhs));
    rhs = lhs;
    rhs.range.start.column = COL_9;
    EXPECT_FALSE(IsSameSelectedTypeReference(lhs, rhs));
    rhs = lhs;
    rhs.range.end.line = LINE_9;
    EXPECT_FALSE(IsSameSelectedTypeReference(lhs, rhs));
    rhs = lhs;
    rhs.range.end.column = COL_9;
    EXPECT_FALSE(IsSameSelectedTypeReference(lhs, rhs));
}

TEST(ExtractInterfaceHelperTest, StringAndRangeHelperBranches)
{
    auto names = BuildAllowedMemberNames({"func foo(Int32)", "bar", "   (x)", "func baz ( )",
        "func foo(Int32)"});
    StringAndRangeHelperBranchesPart1(names);
    StringAndRangeHelperBranchesPart2(names);
}

static void InterfaceInfoTextBuilderBranchesPart1()
{
    InterfaceInfo info;
    info.name = "I";
    EXPECT_EQ(BuildInterfaceHeaderText(info, ""), "public interface I {\n");
    info.genericParams = "<T>";
    info.genericWhereClause = " where T <: ToString";
    info.inheritedTypes = {"A", "B"};
    EXPECT_EQ(BuildInterfaceHeaderText(info, "pkg"),
        "package pkg\n\npublic interface I<T> <: A & B where T <: ToString {\n");
    EXPECT_EQ(BuildInterfaceMemberHeader("x()", nullptr), "    func x()");
    InterfaceInfo::MemberMeta staticMeta;
    staticMeta.isStatic = true;
    EXPECT_EQ(BuildInterfaceMemberHeader("s()", &staticMeta), "    static func s()");
    staticMeta.isMut = true;
    EXPECT_EQ(BuildInterfaceMemberHeader("m()", &staticMeta), "    static mut func m()");
    staticMeta.isOperator = true;
    EXPECT_EQ(BuildInterfaceMemberHeader("o()", &staticMeta), "    static mut operator func o()");
    InterfaceInfo empty;
    empty.name = "Empty";
    EXPECT_EQ(BuildInterfaceDeclText(empty, "", false), "public interface Empty {\n}\n");
    InterfaceInfo rich;
    rich.name = "Rich";
    rich.members = {"a()", "b()", "c()"};
    InterfaceInfo::MemberMeta metaA;
    metaA.signature = "a()";
    metaA.isStatic = true;
    InterfaceInfo::MemberMeta metaB;
    metaB.signature = "b()";
    rich.metas = {metaA, metaB};
    rich.memberComments["a()"] = "// doc";
    rich.memberComments["b()"] = "";
    rich.implBodies["a()"] = "return 1;";
    rich.implBodies["b()"] = "";
    auto richWithBodies = BuildInterfaceDeclText(rich, "p", true);
    EXPECT_NE(richWithBodies.find("package p\n\n"), std::string::npos);
    EXPECT_NE(richWithBodies.find("    // doc\n"), std::string::npos);
    EXPECT_NE(richWithBodies.find("    static func a() return 1;\n"), std::string::npos);
    EXPECT_NE(richWithBodies.find("    func b()\n"), std::string::npos);
    EXPECT_NE(richWithBodies.find("    func c()\n"), std::string::npos);
    auto richNoBodies = BuildInterfaceDeclText(rich, "", false);
    EXPECT_NE(richNoBodies.find("    static func a()\n"), std::string::npos);
    EXPECT_EQ(richNoBodies.find("return 1;"), std::string::npos);
}

template <typename T1>
static void InterfaceInfoTextBuilderBranchesPart2(T1 &single)
{
    single.name = "S";
    single.members = {"only()"};
    EXPECT_EQ(BuildInterfaceDeclText(single, "", true),
        "public interface S {\n    func only()\n}\n");
    FuncDecl noBody;
    noBody.identifier = SrcIdentifier("f");
    EXPECT_EQ(ResolveFuncSignature(noBody, nullptr), "");
    FuncDecl withBody;
    withBody.identifier = SrcIdentifier("g");
    withBody.funcBody = MakeOwner<FuncBody>();
    EXPECT_EQ(ResolveFuncSignature(withBody, nullptr), "g()");
    auto *ret = new RefType();
    ret->ref.identifier = SrcIdentifier("Unit");
    auto *retTy = new PrimitiveTy(TypeKind::TYPE_UNIT);
    retTy->name = "Unit";
    ret->SetTy(ModalTy{DataTy{retTy}});
    withBody.funcBody->retType = OwnedPtr<Type>(ret);
    EXPECT_EQ(ResolveFuncSignature(withBody, nullptr), "g(): Unit");
}

TEST(ExtractInterfaceHelperTest, InterfaceInfoTextBuilderBranches)
{
    InterfaceInfo single;
    InterfaceInfoTextBuilderBranchesPart1();
    InterfaceInfoTextBuilderBranchesPart2(single);
}

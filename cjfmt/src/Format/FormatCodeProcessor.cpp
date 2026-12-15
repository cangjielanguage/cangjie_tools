// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include "Format/FormatCodeProcessor.h"
#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <regex>
#include <set>
#include <utility>
#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif
#include "Format/CommentHandler.h"
#include "Format/CommentLayout.h"
#include "Format/DocProcessor/ArgsProcessor.h"
#include "Format/DocProcessor/ChoiceProcessor.h"
#include "Format/DocProcessor/BreakParentTypeProcessor.h"
#include "Format/DocProcessor/ConcatTypeProcessor.h"
#include "Format/DocProcessor/DotProcessor.h"
#include "Format/DocProcessor/FuncArgProcessor.h"
#include "Format/DocProcessor/FillTypeProcessor.h"
#include "Format/DocProcessor/GroupProcessor.h"
#include "Format/DocProcessor/LambdaBodyProcessor.h"
#include "Format/DocProcessor/LambdaProcessor.h"
#include "Format/DocProcessor/LineDotProcessor.h"
#include "Format/DocProcessor/LineProcessor.h"
#include "Format/DocProcessor/MemberAccessProcessor.h"
#include "Format/DocProcessor/SeparateProcessor.h"
#include "Format/DocProcessor/SoftLineTypeProcessor.h"
#include "Format/DocProcessor/SoftLineWithSpaceTypeProcessor.h"
#include "Format/DocProcessor/StringTypeProcessor.h"
#include "Format/NodeFormatter/Decl/ClassDeclFormatter.h"
#include "Format/NodeFormatter/Decl/EnumDeclFormatter.h"
#include "Format/NodeFormatter/Decl/ExtendDeclFormatter.h"
#include "Format/NodeFormatter/Decl/FuncDeclFormatter.h"
#include "Format/NodeFormatter/Decl/GenericParamDeclFormatter.h"
#include "Format/NodeFormatter/Decl/InterfaceDeclFormatter.h"
#include "Format/NodeFormatter/Decl/MacroDeclFormatter.h"
#include "Format/NodeFormatter/Decl/MacroExpandDeclFormatter.h"
#include "Format/NodeFormatter/Decl/MacroExpandParamFormatter.h"
#include "Format/NodeFormatter/Decl/MainDeclFormatter.h"
#include "Format/NodeFormatter/Decl/PrimaryCtorDeclFormatter.h"
#include "Format/NodeFormatter/Decl/PropDeclFormatter.h"
#include "Format/NodeFormatter/Decl/StructDeclFormatter.h"
#include "Format/NodeFormatter/Decl/TypeAliasDeclFormatter.h"
#include "Format/NodeFormatter/Decl/VarDeclFormatter.h"
#include "Format/NodeFormatter/Decl/VarWithPatternDeclFormatter.h"
#include "Format/NodeFormatter/Expr/ArrayExprFormatter.h"
#include "Format/NodeFormatter/Expr/ArrayLitFormatter.h"
#include "Format/NodeFormatter/Expr/AsExprFormatter.h"
#include "Format/NodeFormatter/Expr/AssignExprFormatter.h"
#include "Format/NodeFormatter/Expr/BinaryExprFormatter.h"
#include "Format/NodeFormatter/Expr/BlockFormatter.h"
#include "Format/NodeFormatter/Expr/CallExprFormatter.h"
#include "Format/NodeFormatter/Expr/DoWhileExprFormatter.h"
#include "Format/NodeFormatter/Expr/ForInExprFormatter.h"
#include "Format/NodeFormatter/Expr/IfExprFormatter.h"
#include "Format/NodeFormatter/Expr/IncOrDecExprFormatter.h"
#include "Format/NodeFormatter/Expr/IsExprFormatter.h"
#include "Format/NodeFormatter/Expr/JumpExprFormatter.h"
#include "Format/NodeFormatter/Expr/LambdaExprFormatter.h"
#include "Format/NodeFormatter/Expr/LetPatternDestructorFormatter.h"
#include "Format/NodeFormatter/Expr/LitConstExprFormatter.h"
#include "Format/NodeFormatter/Expr/MacroExpandExprFormatter.h"
#include "Format/NodeFormatter/Expr/MatchExprFormatter.h"
#include "Format/NodeFormatter/Expr/MemberAccessFormatter.h"
#include "Format/NodeFormatter/Expr/OptionalChainExprFormatter.h"
#include "Format/NodeFormatter/Expr/OptionalExprFormatter.h"
#include "Format/NodeFormatter/Expr/ParenExprFormatter.h"
#include "Format/NodeFormatter/Expr/PrimitiveTypeExprFormatter.h"
#include "Format/NodeFormatter/Expr/QuoteExprFormatter.h"
#include "Format/NodeFormatter/Expr/RangeExprFormatter.h"
#include "Format/NodeFormatter/Expr/RefExprFormatter.h"
#include "Format/NodeFormatter/Expr/ReturnExprFormatter.h"
#include "Format/NodeFormatter/Expr/SpawnExprFormatter.h"
#include "Format/NodeFormatter/Expr/SubscriptExprFormatter.h"
#include "Format/NodeFormatter/Expr/SynchronizedExprFormatter.h"
#include "Format/NodeFormatter/Expr/ThrowExprFormatter.h"
#include "Format/NodeFormatter/Expr/TrailingClosureExprFormatter.h"
#include "Format/NodeFormatter/Expr/TryExprFormatter.h"
#include "Format/NodeFormatter/Expr/TupleLitFormatter.h"
#include "Format/NodeFormatter/Expr/TypeConvExprFormatter.h"
#include "Format/NodeFormatter/Expr/UnaryExprFormatter.h"
#include "Format/NodeFormatter/Expr/WhileExprFormatter.h"
#include "Format/NodeFormatter/Expr/WildcardExprFormatter.h"
#include "Format/NodeFormatter/Node/AnnotationFormatter.h"
#include "Format/NodeFormatter/Node/ClassBodyFormatter.h"
#include "Format/NodeFormatter/Node/FeaturesDirectiveFormatter.h"
#include "Format/NodeFormatter/Node/FileFormatter.h"
#include "Format/NodeFormatter/Node/FuncArgFormatter.h"
#include "Format/NodeFormatter/Node/FuncBodyFormatter.h"
#include "Format/NodeFormatter/Node/FuncParamFormatter.h"
#include "Format/NodeFormatter/Node/FuncParamListFormatter.h"
#include "Format/NodeFormatter/Node/GenericConstraintFormatter.h"
#include "Format/NodeFormatter/Node/ImportSpecFormatter.h"
#include "Format/NodeFormatter/Node/InterfaceBodyFormatter.h"
#include "Format/NodeFormatter/Node/MatchCaseFormatter.h"
#include "Format/NodeFormatter/Node/MatchCaseOtherFormatter.h"
#include "Format/NodeFormatter/Node/ModifierFormatter.h"
#include "Format/NodeFormatter/Node/PackageSpecFormatter.h"
#include "Format/NodeFormatter/Node/StructBodyFormatter.h"
#include "Format/NodeFormatter/Pattern/ConstPatternFormatter.h"
#include "Format/NodeFormatter/Pattern/EnumPatternFormatter.h"
#include "Format/NodeFormatter/Pattern/ExceptTypePatternFormatter.h"
#include "Format/NodeFormatter/Pattern/TuplePatternFormatter.h"
#include "Format/NodeFormatter/Pattern/TypePatternFormatter.h"
#include "Format/NodeFormatter/Pattern/VarOrEnumPatternFormatter.h"
#include "Format/NodeFormatter/Pattern/VarPatternFormatter.h"
#include "Format/NodeFormatter/Pattern/WildcardPatternFormatter.h"
#include "Format/NodeFormatter/Type/ConstantTypeFormatter.h"
#include "Format/NodeFormatter/Type/FuncTypeFormatter.h"
#include "Format/NodeFormatter/Type/OptionTypeFormatter.h"
#include "Format/NodeFormatter/Type/ParenTypeFormatter.h"
#include "Format/NodeFormatter/Type/PrimitiveTypeFormatter.h"
#include "Format/NodeFormatter/Type/QualifiedTypeFormatter.h"
#include "Format/NodeFormatter/Type/RefTypeFormatter.h"
#include "Format/NodeFormatter/Type/ThisTypeFormatter.h"
#include "Format/NodeFormatter/Type/TupleTypeFormatter.h"
#include "Format/NodeFormatter/Type/VArrayTypeFormatter.h"
#include "Format/OptionContext.h"
#include "Format/SimultaneousIterator.h"
#include "Format/TomlParser.h"
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace Cangjie::Format {
using namespace Cangjie;
using namespace Cangjie::AST;

#ifdef _WIN32
static const std::string DELIMITER = "\\";
#else
static const std::string DELIMITER = "/";
#endif
static const int MAX_LINEBREAKS = 2;

std::string PathJoin(const std::string& baseDir, const std::string& baseName)
{
    std::string lastChar(1, baseDir.at(baseDir.length() - 1));

    if (lastChar == DELIMITER) {
        return baseDir + baseName;
    } else {
        return baseDir + DELIMITER + baseName;
    }
}

bool HasEnding(std::string const& fullString, std::string const& ending)
{
    if (fullString.length() >= ending.length()) {
        return (fullString.compare(fullString.length() - ending.length(), ending.length(), ending) == 0);
    }
    return false;
}

namespace {
#ifdef _WIN32
constexpr size_t WINDOWS_FILE_ID_SIZE = 16;
using DirectoryIdentity = std::pair<std::uint64_t, std::array<unsigned char, WINDOWS_FILE_ID_SIZE>>;

std::optional<DirectoryIdentity> GetDirectoryIdentity(const std::string& path, DIR*)
{
#if _WIN32_WINNT >= 0x0602
    HANDLE directory = CreateFileA(path.c_str(), FILE_READ_ATTRIBUTES,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (directory == INVALID_HANDLE_VALUE) {
        return std::nullopt;
    }
    FILE_ID_INFO info {};
    const bool queried = GetFileInformationByHandleEx(directory, FileIdInfo, &info, sizeof(info)) != 0;
    (void)CloseHandle(directory);
    if (!queried) {
        return std::nullopt;
    }
    DirectoryIdentity identity {info.VolumeSerialNumber, {}};
    static_assert(sizeof(info.FileId.Identifier) == WINDOWS_FILE_ID_SIZE, "Unexpected Windows file ID size");
    std::copy_n(info.FileId.Identifier, identity.second.size(), identity.second.begin());
    return identity;
#else
    (void)path;
    return std::nullopt;
#endif
}
#else
using DirectoryIdentity = std::pair<dev_t, ino_t>;

std::optional<DirectoryIdentity> GetDirectoryIdentity(const std::string&, DIR* directory)
{
    struct stat info {};
    if (fstat(dirfd(directory), &info) != 0) {
        return std::nullopt;
    }
    return DirectoryIdentity {info.st_dev, info.st_ino};
}
#endif

bool EnterDirectoryBranch(const std::string& path, const std::optional<DirectoryIdentity>& identity,
    std::set<DirectoryIdentity>& ancestors, bool& warnedAboutIdentity)
{
    if (identity && !ancestors.insert(*identity).second) {
        Errorln("Directory link cycle detected at '" + path + "'. Skipping this branch.");
        return false;
    }
    // Directory enumeration can succeed even when a stable identity is unavailable.
    if (!identity && !warnedAboutIdentity) {
        Warningln("Cannot identify source directory '" + path + "' and possibly others. "
            "Continuing traversal with limited cycle detection.");
        warnedAboutIdentity = true;
    }
    return true;
}

const dirent* ReadSourceDirectoryEntry(DIR* directory, const std::string& path, bool& traversed)
{
    // At the end of the directory stream, readdir leaves errno unchanged.
    errno = 0;
    const auto* entry = readdir(directory);
    const int error = errno;
    if (entry == nullptr && error != 0) {
        Errorln("Cannot read source directory '" + path + "': " + std::strerror(error));
        traversed = false;
    }
    return entry;
}

bool TraverseSourceDirectories(const std::string& path, std::map<std::string, std::string>& fileMap, int depth,
    int maxDepth, std::set<DirectoryIdentity>& ancestors, bool& warnedAboutIdentity)
{
    if (depth >= maxDepth && maxDepth != MAX_RECURSION_DEPTH) {
        return true;
    }
    const auto closeDirectory = [](DIR* directory) { (void)closedir(directory); };
    std::unique_ptr<DIR, decltype(closeDirectory)> pd(opendir(path.c_str()), closeDirectory);
    if (!pd) {
        const int error = errno;
        Errorln("Cannot open source directory '" + path + "': " + std::strerror(error));
        return false;
    }
    // Track only the active branch so sibling aliases keep their own output paths.
    const auto identity = GetDirectoryIdentity(path, pd.get());
    if (!EnterDirectoryBranch(path, identity, ancestors, warnedAboutIdentity)) {
        return false;
    }

    bool traversed = true;
    const dirent* dir;
    while ((dir = ReadSourceDirectoryEntry(pd.get(), path, traversed)) != nullptr) {
        const std::string name = dir->d_name;
        if (name == "." || name == "..") {
            continue;
        }

        const auto entryPath = PathJoin(path, name);
        struct stat statBuf {};
        // Classify the resolved target only after a successful metadata lookup.
        if (stat(entryPath.c_str(), &statBuf) != 0) {
            const int error = errno;
            Errorln("Cannot query source entry '" + entryPath + "': " + std::strerror(error));
            traversed = false;
            continue;
        }
        if (S_ISDIR(statBuf.st_mode)) {
            if (!TraverseSourceDirectories(entryPath, fileMap, depth + 1, maxDepth, ancestors, warnedAboutIdentity)) {
                traversed = false;
            }
        } else if (HasEnding(name, ".cj")) {
            // The entry name determines the suffix. The resolved target determines the file type.
            if (S_ISREG(statBuf.st_mode)) {
                (void)fileMap.emplace(entryPath, name);
            } else {
                Warningln("Skipping non-regular source entry '" + entryPath + "'.");
            }
        }
    }
    if (identity) {
        ancestors.erase(*identity);
    }
    return traversed;
}
} // namespace

bool TraveDepthLimitedDirs(
    const std::string& path, std::map<std::string, std::string>& fileMap, int depth, const int maxDepth)
{
    std::set<DirectoryIdentity> ancestors;
    bool warnedAboutIdentity = false;
    return TraverseSourceDirectories(path, fileMap, depth, maxDepth, ancestors, warnedAboutIdentity);
}

void RegisterNode(ASTToFormatSource& toSourceManager, FormattingOptions& options)
{
    toSourceManager.RegisterNode<FeaturesDirectiveFormatter>(ASTKind::FEATURES_DIRECTIVE, options);
    toSourceManager.RegisterNode<PackageSpecFormatter>(ASTKind::PACKAGE_SPEC, options);
    toSourceManager.RegisterNode<FileFormatter>(ASTKind::FILE, options);
    toSourceManager.RegisterNode<ImportSpecFormatter>(ASTKind::IMPORT_SPEC, options);
    toSourceManager.RegisterNode<ClassBodyFormatter>(ASTKind::CLASS_BODY, options);
    toSourceManager.RegisterNode<StructBodyFormatter>(ASTKind::STRUCT_BODY, options);
    toSourceManager.RegisterNode<InterfaceBodyFormatter>(ASTKind::INTERFACE_BODY, options);
    toSourceManager.RegisterNode<FuncBodyFormatter>(ASTKind::FUNC_BODY, options);
    toSourceManager.RegisterNode<FuncParamFormatter>(ASTKind::FUNC_PARAM, options);
    toSourceManager.RegisterNode<FuncParamListFormatter>(ASTKind::FUNC_PARAM_LIST, options);
    toSourceManager.RegisterNode<FuncArgFormatter>(ASTKind::FUNC_ARG, options);
    toSourceManager.RegisterNode<AnnotationFormatter>(ASTKind::ANNOTATION, options);
    toSourceManager.RegisterNode<GenericConstraintFormatter>(ASTKind::GENERIC_CONSTRAINT, options);
    toSourceManager.RegisterNode<MatchCaseFormatter>(ASTKind::MATCH_CASE, options);
    toSourceManager.RegisterNode<MatchCaseOtherFormatter>(ASTKind::MATCH_CASE_OTHER, options);
    toSourceManager.RegisterNode<ModifierFormatter>(ASTKind::MODIFIER, options);
}

void RegisterDeclNode(ASTToFormatSource& toSourceManager, FormattingOptions& options)
{
    toSourceManager.RegisterNode<ClassDeclFormatter>(ASTKind::CLASS_DECL, options);
    toSourceManager.RegisterNode<InterfaceDeclFormatter>(ASTKind::INTERFACE_DECL, options);
    toSourceManager.RegisterNode<EnumDeclFormatter>(ASTKind::ENUM_DECL, options);
    toSourceManager.RegisterNode<MacroDeclFormatter>(ASTKind::MACRO_DECL, options);
    toSourceManager.RegisterNode<ExtendDeclFormatter>(ASTKind::EXTEND_DECL, options);
    toSourceManager.RegisterNode<MainDeclFormatter>(ASTKind::MAIN_DECL, options);
    toSourceManager.RegisterNode<FuncDeclFormatter>(ASTKind::FUNC_DECL, options);
    toSourceManager.RegisterNode<TypeAliasDeclFormatter>(ASTKind::TYPE_ALIAS_DECL, options);
    toSourceManager.RegisterNode<GenericParamDeclFormatter>(ASTKind::GENERIC_PARAM_DECL, options);
    toSourceManager.RegisterNode<MacroExpandDeclFormatter>(ASTKind::MACRO_EXPAND_DECL, options);
    toSourceManager.RegisterNode<MacroExpandParamFormatter>(ASTKind::MACRO_EXPAND_PARAM, options);
    toSourceManager.RegisterNode<VarDeclFormatter>(ASTKind::VAR_DECL, options);
    toSourceManager.RegisterNode<VarWithPatternDeclFormatter>(ASTKind::VAR_WITH_PATTERN_DECL, options);
    toSourceManager.RegisterNode<PropDeclFormatter>(ASTKind::PROP_DECL, options);
    toSourceManager.RegisterNode<StructDeclFormatter>(ASTKind::STRUCT_DECL, options);
    toSourceManager.RegisterNode<PrimaryCtorDeclFormatter>(ASTKind::PRIMARY_CTOR_DECL, options);
}

void RegisterExprNode(ASTToFormatSource& toSourceManager, FormattingOptions& options)
{
    toSourceManager.RegisterNode<BlockFormatter>(ASTKind::BLOCK, options);
    toSourceManager.RegisterNode<LetPatternDestructorFormatter>(ASTKind::LET_PATTERN_DESTRUCTOR, options);
    toSourceManager.RegisterNode<LitConstExprFormatter>(ASTKind::LIT_CONST_EXPR, options);
    toSourceManager.RegisterNode<CallExprFormatter>(ASTKind::CALL_EXPR, options);
    toSourceManager.RegisterNode<MemberAccessFormatter>(ASTKind::MEMBER_ACCESS, options);
    toSourceManager.RegisterNode<RefExprFormatter>(ASTKind::REF_EXPR, options);
    toSourceManager.RegisterNode<PrimitiveTypeExprFormatter>(ASTKind::PRIMITIVE_TYPE_EXPR, options);
    toSourceManager.RegisterNode<ArrayLitFormatter>(ASTKind::ARRAY_LIT, options);
    toSourceManager.RegisterNode<TypeConvExprFormatter>(ASTKind::TYPE_CONV_EXPR, options);
    toSourceManager.RegisterNode<SpawnExprFormatter>(ASTKind::SPAWN_EXPR, options);
    toSourceManager.RegisterNode<SynchronizedExprFormatter>(ASTKind::SYNCHRONIZED_EXPR, options);
    toSourceManager.RegisterNode<TryExprFormatter>(ASTKind::TRY_EXPR, options);
    toSourceManager.RegisterNode<ThrowExprFormatter>(ASTKind::THROW_EXPR, options);
    toSourceManager.RegisterNode<LambdaExprFormatter>(ASTKind::LAMBDA_EXPR, options);
    toSourceManager.RegisterNode<ReturnExprFormatter>(ASTKind::RETURN_EXPR, options);
    toSourceManager.RegisterNode<UnaryExprFormatter>(ASTKind::UNARY_EXPR, options);
    toSourceManager.RegisterNode<BinaryExprFormatter>(ASTKind::BINARY_EXPR, options);
    toSourceManager.RegisterNode<AssignExprFormatter>(ASTKind::ASSIGN_EXPR, options);
    toSourceManager.RegisterNode<IfExprFormatter>(ASTKind::IF_EXPR, options);
    toSourceManager.RegisterNode<IsExprFormatter>(ASTKind::IS_EXPR, options);
    toSourceManager.RegisterNode<AsExprFormatter>(ASTKind::AS_EXPR, options);
    toSourceManager.RegisterNode<JumpExprFormatter>(ASTKind::JUMP_EXPR, options);
    toSourceManager.RegisterNode<WildcardExprFormatter>(ASTKind::WILDCARD_EXPR, options);
    toSourceManager.RegisterNode<IncOrDecExprFormatter>(ASTKind::INC_OR_DEC_EXPR, options);
    toSourceManager.RegisterNode<ForInExprFormatter>(ASTKind::FOR_IN_EXPR, options);
    toSourceManager.RegisterNode<QuoteExprFormatter>(ASTKind::QUOTE_EXPR, options);
    toSourceManager.RegisterNode<MacroExpandExprFormatter>(ASTKind::MACRO_EXPAND_EXPR, options);
    toSourceManager.RegisterNode<WhileExprFormatter>(ASTKind::WHILE_EXPR, options);
    toSourceManager.RegisterNode<DoWhileExprFormatter>(ASTKind::DO_WHILE_EXPR, options);
    toSourceManager.RegisterNode<ParenExprFormatter>(ASTKind::PAREN_EXPR, options);
    toSourceManager.RegisterNode<RangeExprFormatter>(ASTKind::RANGE_EXPR, options);
    toSourceManager.RegisterNode<MatchExprFormatter>(ASTKind::MATCH_EXPR, options);
    toSourceManager.RegisterNode<SubscriptExprFormatter>(ASTKind::SUBSCRIPT_EXPR, options);
    toSourceManager.RegisterNode<TrailingClosureExprFormatter>(ASTKind::TRAIL_CLOSURE_EXPR, options);
    toSourceManager.RegisterNode<ArrayExprFormatter>(ASTKind::ARRAY_EXPR, options);
    toSourceManager.RegisterNode<OptionalChainExprFormatter>(ASTKind::OPTIONAL_CHAIN_EXPR, options);
    toSourceManager.RegisterNode<OptionalExprFormatter>(ASTKind::OPTIONAL_EXPR, options);
    toSourceManager.RegisterNode<TupleLitFormatter>(ASTKind::TUPLE_LIT, options);
}

void RegisterPatternNode(ASTToFormatSource& toSourceManager, FormattingOptions& options)
{
    toSourceManager.RegisterNode<EnumPatternFormatter>(ASTKind::ENUM_PATTERN, options);
    toSourceManager.RegisterNode<VarOrEnumPatternFormatter>(ASTKind::VAR_OR_ENUM_PATTERN, options);
    toSourceManager.RegisterNode<TuplePatternFormatter>(ASTKind::TUPLE_PATTERN, options);
    toSourceManager.RegisterNode<VarPatternFormatter>(ASTKind::VAR_PATTERN, options);
    toSourceManager.RegisterNode<ConstPatternFormatter>(ASTKind::CONST_PATTERN, options);
    toSourceManager.RegisterNode<TypePatternFormatter>(ASTKind::TYPE_PATTERN, options);
    toSourceManager.RegisterNode<ExceptTypePatternFormatter>(ASTKind::EXCEPT_TYPE_PATTERN, options);
    toSourceManager.RegisterNode<WildcardPatternFormatter>(ASTKind::WILDCARD_PATTERN, options);
}

void RegisterTypeNode(ASTToFormatSource& toSourceManager, FormattingOptions& options)
{
    toSourceManager.RegisterNode<PrimitiveTypeFormatter>(ASTKind::PRIMITIVE_TYPE, options);
    toSourceManager.RegisterNode<RefTypeFormatter>(ASTKind::REF_TYPE, options);
    toSourceManager.RegisterNode<ThisTypeFormatter>(ASTKind::THIS_TYPE, options);
    toSourceManager.RegisterNode<ParenTypeFormatter>(ASTKind::PAREN_TYPE, options);
    toSourceManager.RegisterNode<TupleTypeFormatter>(ASTKind::TUPLE_TYPE, options);
    toSourceManager.RegisterNode<QualifiedTypeFormatter>(ASTKind::QUALIFIED_TYPE, options);
    toSourceManager.RegisterNode<FuncTypeFormatter>(ASTKind::FUNC_TYPE, options);
    toSourceManager.RegisterNode<OptionTypeFormatter>(ASTKind::OPTION_TYPE, options);
    toSourceManager.RegisterNode<VArrayTypeFormatter>(ASTKind::VARRAY_TYPE, options);
    toSourceManager.RegisterNode<ConstantTypeFormatter>(ASTKind::CONSTANT_TYPE, options);
}

void RegisterDocProcessors(ASTToFormatSource& toSourceManager, FormattingOptions& options)
{
    toSourceManager.RegisterDocProcessors<StringTypeProcessor>(DocType::STRING, options);
    toSourceManager.RegisterDocProcessors<ChoiceProcessor>(DocType::CHOICE, options);
    toSourceManager.RegisterDocProcessors<ConcatTypeProcessor>(DocType::CONCAT, options);
    toSourceManager.RegisterDocProcessors<ConcatTypeProcessor>(DocType::ALIGN, options);
    toSourceManager.RegisterDocProcessors<ConcatTypeProcessor>(DocType::LINE_SUFFIX, options);
    toSourceManager.RegisterDocProcessors<ConcatTypeProcessor>(DocType::LINE_SUFFIX_BOUNDARY, options);
    // Fill plans complete chunks and nested syntax breaks with a deterministic cost comparison.
    toSourceManager.RegisterDocProcessors<FillTypeProcessor>(DocType::FILL, options);
    toSourceManager.RegisterDocProcessors<LineProcessor>(DocType::LINE, options);
    toSourceManager.RegisterDocProcessors<ArgsProcessor>(DocType::ARGS, options);
    toSourceManager.RegisterDocProcessors<FuncArgProcessor>(DocType::FUNC_ARG, options);
    toSourceManager.RegisterDocProcessors<LambdaBodyProcessor>(DocType::LAMBDA_BODY, options);
    toSourceManager.RegisterDocProcessors<MemberAccessProcessor>(DocType::MEMBER_ACCESS, options);
    toSourceManager.RegisterDocProcessors<LambdaProcessor>(DocType::LAMBDA, options);
    toSourceManager.RegisterDocProcessors<LineDotProcessor>(DocType::LINE_DOT, options);
    toSourceManager.RegisterDocProcessors<DotProcessor>(DocType::DOT, options);
    toSourceManager.RegisterDocProcessors<SeparateProcessor>(DocType::SEPARATE, options);
    toSourceManager.RegisterDocProcessors<GroupProcessor>(DocType::GROUP, options);
    toSourceManager.RegisterDocProcessors<SoftLineWithSpaceTypeProcessor>(DocType::SOFTLINE_WITH_SPACE, options);
    toSourceManager.RegisterDocProcessors<SoftLineTypeProcessor>(DocType::SOFTLINE, options);
    toSourceManager.RegisterDocProcessors<BreakParentTypeProcessor>(DocType::BREAK_PARENT, options);
}

namespace {
class FormatCodeProcessor {
public:
    FormatCodeProcessor(const std::string& rawCode, const std::string& filepath, const Region region)
        : rawCode(rawCode), filepath(filepath), sm(), diag(), regionToFormat(region), tracker(region)
    {
        diag.SetSourceManager(&sm);
        OptionContext& optionContext = OptionContext::GetInstance();
        this->options = optionContext.GetConfigOptions();
    }

    std::optional<std::string> Run()
    {
        auto inputTokens = RunLexer(rawCode, filepath);
        if (inputTokens.empty()) {
            return "";
        }

        GlobalOptions globalOptions;
        globalOptions.outputMode = GlobalOptions::OutputMode::CHIR;
        globalOptions.commonPartCjos = {"hasValue"};
        Parser parser(inputTokens, diag, sm, false, &globalOptions);
        auto file = parser.ParseTopLevel();
        diag.EmitCategoryGroup();
        if (parser.GetDiagnosticEngine().GetErrorCount() > 0) {
            return std::nullopt;
        }

        std::string result;
        auto formatted = TransformAstToText(file, inputTokens);
        if (tracker.actuallyFormattedStart.has_value() && tracker.actuallyFormattedEnd.has_value()) {
            result = ConstructResultingText(file, inputTokens, formatted);
        } else {
            // couldn't find any ast nodes to format, should report this to user?
            result = rawCode;
            if (!regionToFormat.isWholeFile) {
                FormatSelectedCommentsInText(inputTokens, result);
            }
        }

        if (result.back() != '\n') {
            result.push_back('\n');
        }
        return result;
    }

private:
    const std::string& rawCode;
    const std::string& filepath;
    SourceManager sm;
    DiagnosticEngine diag;
    Region regionToFormat;
    RegionFormattingTracker tracker;
    FormattingOptions options;

    std::string TransformAstToText(const OwnedPtr<File>& file, const std::vector<Token>& tokens)
    {
        ASTToFormatSource astTransformer(tracker, sm);
        SetupTranformer(astTransformer);
        Doc doc = astTransformer.ASTToDoc(file.get());
        AddCommentBudgets(doc, tokens);
        return astTransformer.DocToString(doc);
    }

    std::vector<Token> GetTokensBetweenPositions(
        const std::vector<Token>& allTokens, const Cangjie::Position& start, const Cangjie::Position& end)
    {
        std::vector<Token> result;
        auto iterator = allTokens.begin();

        while (iterator != allTokens.end() && iterator->Begin() < start) {
            ++iterator;
        }
        while (iterator != allTokens.end() && iterator->End() <= end) {
            result.push_back(*iterator);
            ++iterator;
        }
        return result;
    }

    int CalculateIndentForCodeFragment(
        const std::vector<Token>& originalFragmentTokens, const std::vector<Token>& formattedFragmentTokens)
    {
        auto formattedFront = formattedFragmentTokens.front().Begin();
        auto originalFront = originalFragmentTokens.front().Begin();
        auto formattedPrefix =
            sm.GetContentBetween(Position(formattedFront.fileID, formattedFront.line, 1), formattedFront);
        auto isOnNewLineInFormattedCode = formattedPrefix.find_first_not_of(" \t") == std::string::npos;
        auto originalPrefix =
            sm.GetContentBetween(Position(originalFront.fileID, originalFront.line, 1), originalFront);
        auto isOnNewLineInOriginalCode = originalPrefix.find_first_not_of(" \t") == std::string::npos;
        int indentation;
        if (isOnNewLineInFormattedCode && isOnNewLineInOriginalCode) {
            indentation = formattedFront.column - 1;
        } else if (!isOnNewLineInFormattedCode && !isOnNewLineInOriginalCode) {
            auto lastSymbolInOriginalCodeColumn = formattedPrefix.find_last_not_of(" \t") + 1;
            auto indentationInFormattedText =
                (formattedFront.column - static_cast<int>(lastSymbolInOriginalCodeColumn)) - 1;
            indentation = indentationInFormattedText;
        } else if (isOnNewLineInOriginalCode && !isOnNewLineInFormattedCode) {
            indentation = originalFront.column - 1;
        } else { // !isOnNewLineInOriginal && isOnNewLineInFormattedCode
            indentation = 1;
        }
        return indentation;
    }

    std::string ConstructTextForCodeFragment(
        const std::vector<Token>& originalFileAllTokens, const std::vector<Token>& formattedTextTokens)
    {
        auto formattedBegin = tracker.actuallyFormattedStart.value();
        auto formattedEnd = tracker.actuallyFormattedEnd.value();
        auto originalFragmentTokens = GetTokensBetweenPositions(originalFileAllTokens, formattedBegin, formattedEnd);
        auto formattedFragmentTokens = formattedTextTokens;
        if (originalFragmentTokens.empty() || formattedFragmentTokens.empty()) {
            auto result = rawCode;
            FormatSelectedCommentsInText(originalFileAllTokens, result);
            return result;
        }
        auto preciseFragmentBounds = tracker.GetPreciseFragmentBounds(sm);
        if (preciseFragmentBounds.has_value()) {
            auto smallerFragments = ExtractTokensBetweenPositions(originalFragmentTokens, formattedFragmentTokens,
                preciseFragmentBounds->first, preciseFragmentBounds->second);
            if (smallerFragments.has_value()) {
                std::tie(originalFragmentTokens, formattedFragmentTokens) = smallerFragments.value();
            }
        }

        auto fragmentText = InsertComments(originalFragmentTokens, formattedFragmentTokens, sm, options,
            std::make_pair(regionToFormat.startLine, regionToFormat.endLine));
        auto contentBefore =
            sm.GetContentBetween(originalFileAllTokens.front().Begin(), originalFragmentTokens.front().Begin());
        auto contentAfter =
            sm.GetContentBetween(originalFragmentTokens.back().End(), originalFileAllTokens.back().End());

        // These pieces still have their original source positions. Comments inside
        // fragmentText have already been handled by InsertComments.
        const auto &source = sm.GetSource(originalFileAllTokens.front().Begin().fileID);
        FormatSelectedCommentsInText(originalFileAllTokens, contentBefore,
            source.PosToOffset(originalFileAllTokens.front().Begin()));
        FormatSelectedCommentsInText(originalFileAllTokens, contentAfter,
            source.PosToOffset(originalFragmentTokens.back().End()));

        (void)contentBefore.erase(contentBefore.find_last_not_of(" \t") + 1);

        auto blankLinesBeforeSnippet = originalFragmentTokens.front().Begin().line - tracker.shouldFormatBegin.line;
        if (blankLinesBeforeSnippet > 1) {
            TrimTrailingEmptyLines(contentBefore, static_cast<size_t>(blankLinesBeforeSnippet));
        }
        (void)contentBefore.erase(contentBefore.find_last_not_of(" ") + 1);

        auto blankLinesAfterSnippet = tracker.shouldFormatEnd.line - originalFragmentTokens.back().Begin().line;
        if (blankLinesAfterSnippet > 1) {
            TrimLeadingEmptyLines(contentAfter, static_cast<size_t>(blankLinesAfterSnippet - 1));
        }

        auto indentation = CalculateIndentForCodeFragment(originalFragmentTokens, formattedFragmentTokens);
        for (int i = 0; i < indentation; ++i) {
            contentBefore.push_back(' ');
        }

        return contentBefore + fragmentText + contentAfter;
    }

    void FormatSelectedCommentsInText(
        const std::vector<Token> &inputTokens, std::string &text, size_t sourceOffset = 0)
    {
        const auto sourceEnd = sourceOffset + text.size();
        // Only pass unchanged source slices here. Applying edits from right to left
        // keeps every remaining token's original byte offset valid.
        for (auto it = inputTokens.rbegin(); it != inputTokens.rend(); ++it) {
            const auto &token = *it;
            if (token.kind != TokenKind::COMMENT || token.Value().find("\n") == std::string::npos) {
                continue;
            }
            auto commentEndLine = token.Begin().line +
                static_cast<int>(std::count(token.Value().begin(), token.Value().end(), '\n'));
            if (token.Begin().line > regionToFormat.endLine || commentEndLine < regionToFormat.startLine) {
                continue;
            }
            const auto begin = sm.GetSource(token.Begin().fileID).PosToOffset(token.Begin());
            if (begin < sourceOffset || begin > sourceEnd || token.Value().size() > sourceEnd - begin) {
                continue;
            }
            const auto indent = token.Begin().column - 1;
            auto replacement = FormatCommentToken(token, indent);
            // Preserve the first line's existing prefix, whether indentation or code.
            replacement.erase(0, static_cast<size_t>(indent));
            text.replace(begin - sourceOffset, token.Value().size(), replacement);
        }
    }

    std::string ConstructResultingText(OwnedPtr<File>&, const std::vector<Token>& inputTokens, std::string& formatted)
    {
        (void)formatted.erase(0, formatted.find_first_not_of(" \t\n"));
        (void)formatted.erase(formatted.find_last_not_of(" \t\n") + 1);
        auto formattedTokens = RunLexer(formatted, "___formattedSnippet.cj");
        if (!regionToFormat.isWholeFile) {
            if (!tracker.actuallyFormattedStart.has_value() || !tracker.actuallyFormattedEnd.has_value()) {
                auto result = rawCode;
                FormatSelectedCommentsInText(inputTokens, result);
                return result;
            }
            return ConstructTextForCodeFragment(inputTokens, formattedTokens);
        } else {
            return InsertComments(inputTokens, formattedTokens, sm, options);
        }
    }

    std::vector<Token> RunLexer(const std::string& code, const std::string& path)
    {
        auto fileID = sm.AddSource(path, code);
        auto lexer = Lexer(fileID, code, diag, sm);
        return lexer.GetTokens();
    }

    void SetupTranformer(ASTToFormatSource& transformer)
    {
        RegisterNode(transformer, options);
        RegisterDeclNode(transformer, options);
        RegisterExprNode(transformer, options);
        RegisterPatternNode(transformer, options);
        RegisterTypeNode(transformer, options);
        RegisterDocProcessors(transformer, options);
    }

    void TrimTrailingEmptyLines(std::string& str, size_t maxLinesToTrim)
    {
        size_t currentPos = str.length();
        size_t lineBreakCount = 0;
        for (size_t i = str.length() - 1; i > 0; i--) {
            auto ch = str[i];
            if (!std::isspace(ch)) {
                break;
            }
            if (ch == '\n') {
                lineBreakCount++;
                currentPos = i + 1;
                if (lineBreakCount > maxLinesToTrim) {
                    break;
                }
            }
        }
        str.erase(lineBreakCount >= MAX_LINEBREAKS ? currentPos + 1 : currentPos);
    }

    void TrimLeadingEmptyLines(std::string& str, size_t maxLinesToTrim)
    {
        size_t currentPos = 0;
        size_t lineBreakCount = 0;
        for (size_t i = 0; i < str.length() - 1; i++) {
            auto ch = str[i];
            if (!std::isspace(ch)) {
                break;
            }
            if (ch == '\n') {
                lineBreakCount++;
                currentPos = i;
                if (lineBreakCount > maxLinesToTrim) {
                    break;
                }
            }
        }
        str.erase(0, currentPos);
    }
};
} // namespace

namespace {
constexpr char UTF8_BOM[] = "\xEF\xBB\xBF";

bool HasUtf8Bom(const std::string& text)
{
    return text.size() >= sizeof(UTF8_BOM) - 1 && text.compare(0, sizeof(UTF8_BOM) - 1, UTF8_BOM) == 0;
}

std::string StripUtf8Bom(const std::string& text)
{
    return HasUtf8Bom(text) ? text.substr(sizeof(UTF8_BOM) - 1) : text;
}

std::string RestoreUtf8Bom(std::string text, bool hasBom)
{
    if (hasBom) {
        text.insert(0, UTF8_BOM, sizeof(UTF8_BOM) - 1);
    }
    return text;
}

size_t GetLineStartOffset(const std::string& text, int line)
{
    if (line <= 1) {
        return 0;
    }
    size_t offset = 0;
    for (int currentLine = 1; currentLine < line; ++currentLine) {
        offset = text.find('\n', offset);
        if (offset == std::string::npos) {
            return text.size();
        }
        ++offset;
    }
    return offset;
}

ByteRange GetRequestedByteRange(const std::string& text, const Region& region)
{
    if (region.isWholeFile) {
        return {0, text.size()};
    }
    // Region line numbers are inclusive, while ByteRange is half-open. Using the next line start also includes the
    // selected line's terminator when one exists.
    auto end = region.endLine == std::numeric_limits<int>::max() ? text.size() :
        GetLineStartOffset(text, region.endLine + 1);
    return {GetLineStartOffset(text, region.startLine), end};
}

TextEdit BuildTextEdit(const std::string& original, const std::string& formatted)
{
    // Remove the common prefix and suffix so callers receive one minimal contiguous replacement.
    size_t prefixLength = 0;
    auto commonLength = std::min(original.size(), formatted.size());
    while (prefixLength < commonLength && original[prefixLength] == formatted[prefixLength]) {
        ++prefixLength;
    }
    auto isUtf8Continuation = [](char ch) { return (static_cast<unsigned char>(ch) & 0xc0) == 0x80; };
    // A byte-wise mismatch may land inside a UTF-8 code point. Expand the edit to the code point boundary.
    while (prefixLength > 0 &&
        ((prefixLength < original.size() && isUtf8Continuation(original[prefixLength])) ||
            (prefixLength < formatted.size() && isUtf8Continuation(formatted[prefixLength])))) {
        --prefixLength;
    }

    size_t suffixLength = 0;
    while (suffixLength < original.size() - prefixLength && suffixLength < formatted.size() - prefixLength &&
        original[original.size() - suffixLength - 1] == formatted[formatted.size() - suffixLength - 1]) {
        ++suffixLength;
    }
    // Discard any partial code point from the common suffix; complete trailing code points remain shared.
    while (suffixLength > 0 &&
        (isUtf8Continuation(original[original.size() - suffixLength]) ||
            isUtf8Continuation(formatted[formatted.size() - suffixLength]))) {
        --suffixLength;
    }

    auto originalEnd = original.size() - suffixLength;
    auto formattedEnd = formatted.size() - suffixLength;
    return {{prefixLength, originalEnd}, formatted.substr(prefixLength, formattedEnd - prefixLength)};
}

size_t MapOffset(size_t offset, const TextEdit& edit, bool isRangeEnd)
{
    if (offset < edit.range.start) {
        return offset;
    }
    if (offset == edit.range.start) {
        // Starts use left affinity and ends use right affinity, so an insertion at the selected range end is included.
        bool isInsertion = edit.range.start == edit.range.end;
        return isInsertion && isRangeEnd ? offset + edit.replacement.size() : offset;
    }
    if (offset < edit.range.end) {
        return isRangeEnd ? edit.range.start + edit.replacement.size() : edit.range.start;
    }

    auto removedLength = edit.range.end - edit.range.start;
    if (edit.replacement.size() >= removedLength) {
        return offset + edit.replacement.size() - removedLength;
    }
    return offset - (removedLength - edit.replacement.size());
}

ByteRange MapRange(const ByteRange& range, const TextEdit& edit)
{
    return {MapOffset(range.start, edit, false), MapOffset(range.end, edit, true)};
}
} // namespace

std::optional<FormatResult> FormatTextWithEdits(
    const std::string& rawCode, const std::string& filepath, const Region region)
{
    // UTF-8 BOM is a file signature, not source text. Keep it outside the lexer/parser pipeline and restore it
    // on the complete formatted result, as formatters such as Prettier do.
    bool hasBom = HasUtf8Bom(rawCode);
    auto sourceCode = StripUtf8Bom(rawCode);
    auto formatCode = FormatCodeProcessor(sourceCode, filepath, region);
    auto formatted = formatCode.Run();
    if (!formatted) {
        return std::nullopt;
    }

    FormatResult result;
    result.formattedText = RestoreUtf8Bom(std::move(formatted.value()), hasBom);
    result.requestedRange = GetRequestedByteRange(rawCode, region);
    result.formattedRange = result.requestedRange;
    if (result.formattedText != rawCode) {
        auto edit = BuildTextEdit(rawCode, result.formattedText);
        result.formattedRange = MapRange(result.requestedRange, edit);
        result.edits.emplace_back(std::move(edit));
    }
    return result;
}

std::optional<std::string> FormatText(const std::string& rawCode, const std::string& filepath, const Region region)
{
    auto result = FormatTextWithEdits(rawCode, filepath, region);
    if (!result) {
        return std::nullopt;
    }
    return std::move(result->formattedText);
}

namespace {
using FileStream = std::unique_ptr<std::FILE, decltype(&std::fclose)>;

std::optional<std::string> FormatFileText(const std::string& rawCode, const std::string& filepath, Region region)
{
#ifdef _WIN32
    // Preserve the parser input previously provided by Windows text-mode CRLF translation.
    if (rawCode.find("\r\n") != std::string::npos) {
        std::string normalized;
        normalized.reserve(rawCode.size());
        for (size_t i = 0; i < rawCode.size(); ++i) {
            if (rawCode[i] == '\r' && i + 1 < rawCode.size() && rawCode[i + 1] == '\n') {
                continue;
            }
            normalized.push_back(rawCode[i]);
        }
        return FormatText(normalized, filepath, region);
    }
#endif
    return FormatText(rawCode, filepath, region);
}

// Callers open in binary mode so Windows reads Ctrl+Z as a source byte.
std::optional<std::string> ReadFormattedFile(std::FILE& input, const std::string& filepath, Region regionToFormat)
{
    constexpr size_t SOURCE_READ_BUFFER_SIZE = 8192;
    std::string rawCode;
    std::array<char, SOURCE_READ_BUFFER_SIZE> buffer;
    size_t count;
    do {
        count = std::fread(buffer.data(), 1, buffer.size(), &input);
        rawCode.append(buffer.data(), count);
    } while (count == buffer.size());

    // Only a complete read can supply the bytes for the parse-error fallback.
    if (std::ferror(&input) || !std::feof(&input)) {
        Errorln("Cannot read source file: " + filepath);
        return std::nullopt;
    }
    if (regionToFormat.startLine == -1 || regionToFormat.endLine == -1) {
        regionToFormat = Region::wholeFile;
    }
    if (auto formatted = FormatFileText(rawCode, filepath, regionToFormat)) {
        return formatted;
    }
    // Keep the BOM and line endings from disk when falling back to the original text.
    return rawCode;
}

// The target can change after directory enumeration. Verify the opened handle before reading.
bool VerifyDirectorySource(std::FILE& file, const std::string& filepath)
{
#ifdef _WIN32
    const int descriptor = _fileno(&file);
    const auto handle = descriptor >= 0 ? reinterpret_cast<HANDLE>(_get_osfhandle(descriptor)) : INVALID_HANDLE_VALUE;
    BY_HANDLE_FILE_INFORMATION info {};
    const bool regular = handle != INVALID_HANDLE_VALUE && GetFileType(handle) == FILE_TYPE_DISK &&
        GetFileInformationByHandle(handle, &info) != 0 && (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
#else
    struct stat info {};
    const bool regular = fstat(fileno(&file), &info) == 0 && S_ISREG(info.st_mode);
#endif
    if (!regular) {
        Errorln("Cannot confirm that directory input is a regular file: " + filepath);
    }
    return regular;
}

std::optional<std::string> FormatDirectoryFile(const std::string& filepath)
{
    FileStream input(std::fopen(filepath.c_str(), "rb"), &std::fclose);
    if (!input) {
        Errorln("Cannot open source file: " + filepath);
        return std::nullopt;
    }
    if (!VerifyDirectorySource(*input, filepath)) {
        return std::nullopt;
    }
    return ReadFormattedFile(*input, filepath, Region::wholeFile);
}

bool FormatFileInPlace(const std::string& filepath)
{
    // Open the existing target without truncating it. Reuse the handle to preserve links during writeback.
    FileStream file(std::fopen(filepath.c_str(), "r+b"), &std::fclose);
    if (!file) {
        Errorln("Cannot open source file for in-place formatting: " + filepath);
        return false;
    }
    if (!VerifyDirectorySource(*file, filepath)) {
        return false;
    }
    auto formatted = ReadFormattedFile(*file, filepath, Region::wholeFile);
    if (!formatted) {
        return false;
    }

#ifdef _WIN32
    using FileOffset = std::int64_t;
#else
    using FileOffset = off_t;
#endif
    const auto length = formatted->size();
    if (length > static_cast<std::uintmax_t>(std::numeric_limits<FileOffset>::max())) {
        Errorln("Formatted source is too large to write: " + filepath);
        return false;
    }
    bool written = std::fseek(file.get(), 0, SEEK_SET) == 0 &&
        std::fwrite(formatted->data(), 1, length, file.get()) == length && std::fflush(file.get()) == 0;
    // Trim any old bytes past the new end only after flushing the replacement.
    if (written) {
#ifdef _WIN32
        written = _chsize_s(_fileno(file.get()), static_cast<FileOffset>(length)) == 0;
#else
        written = ftruncate(fileno(file.get()), static_cast<FileOffset>(length)) == 0;
#endif
    }
    if (std::fclose(file.release()) != 0 || !written) {
        Errorln("Cannot write formatted source file: " + filepath);
        return false;
    }
    return true;
}
} // namespace

std::optional<std::string> FormatFile(const std::string& filepath, Region regionToFormat)
{
    FileStream input(std::fopen(filepath.c_str(), "rb"), &std::fclose);
    if (!input) {
        Errorln("Cannot open source file: " + filepath);
        return std::nullopt;
    }
    return ReadFormattedFile(*input, filepath, regionToFormat);
}

std::string GetTargetName(
    const std::string& file, const std::string& fileName, const std::string& fmtDirPath, const std::string& outPath)
{
    std::string outPathRel, targetName;
    if (!outPath.empty()) {
        std::string relPathNotFName = file.substr(0, file.size() - fileName.size());
        auto relPath = FileUtil::GetRelativePath(fmtDirPath, relPathNotFName) | FileUtil::IdenticalFunc;
        outPathRel = outPath + DELIMITER + relPath;
        int creatRel = 0;
        if (!FileUtil::IsDir(outPathRel)) {
            creatRel = FileUtil::CreateDirs(outPathRel);
        }
        if (creatRel != -1) {
            targetName = outPath + DELIMITER + relPath + fileName;
        }
    } else {
        targetName = file;
    }
    return targetName;
}

int FmtDir(const std::string& fmtDirPath, const std::string& dirOutputPath)
{
    std::regex reg = std::regex("[*|;&$><`?!\\n]+");
    if (std::regex_search(fmtDirPath, reg)) {
        Errorln("The path cannot contain invalid characters: *|;&$><`?!");
        return ERR;
    }
    auto absDirPath = FileUtil::GetAbsPath(fmtDirPath) | FileUtil::IdenticalFunc;
    std::map<std::string, std::string> filesMap;
    // Preserve traversal errors in the final status while processing the collected files.
    int result = TraveDepthLimitedDirs(absDirPath, filesMap, DEPTH_OF_RECURSION, MAX_RECURSION_DEPTH) ? OK : ERR;
    for (const auto& file : filesMap) {
        if (dirOutputPath.empty()) {
            if (!FormatFileInPlace(file.first)) {
                result = ERR;
            }
            continue;
        }
        auto sourceFormat = FormatDirectoryFile(file.first);
        if (!sourceFormat) {
            result = ERR;
            continue;
        }
        /* Obtain the output file path based on the output path and retain the source file directory structure. */
        auto targetName = GetTargetName(file.first, file.second, absDirPath, dirOutputPath);
        if (targetName.empty()) {
            Errorln("Create target file error.");
            return ERR;
        }
        std::ofstream outStream(targetName, std::ios::out | std::ofstream::binary);
        if (!outStream) {
            Errorln("Create target file error.");
            return ERR;
        }
        auto length = sourceFormat->size();
        (void)outStream.write(sourceFormat->data(), static_cast<long>(length));
        outStream.close();
    }
    return result;
}
} // namespace Cangjie::Format

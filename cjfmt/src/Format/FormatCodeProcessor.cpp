// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include "Format/FormatCodeProcessor.h"
#include "Directory.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <memory>
#include <regex>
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

namespace Cangjie::Format {
using namespace Cangjie;
using namespace Cangjie::AST;

static const int MAX_LINEBREAKS = 2;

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
    toSourceManager.RegisterDocProcessors<EnumConstructorsProcessor>(DocType::ENUM_CONSTRUCTORS, options);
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

bool WriteFormattedFile(FileStream file, const std::string& formatted, const std::string& filepath)
{
    // Never truncate the target before validating the handle and completing the read.
#ifdef _WIN32
    using FileOffset = std::int64_t;
#else
    using FileOffset = off_t;
#endif
    const auto length = formatted.size();
    if (length > static_cast<std::uintmax_t>(std::numeric_limits<FileOffset>::max())) {
        Errorln("Formatted source is too large to write: " + filepath);
        return false;
    }
    bool written = std::fseek(file.get(), 0, SEEK_SET) == 0 &&
        std::fwrite(formatted.data(), 1, length, file.get()) == length && std::fflush(file.get()) == 0;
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

bool ProcessSource(const Directory& input, const Directory& output, const std::string& filepath,
    const std::string& relative, const std::string& outputPrefix)
{
    auto file = OpenDirectoryFile(input, relative, output ? FileAccess::READ : FileAccess::IN_PLACE);
    if (!file) {
        Errorln("Cannot safely open source file: " + filepath);
        return false;
    }
    auto formatted = ReadFormattedFile(*file, filepath, Region::wholeFile);
    if (!formatted) {
        return false;
    }
    if (!output) {
        return WriteFormattedFile(std::move(file), *formatted, filepath);
    }
    file.reset();
    const auto target = outputPrefix + relative;
    auto dest = OpenDirectoryFile(output, target, FileAccess::OUTPUT);
    if (!dest) {
        Errorln("Cannot safely open output file: " + target);
        return false;
    }
    return WriteFormattedFile(std::move(dest), *formatted, target);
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

int FmtDir(const std::string& fmtDirPath, const std::string& dirOutputPath)
{
    std::regex reg = std::regex("[*|;&$><`?!\\n]+");
    if (std::regex_search(fmtDirPath, reg)) {
        Errorln("The path cannot contain invalid characters: *|;&$><`?!");
        return ERR;
    }
    auto input = OpenRoot(fmtDirPath, false);
    if (!input) {
        Errorln("Cannot safely open source directory: " + fmtDirPath + ". Check permissions and avoid linked paths.");
        return ERR;
    }
    // Use the display path only for diagnostics and the output folder name, never to reopen input.
    const auto base = FileUtil::GetAbsPath(fmtDirPath);
    if (!base) {
        Errorln("Cannot resolve source directory: " + fmtDirPath);
        return ERR;
    }
    std::vector<std::string> files;
    if (!CollectSources(input, files)) {
        return ERR;
    }
    Directory output;
    if (!dirOutputPath.empty() && !files.empty()) {
        output = OpenRoot(dirOutputPath, true);
        if (!output) {
            Errorln("Create target file error. Check permissions and avoid linked paths: " + dirOutputPath);
            return ERR;
        }
    }
    const auto outputPrefix = output ? FileUtil::GetFileName(*base) + "/" : "";
    int result = OK;
    for (const auto& file : files) {
        if (!ProcessSource(input, output, FileUtil::JoinPath(*base, file), file, outputPrefix)) {
            result = ERR;
        }
    }
    return result;
}
} // namespace Cangjie::Format

// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include "CompletionImpl.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <limits>
#include <string>
#include <vector>
#include "CompletionEnv.h"
#include "DotCompleterByParse.h"
#include "KeywordCompleter.h"
#include "NormalCompleterByParse.h"
#include "../../common/SyscapCheck.h"
#include "cangjie/AST/Node.h"

#undef THIS
using namespace Cangjie;
namespace {
std::vector<Cangjie::Token> GetLineTokens(const std::vector<Cangjie::Token> &inputTokens, int line)
{
    std::vector<Cangjie::Token> res;
    for (auto &token : inputTokens) {
        if (token.Begin().line == line) {
            res.push_back(token);
        }
    }
    return res;
}

// For case: import std.xxx.{}
bool IsMultiImport(const std::vector<Cangjie::Token> &inputTokens)
{
    if (inputTokens.empty()) {
        return false;
    }
    bool hasImport = false;
    auto preTokenKind = Cangjie::TokenKind::INIT;
    for (auto &token : inputTokens) {
        if (token.kind == Cangjie::TokenKind::IMPORT) {
            hasImport = true;
        }
        if (hasImport && token.kind == Cangjie::TokenKind::LCURL && preTokenKind == Cangjie::TokenKind::DOT) {
            return true;
        }
        preTokenKind = token.kind;
    }
    return false;
}

std::string GetMultiImportPrefix(const std::vector<Cangjie::Token> &inputTokens)
{
    std::string prefix;
    std::vector<std::string> items;
    size_t i = 0;
    for (; i < inputTokens.size() && inputTokens[i].kind != Cangjie::TokenKind::LCURL; ++i) {
        if (inputTokens[i].kind == Cangjie::TokenKind::IMPORT ||
            Utils::In(inputTokens[i].kind, {Cangjie::TokenKind::PUBLIC, Cangjie::TokenKind::PRIVATE,
                                             Cangjie::TokenKind::PROTECTED, Cangjie::TokenKind::INTERNAL})) {
            continue;
        }
        if (inputTokens[i].kind == Cangjie::TokenKind::IDENTIFIER) {
            items.push_back(inputTokens[i].Value());
        }
    }

    if (i == inputTokens.size() || items.empty()) {
        return {};
    }

    prefix = items[0];
    for (size_t i = 1; i < items.size(); ++i) {
        prefix += "." + items[i];
    }
    return prefix;
}

bool InterpolationString(
    const ark::ArkAST &input, ark::DotCompleterByParse &dotCompleter, Cangjie::Position &pos, std::string &prefix)
{
    if (prefix.size() > 1 && prefix.find('.') != std::string::npos) {
        auto found = prefix.find_last_of('.');
        auto chainedName = prefix.substr(0, found);
        if (prefix.back() == '.') {
            prefix = ".";
        } else {
            const auto suffixLength = prefix.size() - found - 1;
            if (pos.column <= 0 || suffixLength >= static_cast<size_t>(pos.column)) {
                return false;
            }
            pos.column -= static_cast<int>(suffixLength);
            prefix = prefix.substr(found + 1);
        }
        dotCompleter.Complete(input, pos, chainedName);
        return true;
    }
    return false;
}

std::string GetInterpolationThisPrefix(const std::vector<Token> &tokens, size_t i, Position &pos)
{
    auto dotIndex = i + 1;
    if (tokens[i].kind != TokenKind::THIS || dotIndex >= tokens.size() || tokens[dotIndex].kind != TokenKind::DOT) {
        return {};
    }
    const auto &dot = tokens[dotIndex];
    if (pos == dot.Begin() || pos == dot.End()) {
        pos = {pos.fileID, dot.End().line, dot.End().column};
        return "this.";
    }
    auto memberIndex = dotIndex + 1;
    if (memberIndex >= tokens.size()) {
        return {};
    }
    const auto &member = tokens[memberIndex];
    if (member.kind != TokenKind::IDENTIFIER || member.Begin() != dot.End() || pos <= member.Begin() ||
        pos > member.End() || pos.line != member.Begin().line || member.Begin().column <= 0) {
        return {};
    }
    if (pos == member.End() && memberIndex + 1 < tokens.size() && tokens[memberIndex + 1].kind == TokenKind::DOT) {
        return {};
    }
    return "this." + member.Value().substr(0, static_cast<size_t>(pos.column - member.Begin().column));
}

int FindInterpolationDot(const std::vector<Token> &tokens, const Position &pos)
{
    int dotIdx = -1;
    for (size_t i = 0; i < tokens.size(); ++i) {
        const auto &nt = tokens[i];
        if (nt.kind != TokenKind::DOT) { continue; }
        if (nt.Begin() > pos) { break; }
        dotIdx = static_cast<int>(i);
        if (nt.Begin() == pos) { break; }
    }
    return dotIdx;
}

std::string GetTokenTextAtCursor(const Token &token, const Position &cur)
{
    std::string value = token.Value();
    if (cur <= token.Begin()) {
        return {};
    }
    if (token.End() > cur) {
        // Column differences are byte offsets only on the token's starting line.
        if (cur.line != token.Begin().line || token.Begin().column <= 0) {
            return {};
        }
        int offset = std::max(0, cur.column - token.Begin().column);
        value = value.substr(0, std::min(static_cast<size_t>(offset), value.size()));
    }
    return value;
}

int FindMatchingLeftParen(const std::vector<Token> &tokens, int index)
{
    int depth = 1;
    while (--index >= 0) {
        if (tokens[index].kind == TokenKind::RPAREN) {
            ++depth;
        } else if (tokens[index].kind == TokenKind::LPAREN) {
            --depth;
        }
        if (depth == 0) {
            return index;
        }
    }
    return -1;
}

int FindInterpolationChainStart(const std::vector<Token> &newTokens, int dotIdx)
{
    int chainStart = -1;
    int i = dotIdx - 1;
    while (i >= 0) {
        const auto &tk = newTokens[i];
        if (tk.kind == TokenKind::RPAREN) {
            i = FindMatchingLeftParen(newTokens, i);
            if (i < 0) {
                break;
            }
            chainStart = i--;
            continue;
        }
        if (tk.kind == TokenKind::IDENTIFIER || tk.kind == TokenKind::DOT || tk.kind == TokenKind::THIS) {
            chainStart = i--;
            continue;
        }
        break;
    }
    return chainStart;
}

std::string GetInterpolationChainPrefix(const std::vector<Token> &newTokens, Position &pos)
{
    int dotIdx = FindInterpolationDot(newTokens, pos);
    int chainStart = FindInterpolationChainStart(newTokens, dotIdx);
    if (chainStart < 0) {
        return {};
    }
    std::string text;
    for (int j = chainStart; j <= dotIdx; ++j) {
        text += newTokens[j].Value();
    }
    const auto &dot = newTokens[dotIdx];
    if (pos == dot.Begin() || pos == dot.End()) {
        pos.column = dot.End().column;
        return text;
    }
    auto memberIdx = static_cast<size_t>(dotIdx + 1);
    if (memberIdx >= newTokens.size()) {
        return {};
    }
    const auto &member = newTokens[memberIdx];
    if (member.kind == TokenKind::IDENTIFIER && member.Begin() == dot.End() &&
        member.Begin() <= pos && pos <= member.End()) {
        return text + GetTokenTextAtCursor(member, pos);
    }
    return {};
}

std::string GetInterpolationPlainPrefix(const std::vector<Token> &newTokens, const Position &pos)
{
    std::string plainRun;
    for (size_t i = 0; i < newTokens.size(); ++i) {
        const auto &nt = newTokens[i];
        if (nt.Begin() > pos) { break; }
        std::string v = GetTokenTextAtCursor(nt, pos);
        if (nt.kind == TokenKind::IDENTIFIER || nt.kind == TokenKind::DOT) {
            plainRun += v;
        } else {
            plainRun.clear();
        }
        if (nt.End() >= pos) { break; }
    }
    return plainRun;
}

std::string GetInterpolationPrefix(const ark::ArkAST &input, const StringPart &str, Position &pos)
{
    const std::string interpolation = "${";
    const auto size = interpolation.size();
    if (str.value.compare(0, size, interpolation) != 0 || str.value.size() <= size ||
        str.begin.column <= 0 || str.begin.column > std::numeric_limits<int>::max() - static_cast<int>(size) ||
        !input.packageInstance || !input.sourceManager) {
        return {};
    }
    Position exprPos = str.begin;
    exprPos.column += static_cast<int>(size);
    // An unfinished expression still contains useful tokens up to the cursor.
    std::string value = str.value.substr(size);
    if (value.back() == '}') {
        value.pop_back();
    }
    Lexer lexer(value, input.packageInstance->diag, *input.sourceManager, exprPos);
    auto tokens = lexer.GetTokens();
    for (size_t i = 0; i < tokens.size(); ++i) {
        auto thisPrefix = GetInterpolationThisPrefix(tokens, i, pos);
        if (!thisPrefix.empty()) {
            return thisPrefix;
        }
    }
    auto chainPrefix = GetInterpolationChainPrefix(tokens, pos);
    return chainPrefix.empty() ? GetInterpolationPlainPrefix(tokens, pos) : chainPrefix;
}
}

namespace ark {
thread_local Token CompletionImpl::curToken = Token(TokenKind::INIT);
thread_local bool CompletionImpl::needImport = false;
std::unordered_set<std::string> CompletionImpl::externalImportSym = {"ohos.ark_interop_macro:Interop"};

CompletionItem CodeCompletion::Render(const std::string &sortText, const std::string &prefix) const
{
    CompletionItem item;
    item.label = label;
    item.kind = kind;
    item.detail = detail;
    item.insertText = insertText;
    item.insertTextFormat = InsertTextFormat::SNIPPET;
    if (item.kind == CompletionItemKind::CIK_MODULE || item.insertText == name || item.insertText == name + "()") {
        item.insertTextFormat = InsertTextFormat::PLAIN_TEXT;
    }
    item.filterText = GetFilterText(name, prefix);
    item.additionalTextEdits = additionalTextEdits;
    item.deprecated = deprecated;
    item.sortText = sortText;
    return item;
}

void CompletionImpl::CodeComplete(const ArkAST &input,
                                  Cangjie::Position pos,
                                  CompletionResult &result,
                                  std::string &prefix)
{
    Trace::Log("CodeComplete in.");

    if (!input.file || !input.packageInstance || !input.sourceManager) {
        return;
    }
    // update pos fileID
    pos.fileID = input.fileID;
    // adjust position from IDE to AST
    pos = PosFromIDE2Char(pos);
    // set value for whether to execute import package
    needImport = ark::InImportSpec(*input.file, pos);
    PositionIDEToUTF8ForC(input, pos);

    auto index = input.GetCurToken(pos, 0, static_cast<int>(input.tokens.size()) - 1);
    if (index == -1) {
        return;
    }

    // Get completion prefix
    Token tok = input.tokens[static_cast<unsigned int>(index)];
    curToken = tok;
    prefix = GetTokenTextAtCursor(tok, pos);
    // For STRING_LITERAL, caculate accurate completino prefix.
    // If cursor isn't in interpolation, no code completion support.
    if (tok.kind == TokenKind::STRING_LITERAL || tok.kind == TokenKind::MULTILINE_STRING
        || tok.kind == TokenKind::MULTILINE_RAW_STRING || tok.kind == TokenKind::RUNE_LITERAL
        || tok.kind == TokenKind::RUNE_BYTE_LITERAL) {
        if (!input.packageInstance || !input.sourceManager) { return; }
        bool isInExpr = false;
        Lexer lexer = Lexer(input.tokens, input.packageInstance->diag, *input.sourceManager);
        auto stringParts = lexer.GetStrParts(tok);
        for (const auto &str : stringParts) {
            if (str.strKind == Cangjie::StringPart::EXPR) {
                if (str.begin <= pos && pos <= str.end) {
                    isInExpr = true;
                    prefix = GetInterpolationPrefix(input, str, pos);
                    break;
                }
            }
        }
        if (!isInExpr) {
            return;
        }
    }

    auto curLineTokens = GetLineTokens(input.tokens, pos.line);
    if (IsMultiImport(curLineTokens)) {
        // When the cursor is on an identifier right after a dot inside multi-import braces
        // (e.g., import std.{math.a), keep the original prefix so the dedicated multi-import
        // branch in FasterComplete can extract the intra-brace chain correctly.
        bool isIdentAfterDot = index > 0 &&
            input.tokens[static_cast<unsigned int>(index - 1)].kind == TokenKind::DOT &&
            input.tokens[static_cast<unsigned int>(index)].kind == TokenKind::IDENTIFIER;
        if (!isIdentAfterDot) {
            prefix = '.';
        }
    }

    // If input.semaCache is not nullptr, it's parse complete
    if (input.semaCache && input.semaCache->packageInstance && input.semaCache->packageInstance->ctx) {
        FasterComplete(input, pos, result, index, prefix);
    }
}

void CompletionImpl::FasterComplete(
    const ArkAST &input, Cangjie::Position pos, CompletionResult &result, int index, std::string &prefix)
{
    if (!input.file || !input.packageInstance || !input.semaCache || !input.semaCache->file ||
        !input.semaCache->packageInstance || !input.semaCache->packageInstance->ctx ||
        index < 0 || static_cast<size_t>(index) >= input.tokens.size()) {
        return;
    }
    auto &importManager =
        needImport ? input.packageInstance->importManager : input.semaCache->packageInstance->importManager;
    DotCompleterByParse dotCompleter(*(input.semaCache->packageInstance->ctx), result, importManager,
        input.semaCache->file->filePath);

    // Completion action implement by DotCompleter.
    // Interpolation String: "${obja.b}"
    if (InterpolationString(input, dotCompleter, pos, prefix)) {
        return;
    }

    // Named parameter completion
    // Only attempt when not in dot completion mode (i.e., prefix is not "." and previous token is not DOT)
    bool isDotContext = (prefix == ".") ||
                        (index > 0 && input.tokens[static_cast<unsigned int>(index - 1)].kind == Cangjie::TokenKind::DOT);

    if (!isDotContext) {
        size_t originalSize = result.completions.size();
        NamedParameterComplete(input, pos, result, index, prefix);

        // If named parameter completions were successfully generated, return directly without proceeding
        // to normal completion, giving higher priority to named parameters
        if (result.completions.size() > originalSize) {
            return;
        }
    }

    int firstTokIdxInLine = GetFirstTokenOnCurLine(input.tokens, pos.line);
    Token prevTokOfPrefix = Token(TokenKind::INIT);
    Token firstTokInLine = Token(TokenKind::INIT);
    if (firstTokIdxInLine != -1) {
        firstTokInLine = input.tokens[firstTokIdxInLine];
    }
    if (index > 0) {
        prevTokOfPrefix = input.tokens[static_cast<unsigned int>(index - 1)];
    }
    int dotIndex = GetDotIndexPos(input.tokens, index, firstTokIdxInLine);
    if (dotIndex != -1 && IsPreambleComplete(input, firstTokInLine.kind, firstTokIdxInLine)) {
        if (prevTokOfPrefix.kind == TokenKind::AS) { return; }
        auto beforeKind = prevTokOfPrefix.kind != TokenKind::COMMA && prevTokOfPrefix.kind != TokenKind::LCURL &&
                          prevTokOfPrefix.kind != TokenKind::DOT && prefix != ".";
        if (beforeKind) {
            CodeCompletion asToken;
            asToken.name = asToken.label = asToken.insertText = "as";
            asToken.kind = CompletionItemKind::CIK_KEYWORD;
            result.completions.push_back(asToken);
            return;
        }
    }

    // If the prevToken is INTEGER_LITERAL or FLOAT_LITERAL, no completion is provided.
    // If a letter is entered after the dot, completion is provided.
    // let a = 100.     <--  no completion provided
    //            ^
    // let a = 100.p    <--  completion provided
    //             ^
    if (Utils::In(prevTokOfPrefix.kind, {TokenKind::INTEGER_LITERAL, TokenKind::FLOAT_LITERAL})) {
        return;
    }

    // Import Spec: import pkg.[item]
    // Fully qualified Type: xxx.[item]
    if (prefix == ".") {
        auto chainedName = GetChainedName(input, pos, index, firstTokIdxInLine);
        dotCompleter.Complete(input, pos, chainedName);
        return;
    }

    // Multi-import with identifier after dot: import std.{math.a}
    // Extract the chain inside braces via GetChainedNameComplex, then concatenate
    // with the multi-import prefix (the part before '{') to form the full package path.
    if (prevTokOfPrefix.kind == TokenKind::DOT && index > 1) {
        auto multiImportTokens = GetLineTokens(input.tokens, pos.line);
        if (IsMultiImport(multiImportTokens)) {
            pos.column = prevTokOfPrefix.Begin().column + 1;
            pos.line = prevTokOfPrefix.Begin().line;
            int possibleChainedBegin = GetChainedPossibleBegin(input, firstTokIdxInLine);
            auto chainedName = GetChainedNameComplex(input, possibleChainedBegin, index - 2);
            if (!chainedName.empty()) {
                chainedName = GetMultiImportPrefix(multiImportTokens) + CONSTANTS::DOT() + chainedName;
            } else {
                chainedName = GetMultiImportPrefix(multiImportTokens);
            }
            dotCompleter.Complete(input, pos, chainedName);
            return;
        }
    }

    // Import Spec: import pkg.v[item]
    // Fully qualified Type: xxx.v[item]
    if (prevTokOfPrefix.kind == TokenKind::DOT) {
        if (index > 1) {
            pos.column = prevTokOfPrefix.Begin().column + 1;
            pos.line = prevTokOfPrefix.Begin().line;
            auto chainedName = GetChainedNameComplex(input, firstTokIdxInLine, index - 2);
            dotCompleter.Complete(input, pos, chainedName);
            return;
        }
    }

    // For word wrap dot completion
    // class A {
    //     func foo() {}
    // }
    // eg: let a = A().\n <- this is Token NL
    //     fo <- this is completion position
    int offset = 2; // Offset between prefix and dot
    if (prevTokOfPrefix.kind == TokenKind::NL && index > offset) {
        size_t prevTokenIdxOfNL = static_cast<unsigned int>(index - offset);
        Token prevTokenOfNL = input.tokens[prevTokenIdxOfNL];
        if (prevTokenOfNL.kind == TokenKind::DOT) {
            pos.column = prevTokenOfNL.Begin().column + 1;
            pos.line = prevTokenOfNL.Begin().line;
            auto chainedName = GetChainedNameComplex(input, firstTokIdxInLine, index - offset);
            dotCompleter.Complete(input, pos, chainedName);
            return;
        }
    }

    // Completion action implement by NormalCompleter.
    NormalParseImpl(input, pos, result, index, prefix);
}

std::string CompletionImpl::GetChainedName(const ArkAST &input, const Cangjie::Position &pos,
                                            int index, int firstTokIdxInLine)
{
    int possibleChainedBegin = GetChainedPossibleBegin(input, firstTokIdxInLine);
    auto chainedName = GetChainedNameComplex(input, possibleChainedBegin, index - 1);
    auto curLineTokens = GetLineTokens(input.tokens, pos.line);
    if (IsMultiImport(curLineTokens)) {
        chainedName = chainedName.empty() ? GetMultiImportPrefix(curLineTokens)
                                            : GetMultiImportPrefix(curLineTokens) + CONSTANTS::DOT() + chainedName;
    }
    return chainedName;
}

void CompletionImpl::AutoImportPackageComplete(const ArkAST &input, CompletionResult &result, const std::string &prefix)
{
    auto index = CompilerCangjieProject::GetInstance()->GetIndex();
    if (!index) {
        return;
    }
    if (!input.file || !input.file->package || !input.file->curPackage) {
        return;
    }
    auto pkgName = input.file->curPackage->fullPackageName;
    auto curModule = CompilerCangjieProject::GetInstance()->GetModuleNameByFile(input.file->filePath, pkgName);
    bool includeScriptRequire = CompilerCangjieProject::GetInstance()->IsBuildScriptFile(input.file->filePath);
    lsp::SymbolSearchContext context{pkgName, curModule, includeScriptRequire};
    auto textEditRange = CompletionEnv::GetEditRangeForAutoImport(input);
    SyscapCheck syscap(curModule);
    std::unordered_map<lsp::SymbolID, std::vector<size_t>> AddedOhosSymIdToIndexsMap;
    std::unordered_set<lsp::SymbolID> AddedKitSymIds;
    const std::string ohosPrefix = "ohos.";
    const std::string kitPrefix = "kit.";
    // LCOV_EXCL_START
    index->FindImportSymsOnCompletion(std::make_pair(result.normalCompleteSymID, result.importDeclsSymID),
        context, prefix,
        [&result, &textEditRange, &syscap, &AddedOhosSymIdToIndexsMap, &ohosPrefix](const std::string &pkg,
            const lsp::Symbol &sym, const lsp::CompletionItem &completionItem) {
            if (!sym.syscap.empty() && !syscap.CheckSysCap(sym.syscap)) {
                return;
            }
            CodeCompletion completion;
            std::string fullSymName = pkg + ":" + sym.name;
            if (externalImportSym.count(fullSymName)) {
                CompletionImpl::HandleExternalSymAutoImport(result, pkg, sym, completionItem, textEditRange);
                return;
            }
            auto astKind = sym.kind;
            completion.deprecated = sym.isDeprecated;
            completion.kind = ItemResolverUtil::ResolveKindByASTKind(astKind);
            completion.name = sym.name;
            completion.label = completionItem.label;
            completion.insertText = completionItem.insertText;
            completion.detail = "import " + pkg;
            TextEdit textEdit;
            textEdit.range = textEditRange;
            textEdit.newText = "import " + pkg + "." + sym.name + "\n";
            completion.additionalTextEdits = std::vector<TextEdit>{textEdit};
            completion.sortType = SortType::AUTO_IMPORT_SYM;
            result.completions.push_back(completion);
            if (pkg.rfind(ohosPrefix, 0) == 0) {
                AddedOhosSymIdToIndexsMap[sym.id].emplace_back(result.completions.size() - 1);
            }
        });


    index->FindImportReExportSymsOnCompletion(std::make_pair(result.normalCompleteSymID, result.importDeclsSymID),
        pkgName, curModule, prefix, [&result, &textEditRange, &AddedOhosSymIdToIndexsMap, &AddedKitSymIds,
        &ohosPrefix](const std::string &pkg, const lsp::ReExportSymbol &sym,
        const lsp::CompletionItem &completionItem) {
            const std::string kitPrefix = "kit";
            bool isKitPkg = pkg.rfind(kitPrefix, 0) == 0;
            if (isKitPkg) {
                AddedKitSymIds.insert(sym.id);
            }
            if (isKitPkg && AddedOhosSymIdToIndexsMap.count(sym.id)) {
                for (auto idx: AddedOhosSymIdToIndexsMap[sym.id]) {
                    result.completions[idx].show = false;
                }
            }
            CodeCompletion completion;
            auto astKind = sym.kind;
            completion.deprecated = false;
            completion.kind = ItemResolverUtil::ResolveKindByASTKind(astKind);
            completion.name = sym.name;
            completion.label = completionItem.label;
            completion.insertText = completionItem.insertText;
            completion.detail = "import " + pkg;
            TextEdit textEdit;
            textEdit.range = textEditRange;
            textEdit.newText = "import " + pkg + "." + sym.name + "\n";
            completion.additionalTextEdits = std::vector<TextEdit>{textEdit};
            completion.sortType = SortType::AUTO_IMPORT_SYM;
            if (pkg.rfind(ohosPrefix, 0) == 0) {
                if (AddedKitSymIds.count(sym.id) || (AddedOhosSymIdToIndexsMap.count(sym.id) &&
                    !AddedOhosSymIdToIndexsMap[sym.id].empty() &&
                    result.completions[AddedOhosSymIdToIndexsMap[sym.id][0]].show == false)) {
                    completion.show = false;
                }
                AddedOhosSymIdToIndexsMap[sym.id].emplace_back(result.completions.size());
            }
            result.completions.push_back(completion);
        }
    );
}

bool CompletionImpl::IsAlreadyImportedIf(const ArkAST &input)
{
    const std::string IFPACKAGE = "ohos.arkui.component.ifcomponent";
    if (!input.semaCache || !input.semaCache->file || !input.semaCache->packageInstance) {
        return true;
    }
    auto ifDecls =
        input.semaCache->packageInstance->importManager.GetImportedDeclsByName(*input.semaCache->file, "If");
    for (auto decl : ifDecls) {
        if (decl && decl->fullPackageName == IFPACKAGE) {
            return true;
        }
    }
    return false;
}

bool AutoImportIfComponentHandler(const std::vector<Symbol*> &syms, Position pos, size_t idx)
{
    if (idx >= syms.size() || !syms[idx] || !syms[idx]->node) {
        return false;
    }
    auto sym = syms[idx];
    if (sym->node->begin > pos || sym->node->end <= pos) {
        return AutoImportIfComponentHandler(syms, pos, ++idx);
    }
    auto me = DynamicCast<MacroExpandDecl>(sym->node);
    if (me && me->identifier == "Component") {
        return true;
    }
    return AutoImportIfComponentHandler(syms, pos, ++idx);
}

bool AutoImportIfBuildFuncHandler(const std::vector<Symbol*> &syms, Position pos, size_t idx)
{
    if (idx >= syms.size() || !syms[idx] || !syms[idx]->node) {
        return false;
    }
    auto sym = syms[idx];
    if (sym->node->begin > pos || sym->node->end <= pos) {
        return AutoImportIfBuildFuncHandler(syms, pos, ++idx);
    }
    auto fd = DynamicCast<FuncDecl>(sym->node);
    if (fd && fd->identifier == "build") {
        return AutoImportIfComponentHandler(syms, pos, ++idx);
    }
    return AutoImportIfBuildFuncHandler(syms, pos, ++idx);
}

bool AutoImportIfContainerHandler(const std::vector<Symbol*> &syms, Position pos, size_t idx)
{
    if (idx >= syms.size() || !syms[idx] || !syms[idx]->node) {
        return false;
    }
    auto sym = syms[idx];
    if (sym->node->begin > pos || sym->node->end <= pos) {
        return AutoImportIfContainerHandler(syms, pos, ++idx);
    }

    const static std::set<std::string> CONTAINER_COMPONENTS = {"Badge", "Blank", "Column", "ColumnSplit",
        "Counter", "Flex", "Gauge", "Grid", "Menu", "MenuItemGroup", "GridContainer",
        "List", "ListItemGroup", "ListItem", "Navigator", "Panel", "Refresh",
        "Row", "RowSplit", "Scroll", "Shape", "Stack", "StepperItem",
        "Swiper", "TabContent", "Tabs", "TextTimer", "Navigation", "NavDestination",
        "SideBarContainer", "RelativeContainer", "RichEditor", "WaterFlow", "FlowItem",
        "__Recycle__", "WithTheme", "Hyperlink", "GridCol", "GridItem", "GridRow",
        "ScrollBar", "NavRouter", "ContainerSpan", "FromLink", "FolderStack",
        "AtomicServiceNavigation"};

    auto ce = DynamicCast<CallExpr>(sym->node);
    if (ce && CONTAINER_COMPONENTS.count(sym->name)) {
        return AutoImportIfBuildFuncHandler(syms, pos, ++idx);
    }
    return false;
}

bool AutoImportIfHandlerLambdaBodyHandler(const std::vector<Symbol*> &syms, Position pos, size_t idx)
{
    if (idx >= syms.size() || !syms[idx] || !syms[idx]->node) {
        return false;
    }
    auto sym = syms[idx];
    if (sym->node->begin > pos || sym->node->end <= pos) {
        return AutoImportIfHandlerLambdaBodyHandler(syms, pos, ++idx);
    }
    auto le = DynamicCast<LambdaExpr>(sym->node);
    if (le && le->funcBody && le->funcBody->body->begin < pos && le->funcBody->body->end > pos) {
        return AutoImportIfContainerHandler(syms, pos, ++idx);
    }
    return false;
}

bool AutoImportIfFuncBodyHandler(const std::vector<Symbol*> &syms, Position pos, size_t idx)
{
    if (idx >= syms.size() || !syms[idx] || !syms[idx]->node) {
        return false;
    }
    auto sym = syms[idx];
    if (sym->node->begin >= pos || sym->node->end <= pos) {
        return AutoImportIfFuncBodyHandler(syms, pos, ++idx);
    }
    auto fb = DynamicCast<FuncBody>(sym->node);
    if (fb && fb->body && fb->body->begin < pos && fb->body->end > pos) {
        return AutoImportIfHandlerLambdaBodyHandler(syms, pos, ++idx);
    }
    return false;
}

bool CheckCodeStructureCondition(const std::vector<Symbol*> &syms, Position pos)
{
    return AutoImportIfFuncBodyHandler(syms, pos, 0);
}

IfImportInfo CompletionImpl::GetIfImportInfo(const ArkAST &input, Position pos, const std::string &prefix)
{
    IfImportInfo info;
    if (!MessageHeaderEndOfLine::GetIsDeveco() || Options::GetInstance().IsOptionSet("test")) {
        return info;
    }

    std::string lowerPrefix = prefix;
    std::transform(lowerPrefix.begin(), lowerPrefix.end(), lowerPrefix.begin(),
        [](unsigned char c) { return std::tolower(c); });
    if (lowerPrefix != "i" && lowerPrefix != "if") {
        return info;
    }
    if (!input.semaCache || !input.semaCache->file || !input.semaCache->packageInstance ||
        !input.semaCache->packageInstance->ctx || IsAlreadyImportedIf(input)) {
        return info;
    }

    pos.column -= static_cast<int>(prefix.size());
    std::string query = "_ = (" + std::to_string(input.semaCache->fileID) + ", " +
        std::to_string(pos.line) + ", " + std::to_string(pos.column) + ")";

    auto syms = SearchContext(input.semaCache->packageInstance->ctx, query);
    if (CheckCodeStructureCondition(syms, pos)) {
        info.needImport = true;
        info.textEditRange = CompletionEnv::GetEditRangeForAutoImport(input);
        info.importText = "import kit.ArkUI.If";
    }
    return info;
}
// LCOV_EXCL_STOP
void CompletionImpl::GenerateNamedArgumentCompletion(ark::CompletionResult &result, const std::string &prefix, std::unordered_set<std::string> usedNamedParams, int positionalsUsed, std::unordered_set<std::string> suggestedParamNames, const std::vector<OwnedPtr<FuncParamList>> &paramLists, int paramIndex)
{
    for (const auto &paramList : paramLists) {
        if (!paramList) {
            continue;
        }

        for (const auto &param : paramList->params) {
            if (!param) {
                paramIndex++;
                continue;
            }

            std::string paramName = param->identifier;

            // 1. Check '!' (named parameter definition flag)
            bool isNamedParamDef = (param->notMarkPos.line != 0 || param->notMarkPos.column != 0);

            // 2. Check if already satisfied by positional parameters (only for non-named parameters)
            if (!isNamedParamDef && paramIndex < positionalsUsed) {
                // If it's a non-named parameter (no !) and has been consumed by previous positional parameters, skip
                paramIndex++;
                continue;
            }

            // 3. Filter out already used as named parameters or already suggested by other overloads
            if (usedNamedParams.count(paramName) || suggestedParamNames.count(paramName)) {
                paramIndex++;
                continue;
            }

            // 4. Filter by prefix
            if (paramName.size() < prefix.size() || paramName.find(prefix) != 0) {
                paramIndex++;
                continue;
            }

            // 5. Construct completion item (and record suggested names to prevent duplicate additions from other overloads)
            suggestedParamNames.insert(paramName);

            ark::CodeCompletion completion;
            completion.name = paramName;
            completion.label = paramName;
            completion.kind = ark::CompletionItemKind::CIK_VARIABLE;
            completion.detail = "Named Argument";
            completion.insertText = paramName + ": ";
            completion.sortType=SortType::KEYWORD;

            if (isNamedParamDef) {
                result.completions.push_back(completion);
            }
            paramIndex++;
        }
    }
}

void CompletionImpl::NamedParameterComplete(const ark::ArkAST &input, const Cangjie::Position &pos,
                                            ark::CompletionResult &result, int index, const std::string &prefix)
{
    (void)pos;
    int lparenIndex = -1;
    if (!CheckNamedParameter(input, index, lparenIndex)) {
        return;
    }

    // 3. Get all overloads of the function
    int funcNameIndex = lparenIndex - 1;
    ark::Token funcToken = input.tokens[funcNameIndex];

    std::vector<Cangjie::AST::FuncDecl*> funcDeclsWithOverride;

    auto decls = input.semaCache->GetOverloadDecls(funcToken);
    for (auto &decl : decls) {
        auto *funcDecl = dynamic_cast<Cangjie::AST::FuncDecl*>(decl.get());
        if (funcDecl) {
            funcDeclsWithOverride.push_back(funcDecl);
        }
    }

    if (funcDeclsWithOverride.empty()) {
        return;
    }

    // 4. Analyze current parameter input status
    // 4.1 Collect already used named parameters
    std::unordered_set<std::string> usedNamedParams;
    for (int i = lparenIndex + 1; i < index; ++i) {
        // Heuristic rule: Identifier followed immediately by Colon (:)
        if (input.tokens[i].kind == Cangjie::TokenKind::IDENTIFIER &&
            (static_cast<size_t>(i + 1) < input.tokens.size()) &&
            input.tokens[i+1].kind == Cangjie::TokenKind::COLON) {
            usedNamedParams.insert(input.tokens[i].Value());
        }
    }

    // 4.2 Count consumed positional arguments
    int positionalsUsed = 0;
    for (int i = lparenIndex + 1; i < index; ++i) {
        if (input.tokens[i].kind == Cangjie::TokenKind::COMMA) {
            positionalsUsed++;
        }
    }
    // If the cursor is after the left parenthesis and the token before the cursor is not a comma,
    // then the currently typed argument also counts as a consumed position.
    if (index > lparenIndex + 1 && input.tokens[index - 1].kind != Cangjie::TokenKind::COMMA) {
        positionalsUsed++;
    }

    // Used for deduplication across overloads
    std::unordered_set<std::string> suggestedParamNames;

    // 5. Iterate through all function overloads and their parameters
    for (auto *funcDecl : funcDeclsWithOverride) {
        if (!funcDecl->funcBody) {
            continue;
        }

        // Calculate the total number of parameters for the current overload
        const auto &paramLists = funcDecl->funcBody->paramLists;
        int totalParamCount = 0;
        for (const auto &pList : paramLists) {
            if (pList) {
                totalParamCount += static_cast<int>(pList->params.size());
            }
        }

        // If the number of consumed positional arguments exceeds the total number of parameters
        // in this overload, this overload does not match, skip it.
        if (totalParamCount < positionalsUsed) {
            continue;
        }

        int paramIndex = 0;

        GenerateNamedArgumentCompletion(result, prefix, usedNamedParams, positionalsUsed, suggestedParamNames, paramLists, paramIndex);
    }
}

bool CompletionImpl::CheckNamedParameter(const ark::ArkAST &input, const int index, int &lparenIndex)
{
    // 1. Must have semantic cache
    if (!input.semaCache) {
        return false;
    }

    // 2. Backtrack to find the current function call's left parenthesis '('
    int balance = 0;

    // Start scanning from the previous token of the current token
    int startIndex = index - 1;
    if (startIndex < 0) {
        return false;
    }

    for (int i = startIndex; i >= 0; --i) {
        auto kind = input.tokens[i].kind;
        if (kind == Cangjie::TokenKind::RPAREN || kind == Cangjie::TokenKind::RSQUARE || kind == Cangjie::TokenKind::RCURL) {
            balance++;
        } else if (kind == Cangjie::TokenKind::LPAREN || kind == Cangjie::TokenKind::LSQUARE || kind == Cangjie::TokenKind::LCURL) {
            if (balance > 0) {
                balance--;
            } else if (kind == Cangjie::TokenKind::LPAREN) {
                // Found the left parenthesis of the current level
                lparenIndex = i;
                break;
            } else {
                // Found other opening brackets, stop
                return false;
            }
        } else if (kind == Cangjie::TokenKind::SEMI) {
            // Encountered semicolon, exceeded function call scope
            return false;
        }
    }

    if (lparenIndex <= 0) {
        return false; // Not found or left parenthesis is the first token
    }
    return true;
}
// LCOV_EXCL_START
void CompletionImpl::HandleExternalSymAutoImport(CompletionResult &result, const std::string &pkg,
    const lsp::Symbol &sym, const lsp::CompletionItem &completionItem, Range textEditRange)
{
    if (sym.name == "Interop" && pkg == "ohos.ark_interop_macro") {
        CodeCompletion completion;
        auto astKind = sym.kind;
        completion.deprecated = sym.isDeprecated;
        completion.kind = ItemResolverUtil::ResolveKindByASTKind(astKind);
        completion.name = sym.name;
        completion.label = completionItem.label;
        completion.insertText = completionItem.insertText;
        completion.detail = "import " + pkg;
        ark::TextEdit textEdit;
        textEdit.range = textEditRange;
        textEdit.newText = "import ohos.ark_interop_macro.*\nimport ohos.ark_interop.*\n";
        completion.additionalTextEdits = std::vector<TextEdit>{textEdit};
        completion.sortType = SortType::AUTO_IMPORT_SYM;
        result.completions.push_back(completion);
        return;
    }
}
// LCOV_EXCL_STOP
void CompletionImpl::NormalParseImpl(
    const ArkAST &input, const Cangjie::Position &pos, CompletionResult &result, int index, std::string &prefix)
{
    if (!input.file || !input.packageInstance || !input.semaCache || !input.semaCache->file ||
        !input.semaCache->packageInstance || !input.semaCache->packageInstance->ctx ||
        index < 0 || static_cast<size_t>(index) >= input.tokens.size()) {
        return;
    }
    TokenKind beforePrefixKind = TokenKind::INIT;
    if (index > 0) {
        beforePrefixKind = input.tokens[static_cast<unsigned int>(index - 1)].kind;
    }

    bool afterDoubleColon = false;
    // if package name has org name, check beforePrefixKind and change token position
    if (beforePrefixKind == TokenKind::DOUBLE_COLON && index >= 3) { // package org :: is three tokens
        beforePrefixKind = input.tokens[static_cast<unsigned int>(index - 3)].kind; // package org :: is three tokens
        afterDoubleColon = true;
    }

    auto &importManager =
        needImport ? input.packageInstance->importManager : input.semaCache->packageInstance->importManager;
    NormalCompleterByParse normalCompleter(result, &importManager, *(input.semaCache->packageInstance->ctx), prefix);

    // Complete package name.
    // package [name]
    // macro package [name]
    if (beforePrefixKind == TokenKind::PACKAGE) {
        normalCompleter.CompletePackageSpec(input, afterDoubleColon);
        return;
    }

    // NormalComplete only need supply module name in Import Spec.
    // modifier? import [module]
    // modifier? import {[module] }
    // modifier? import {std.collection.ArrayList, [module]}
    if (IsPreamble(input, pos)) {
        if (!input.file->curPackage) { return; }
        auto curModule = CompilerCangjieProject::GetInstance()->GetModuleNameByFile(
            input.file->filePath, input.file->curPackage->fullPackageName);
        bool includeScriptRequire = CompilerCangjieProject::GetInstance()->IsBuildScriptFile(input.file->filePath);
        afterDoubleColon = afterDoubleColon | IsImportHasOrg(input, pos);
        normalCompleter.CompleteModuleName(curModule, afterDoubleColon, includeScriptRequire);
        return;
    }

    // recognize typing identifier[just same as keyword] of toplevel like decls which shouldn't to be completed
    // e.g. func is, class case, enum in, ...
    // expect cases like : func param decl, enum constructor
    if (KeywordCompleter::keyWordKinds.count(curToken.kind) &&
        KeywordCompleter::declKeyWordKinds.count(FindPreFirstValidTokenKind(input, index))) {
        return;
    }

    // No code completion needed in identifier of Decl.
    if (!normalCompleter.Complete(input, pos)) {
        return;
    }

    auto ifImportInfo = GetIfImportInfo(input, pos, prefix);
    KeywordCompleter::Complete(result, ifImportInfo);

    if (Options::GetInstance().IsOptionSet("disableAutoImport")) {
        return;
    }

    AutoImportPackageComplete(input, result, prefix);
}

int CompletionImpl::GetChainedPossibleBegin(const ArkAST &input, int firstTokIdxInLine)
{
    if (firstTokIdxInLine < 0 || static_cast<size_t>(firstTokIdxInLine) >= input.tokens.size()) {
        return firstTokIdxInLine;
    }
    if (input.tokens[firstTokIdxInLine].kind != TokenKind::DOT) {
        return firstTokIdxInLine;
    }
    // LCOV_EXCL_START
    int qualifyPreTokenIdx = firstTokIdxInLine - 1;
    if (qualifyPreTokenIdx < 0) {
        return firstTokIdxInLine;
    }
    int preLineFirstIdx = GetFirstTokenOnCurLine(input.tokens, input.tokens[qualifyPreTokenIdx].Begin().line);
    if (preLineFirstIdx == -1) {
        return firstTokIdxInLine;
    }
    Token preLineFirstToken = input.tokens[preLineFirstIdx];
    while (preLineFirstIdx >= 0 && preLineFirstIdx - 1 >= 0
        && (input.tokens[preLineFirstIdx - 1].kind == TokenKind::NL
            || preLineFirstToken.kind == TokenKind::DOT)) {
        preLineFirstIdx--;
        preLineFirstIdx = GetFirstTokenOnCurLine(input.tokens, input.tokens[preLineFirstIdx].Begin().line);
        if (preLineFirstIdx == -1) {
            break;
        }
        preLineFirstToken = input.tokens[preLineFirstIdx];
    }
    int begin = GetFirstTokenOnCurLine(input.tokens, input.tokens[preLineFirstIdx].Begin().line);
    if (begin == -1) {
        return firstTokIdxInLine;
    }
    return begin;
    // LCOV_EXCL_STOP
}

std::string CompletionImpl::GetChainedNameComplex(const ArkAST &input, int start, int end)
{
    bool isInvalid = start > end || start < 0 || static_cast<size_t>(end) >= input.tokens.size();
    if (isInvalid) {
        return "";
    }

    std::string chainedName;
    std::stack<TokenKind> quoteStack = {};
    std::set<TokenKind> identifier = {TokenKind::IDENTIFIER, TokenKind::SUPER, TokenKind::THIS, TokenKind::QUEST,
                                      TokenKind::PUBLIC, TokenKind::PRIVATE, TokenKind::PROTECTED, TokenKind::OVERRIDE,
                                      TokenKind::ABSTRACT, TokenKind::OPEN, TokenKind::REDEF, TokenKind::SEALED};
    std::set<TokenKind> leftPunct = {TokenKind::LSQUARE, TokenKind::LT, TokenKind::LPAREN};
    std::set<TokenKind> rightPunct = {TokenKind::RSQUARE, TokenKind::GT, TokenKind::RPAREN};
    std::map<TokenKind, TokenKind> quoteMap = {{TokenKind::RPAREN, TokenKind::LPAREN},
                                               {TokenKind::GT, TokenKind::LT},
                                               {TokenKind::RSQUARE, TokenKind::LSQUARE}};
    size_t zeroPos = 0;
    bool hasDot = true;
    bool skipQuest = false;
    for (size_t i = static_cast<size_t>(end) + 1; i-- > static_cast<size_t>(start);) {
        if (input.tokens[i].kind == TokenKind::NL) {
            continue;
        }
        if (skipQuest) {
            skipQuest = false;
            continue;
        }
        if (rightPunct.find(input.tokens[i].kind) != rightPunct.end()) {
            quoteStack.push(input.tokens[i].kind);
        } else if (leftPunct.find(input.tokens[i].kind) != leftPunct.end()) {
            if (quoteStack.empty() || quoteMap[quoteStack.top()] != input.tokens[i].kind) {
                continue;
            }
            quoteStack.pop();
            continue;
        }
        if (!quoteStack.empty()) {
            continue;
        }
        if (!hasDot && (input.tokens[i].kind == TokenKind::DOT || input.tokens[i].kind == TokenKind::DOUBLE_COLON)) {
            hasDot = true;
            (void)chainedName.insert(zeroPos, input.tokens[i].Value());
        } else if (hasDot && identifier.find(input.tokens[i].kind) != identifier.end()) {
            (void)chainedName.insert(zeroPos, input.tokens[i].Value());
            if (input.tokens[i].kind == TokenKind::QUEST && i > 0) {
                (void)chainedName.insert(zeroPos, input.tokens[i - 1].Value());
                skipQuest = true;
            }
            hasDot = false;
        } else {
            break;
        }
    }
    if (!quoteStack.empty()) {
        return "";
    }
    return chainedName;
}

bool CompletionImpl::IsPreambleComplete(const ArkAST &input,
                                        const TokenKind firstTokenKind,
                                        const int firstTokenIndexOnLine)
{
    if (firstTokenKind == TokenKind::PACKAGE) {
        return true;
    }

    if (firstTokenIndexOnLine < 0 || static_cast<size_t>(firstTokenIndexOnLine) >= input.tokens.size()) {
        return false;
    }
    const auto line = input.tokens[static_cast<size_t>(firstTokenIndexOnLine)].Begin().line;
    for (size_t index = static_cast<size_t>(firstTokenIndexOnLine); index < input.tokens.size(); ++index) {
        const auto &token = input.tokens[index];
        if (token.Begin().line != line) {
            break;
        }
        if (token.kind == TokenKind::IMPORT) {
            return true;
        }
    }
    return false;
}

bool CompletionImpl::IsPreamble(const ArkAST &input, Cangjie::Position pos)
{
    for (const auto &im : input.file->imports) {
        if (pos <= im->end) {
            return true;
        }
    }
    return false;
}

bool CompletionImpl::IsImportHasOrg(const ArkAST &input, Cangjie::Position pos)
{
    for (const auto &im : input.file->imports) {
        if (pos <= im->end) {
            return im->content.kind == Cangjie::AST::ImportKind::IMPORT_MULTI
                && im->content.hasDoubleColon && pos > im->content.leftCurlPos;
        }
    }
    return false;
}
} // namespace ark

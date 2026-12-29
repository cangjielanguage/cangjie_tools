// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include "Protocol.h"
#include "URI.h"

namespace {
ark::lsp::SymbolID ParseSymbolID(std::string symbol)
{
#ifndef NO_EXCEPTIONS
    try {
#endif
        return std::stoull(symbol);
#ifndef NO_EXCEPTIONS
    } catch (...) {
        return ark::lsp::INVALID_SYMBOL_ID;
    }
#endif
}

void AddCommandExtraOption(nlohmann::json &reply, const std::string &key, const std::string &value)
{
    if (!value.empty() && (value.front() == '[' || value.front() == '{')) {
        nlohmann::json parsed = nlohmann::json::parse(value, nullptr, false);
        if (!parsed.is_discarded()) {
            reply[key] = std::move(parsed);
            return;
        }
    }
    reply[key] = value;
}

void AddCommandExtraOptions(nlohmann::json &reply, const std::map<std::string, std::string> &extraOptions)
{
    for (const auto &[key, value] : extraOptions) {
        AddCommandExtraOption(reply, key, value);
    }
}
}

namespace ark {
using namespace Cangjie;

std::string MessageHeaderEndOfLine::eol = "\r\n\r\n";
bool MessageHeaderEndOfLine::isDeveco = false;

bool FromJSON(const nlohmann::json &params, DidOpenTextDocumentParams &reply)
{
    nlohmann::json textDocument = params["textDocument"];
    if (!textDocument.is_object()) {
        return false;
    }
    if (textDocument["uri"].is_null() || textDocument["languageId"].is_null() ||
        textDocument["version"].is_null() || textDocument["text"].is_null()) {
        return false;
    }
    if (textDocument["languageId"] != "Cangjie") {
        return false;
    }
    reply.textDocument.uri.file = textDocument.value("uri", "");
    reply.textDocument.languageId = textDocument.value("languageId", "");
    reply.textDocument.version = textDocument.value("version", -1);
    reply.textDocument.text = textDocument.value("text", "");
    return true;
}

bool FromJSON(const nlohmann::json &params, TextDocumentPositionParams &reply)
{
    if (!params["textDocument"].is_object() || !params["position"].is_object()) {
        return false;
    }

    nlohmann::json textDocument = params["textDocument"];
    if (textDocument["uri"].is_null()) {
        return false;
    }
    reply.textDocument.uri.file = textDocument.value("uri", "");

    nlohmann::json position = params["position"];
    if (!position.is_object() || position["line"].is_null() || position["character"].is_null()) {
        return false;
    }
    reply.position.line = position.value("line", -1);
    reply.position.column = position.value("character", -1);

    return true;
}

bool FromJSON(const nlohmann::json &params, CrossLanguageJumpParams &reply)
{
    reply.packageName = params["packageName"];
    reply.name = params["name"];
    reply.outerName = params.value("outerName", "");
    reply.isCombined = params.value("isCombined", false);
    return true;
}

bool FromJSON(const nlohmann::json &params, OverrideMethodsParams &reply)
{
    if (!params["textDocument"].is_object() || !params["position"].is_object()) {
        return false;
    }

    nlohmann::json textDocument = params["textDocument"];
    if (textDocument["uri"].is_null()) {
        return false;
    }
    reply.textDocument.uri.file = textDocument.value("uri", "");

    nlohmann::json position = params["position"];
    if (!position.is_object() || position["line"].is_null() || position["character"].is_null()) {
        return false;
    }
    reply.position.line = position.value("line", -1);
    reply.position.column = position.value("character", -1);
    reply.isExtend = params.value("isExtend", false);
    return true;
}

bool FromJSON(const nlohmann::json &params, ExportsNameParams &reply)
{
    if (!params["textDocument"].is_object() || !params["position"].is_object()) {
        return false;
    }

    nlohmann::json textDocument = params["textDocument"];
    if (textDocument["uri"].is_null()) {
        return false;
    }
    reply.textDocument.uri.file = textDocument.value("uri", "");

    nlohmann::json position = params["position"];
    if (!position.is_object() || position["line"].is_null() || position["character"].is_null()) {
        return false;
    }
    reply.position.line = position.value("line", -1);
    reply.position.column = position.value("character", -1);
    reply.packageName = params["packageName"];
    return true;
}

bool FromJSON(const nlohmann::json &params, SignatureHelpContext &reply)
{
    if (!params.contains("triggerKind") || params["triggerKind"].is_null()) {
        return false;
    }
    int value = params.value("triggerKind", -1);
    if (value < 0 || value >= static_cast<int>(SignatureHelpTriggerKind::END)) {
        return false;
    }
    if (params.contains("triggerCharacter") && !params["triggerCharacter"].is_null()) {
        reply.triggerCharacter = params.value("triggerCharacter", "");
    }
    if (params.contains("isRetrigger") && !params["isRetrigger"].is_null()) {
        reply.isRetrigger = params.value("isRetrigger", false);
    }
    if (params.contains("activeSignatureHelp") && !params["activeSignatureHelp"].is_null()) {
        if (params["activeSignatureHelp"].contains("activeParameter") &&
            !params["activeSignatureHelp"]["activeParameter"].is_null()) {
            reply.activeSignatureHelp.activeParameter =
                params["activeSignatureHelp"].value("activeParameter", 0u);
        }
        if (params.contains("activeSignatureHelp")
            && params["activeSignatureHelp"].contains("activeSignature")
            && !params["activeSignatureHelp"]["activeSignature"].is_null()) {
            reply.activeSignatureHelp.activeSignature =
                params["activeSignatureHelp"].value("activeSignature", 0u);
        }
        for (size_t count = 0; count < params["activeSignatureHelp"]["signatures"].size(); count++) {
            Signatures signatures = {};
            signatures.label = params["activeSignatureHelp"]["signatures"][count].value("label", "");
            for (size_t j = 0;
                 j < params["activeSignatureHelp"]["signatures"][count]["parameters"].size(); j++) {
                    signatures.parameters.push_back(
                        params["activeSignatureHelp"]["signatures"][count]["parameters"][j].value("label", "")
                    );
            }
            reply.activeSignatureHelp.signatures.push_back(signatures);
        }
    }
    return true;
}

// need by signaturehelp
bool FromJSON(const nlohmann::json &params, SignatureHelpParams &reply)
{
    if (!FromJSON(params, static_cast<TextDocumentPositionParams &>(reply))) {
        return false;
    }
    if (params.contains("context") && !params["context"].is_null()) {
        return FromJSON(params["context"], reply.context);
    }
    return true;
}

bool FromJSON(const nlohmann::json &params, InitializeParams &reply)
{
    if (!params.contains("capabilities")) {
        return false;
    }
    if (params["capabilities"].is_null()) {
        return false;
    }
    // If rootUri is not null, get its value; otherwise keep as empty string
    if (params.contains("rootUri") && !params["rootUri"].is_null()) {
        reply.rootUri.file = params.value("rootUri", "");
    }

    nlohmann::json capabilities = params["capabilities"];
    if (!capabilities.is_object()) {
        return false;
    }
    nlohmann::json textDocument = capabilities["textDocument"];
    if (!textDocument.is_object()) {
        return true;
    }
    if (params.contains("initializationOptions") && !params["initializationOptions"].empty()) {
        reply.initializationOptions = params["initializationOptions"];
        // Adapting to the DevEco IDE
        if (reply.initializationOptions.contains("cangjieRootUri") &&
            !reply.initializationOptions["cangjieRootUri"].empty()) {
            reply.rootUri.file = reply.initializationOptions.value("cangjieRootUri", "");
            MessageHeaderEndOfLine::SetIsDeveco(true);
        }
        // Single file mode: if rootUri is empty, get workspace path from singleFilePath
        if (reply.rootUri.file.empty() && reply.initializationOptions.contains("singleFilePath")) {
            std::string singleFilePath = reply.initializationOptions.value("singleFilePath", "");
            if (!singleFilePath.empty()) {
                // Get parent directory of singleFilePath as rootUri
                size_t lastSlashPos = singleFilePath.find_last_of("/\\");
                if (lastSlashPos != std::string::npos) {
                    reply.rootUri.file = URI::URIFromAbsolutePath(singleFilePath.substr(0, lastSlashPos)).ToString();
                } else {
                    reply.rootUri.file = URI::URIFromAbsolutePath(singleFilePath).ToString();
                }
            }
        }
    } else {
        reply.initializationOptions = nullptr;
    }
    return FetchTextDocument(textDocument, reply);
}

bool FetchTextDocument(const nlohmann::json &textDocument, InitializeParams &reply)
{
    if (textDocument.contains("documentHighlight") && textDocument["documentHighlight"].is_object()) {
        reply.capabilities.textDocumentClientCapabilities.documentHighlightClientCapabilities = true;
    }
    if (textDocument.contains("typeHierarchy") && textDocument["typeHierarchy"].is_object()) {
        reply.capabilities.textDocumentClientCapabilities.typeHierarchyCapabilities = true;
    }
    if (textDocument.contains("publishDiagnostics") && textDocument["publishDiagnostics"].is_object()) {
        nlohmann::json publishDiagnostics = textDocument["publishDiagnostics"];
        if (!publishDiagnostics["versionSupport"].is_null()) {
            reply.capabilities.textDocumentClientCapabilities.diagnosticVersionSupport =
                publishDiagnostics.value("versionSupport", false);
        }
    }
    if (textDocument.contains("completion") && textDocument["completion"].is_object()) {
        if (textDocument["completion"]["completionItem"].is_null()) { return false; }
    }
    if (textDocument.contains("hover") && textDocument["hover"].is_object()) {
            // Hover feature is not tested. Therefore, set this parameter to false to disable it.
            reply.capabilities.textDocumentClientCapabilities.hoverClientCapabilities = true;
    }
    if (textDocument.contains("documentLink") && textDocument["documentLink"].is_object()) {
        reply.capabilities.textDocumentClientCapabilities.documentLinkClientCapabilities = true;
    }
    return true;
}

bool FromJSON(const nlohmann::json &params, DidCloseTextDocumentParams &reply)
{
    nlohmann::json textDocument = params["textDocument"];
    if (!textDocument.is_object() || textDocument["uri"].is_null()) {
        return false;
    }
    reply.textDocument.uri.file = textDocument.value("uri", "");
    return true;
}

bool FromJSON(const nlohmann::json &params, TrackCompletionParams &reply)
{
    if (!params.contains("label")) {
        return false;
    }
    reply.label = params.value("label", "");
    return true;
}

bool FromJSON(const nlohmann::json &params, CompletionContext &reply)
{
    if (!params.contains("triggerKind") || params["triggerKind"].is_null()) {
        return false;
    }
    reply.triggerKind = static_cast<CompletionTriggerKind>(params.value("triggerKind", -1));
    if (reply.triggerKind == CompletionTriggerKind::TRIGGER_CHAR && params.contains("triggerCharacter") &&
        !params["triggerCharacter"].is_null()) {
        reply.triggerCharacter = params.value("triggerCharacter", "");
    }
    return true;
}

bool FromJSON(const nlohmann::json &params, CompletionParams &reply)
{
    if (!FromJSON(params, static_cast<TextDocumentPositionParams &>(reply))) {
        return false;
    }
    if (params.contains("context") && !params["context"].is_null()) {
        return FromJSON(params["context"], reply.context);
    }
    return true;
}

// For SemanticTokens Message Extraction
bool FromJSON(const nlohmann::json &params, SemanticTokensParams &reply)
{
    nlohmann::json textDocument = params["textDocument"];
    if (!textDocument.is_object() || textDocument["uri"].is_null()) {
        return false;
    }
    reply.textDocument.uri.file = textDocument.value("uri", "");
    return true;
}

bool FromJSON(const nlohmann::json &params, DidChangeTextDocumentParams &reply)
{
    nlohmann::json textDocument = params["textDocument"];
    if (!params["textDocument"].is_object()) {
        return false;
    }
    if (textDocument["uri"].is_null() || textDocument["version"].is_null()) {
        return false;
    }
    reply.textDocument.uri.file = textDocument.value("uri", "");
    reply.textDocument.version = textDocument.value("version", -1);

    nlohmann::json contentChanges = params["contentChanges"];
    if (contentChanges.empty()) {
        return false;
    }
    for (nlohmann::json change : contentChanges) {
        if (!change.is_object() || change["text"].is_null()) {
            continue;
        }
        TextDocumentContentChangeEvent changeEvent;
        changeEvent.text = change.value("text", "");
        if (change["range"].is_object()) {
            if (change["range"]["start"].is_null() || change["range"]["end"].is_null()) {
                continue;
            }
            if (!change["range"]["start"].is_object() || !change["range"]["end"].is_object()) {
                continue;
            }
            if (change["range"]["start"]["line"].is_null() || change["range"]["start"]["character"].is_null()
                || change["range"]["end"]["line"].is_null() || change["range"]["end"]["character"].is_null()) {
                continue;
            }
            Range range{};
            Position start;
            start.line = change["range"]["start"].value("line", -1);
            start.column = change["range"]["start"].value("character", -1);
            range.start = start;
            Position end;
            end.line = change["range"]["end"].value("line", -1);
            end.column = change["range"]["end"].value("character", -1);
            range.end = end;
            changeEvent.range = std::move(range);
            if (!change["rangeLength"].is_null()) {
                changeEvent.rangeLength = change.value("rangeLength", -1);
            }
        }

        reply.contentChanges.push_back(std::move(changeEvent));
    }

    return !reply.contentChanges.empty();
}

bool FromJSON(const nlohmann::json &params, RenameParams &reply)
{
    if (params["textDocument"].is_null()) {
        return false;
    }
    nlohmann::json textDocument = params["textDocument"];
    if (textDocument["uri"].is_null() || params["newName"].is_null()) {
        return false;
    }
    reply.textDocument.uri.file = textDocument.value("uri", "");
    nlohmann::json position = params["position"];
    if (!position.is_object() || position["line"].is_null() || position["character"].is_null()) {
        return false;
    }
    reply.newName = params.value("newName", "");
    reply.position.line = position.value("line", -1);
    reply.position.column = position.value("character", -1);
    return true;
}

bool FromJSON(const nlohmann::json &params, TextDocumentIdentifier &reply)
{
    if (params["uri"].is_null()) {
        return false;
    }
    reply.uri.file = params.value("uri", "");
    return true;
}

bool FromJSON(const nlohmann::json &params, TextDocumentParams &tdReply)
{
    if (params["textDocument"].is_null()) {
        return false;
    }
    nlohmann::json textDocument = params["textDocument"];
    if (textDocument["uri"].is_null()) {
        return false;
    }
    tdReply.textDocument.uri.file = textDocument.value("uri", "");
    return true;
}

bool ToJSON(const BreakpointLocation &params, nlohmann::json &reply)
{
    reply["uri"] = params.uri;
    reply["range"]["start"]["line"] = params.range.start.line;
    reply["range"]["start"]["character"] = params.range.start.column;
    reply["range"]["end"]["line"] = params.range.end.line;
    reply["range"]["end"]["character"] = params.range.end.column;
    return true;
}

bool ToJSON(const ExecutableRange &params, nlohmann::json &reply)
{
    reply["uri"] = params.uri;
    reply["projectName"] = params.projectName;
    reply["packageName"] = params.packageName;
    reply["className"] = params.className;
    reply["functionName"] = params.functionName;
    reply["range"]["start"]["line"] = params.range.start.line;
    reply["range"]["start"]["character"] = params.range.start.column;
    reply["range"]["end"]["line"] = params.range.end.line;
    reply["range"]["end"]["character"] = params.range.end.column;
    return true;
}

bool ToJSON(const CodeLens &params, nlohmann::json &reply)
{
    reply["range"]["start"]["line"] = params.range.start.line;
    reply["range"]["start"]["character"] = params.range.start.column;
    reply["range"]["end"]["line"] = params.range.end.line;
    reply["range"]["end"]["character"] = params.range.end.column;

    reply["command"]["title"] = params.command.title;
    reply["command"]["command"] = params.command.command;

    nlohmann::json jsonValue;
    for (auto &iter : params.command.arguments) {
        nlohmann::json temp;
        (void) ToJSON(iter, temp);
        jsonValue.push_back(temp);
    }
    reply["command"]["arguments"] = jsonValue;
    return true;
}

bool ToJSON(const Command &params, nlohmann::json &reply)
{
    reply["title"] = params.title;
    reply["command"] = params.command;
    nlohmann::json jsonValue;
    for (auto &iter : params.arguments) {
        nlohmann::json temp;
        temp["tweakID"] = iter.tweakId;
        temp["file"] = iter.uri;
        temp["selection"]["start"]["line"] = iter.range.start.line;
        temp["selection"]["start"]["character"] = iter.range.start.column;
        temp["selection"]["end"]["line"] = iter.range.end.line;
        temp["selection"]["end"]["character"] = iter.range.end.column;
        if (!iter.extraOptions.empty()) {
            AddCommandExtraOptions(temp, iter.extraOptions);
        }
        jsonValue.push_back(temp);
    }
    reply["arguments"] = jsonValue;
    return true;
}

bool FromJSON(const nlohmann::json &params, TypeHierarchyItem &replyTH)
{
    if (!params["item"].is_object()) {
        return false;
    }
    replyTH.name = params["item"].value("name", "");
    replyTH.kind = static_cast<SymbolKind>(params["item"].value("kind", -1));
    replyTH.uri.file = params["item"].value("uri", "");
    replyTH.range.start.line = params["item"]["range"]["start"].value("line", -1);
    replyTH.range.start.column = params["item"]["range"]["start"].value("character", -1);
    replyTH.range.end.line = params["item"]["range"]["end"].value("line", -1);
    replyTH.range.end.column = params["item"]["range"]["end"].value("character", -1);
    replyTH.selectionRange.start.line = params["item"]["selectionRange"]["start"].value("line", -1);
    replyTH.selectionRange.start.column = params["item"]["selectionRange"]["start"].value("character", -1);
    replyTH.selectionRange.end.line = params["item"]["selectionRange"]["end"].value("line", -1);
    replyTH.selectionRange.end.column = params["item"]["selectionRange"]["end"].value("character", -1);
    replyTH.isKernel = params["item"]["data"].value("isKernel", false);
    replyTH.isChildOrSuper = params["item"]["data"].value("isChildOrSuper", false);
    auto symbolId = params["item"]["data"].value("symbolId", "");
    if (!symbolId.empty()) {
        replyTH.symbolId = ParseSymbolID(symbolId);
    }
    return true;
}

bool ToJSON(const TypeHierarchyItem &iter, nlohmann::json &replyTH)
{
    replyTH["name"] = iter.name;
    replyTH["kind"] = static_cast<int>(iter.kind);
    replyTH["uri"] = iter.uri.file;
    replyTH["range"]["start"]["line"] = iter.range.start.line;
    replyTH["range"]["start"]["character"] = iter.range.start.column;
    replyTH["range"]["end"]["line"] = iter.range.end.line;
    replyTH["range"]["end"]["character"] = iter.range.end.column;
    replyTH["selectionRange"]["start"]["line"] = iter.selectionRange.start.line;
    replyTH["selectionRange"]["start"]["character"] = iter.selectionRange.start.column;
    replyTH["selectionRange"]["end"]["line"] = iter.selectionRange.end.line;
    replyTH["selectionRange"]["end"]["character"] = iter.selectionRange.end.column;
    replyTH["data"]["isKernel"] = iter.isKernel;
    replyTH["data"]["isChildOrSuper"] = iter.isChildOrSuper;
    replyTH["data"]["symbolId"] = std::to_string(iter.symbolId);
    return true;
}

bool FromJSON(const nlohmann::json &params, CallHierarchyItem &replyCH)
{
    if (!params["item"].is_object()) {
        return false;
    }
    replyCH.name = params["item"].value("name", "");
    replyCH.kind = static_cast<SymbolKind>(params["item"].value("kind", -1));
    replyCH.uri.file = params["item"].value("uri", "");
    replyCH.range.start.line = params["item"]["range"]["start"].value("line", -1);
    replyCH.range.start.column = params["item"]["range"]["start"].value("character", -1);
    replyCH.range.end.line = params["item"]["range"]["end"].value("line", -1);
    replyCH.range.end.column = params["item"]["range"]["end"].value("character", -1);
    replyCH.selectionRange.start.line = params["item"]["selectionRange"]["start"].value("line", -1);
    replyCH.selectionRange.start.column = params["item"]["selectionRange"]["start"].value("character", -1);
    replyCH.selectionRange.end.line = params["item"]["selectionRange"]["end"].value("line", -1);
    replyCH.selectionRange.end.column = params["item"]["selectionRange"]["end"].value("character", -1);
    replyCH.detail = params["item"].value("detail", "");
    replyCH.selectionRange.start.fileID = 1;
    replyCH.isKernel = params["item"]["data"].value("isKernel", false);
    auto symbolId = params["item"]["data"].value("symbolId", "");
    if (!symbolId.empty()) {
        replyCH.symbolId = ParseSymbolID(symbolId);
    }
    return true;
}

bool ToJSON(const CallHierarchyItem &iter, nlohmann::json &replyCH)
{
    replyCH["name"] = iter.name;
    replyCH["kind"] = static_cast<int>(iter.kind);
    replyCH["uri"] = iter.uri.file;
    replyCH["range"]["start"]["line"] = iter.range.start.line;
    replyCH["range"]["start"]["character"] = iter.range.start.column;
    replyCH["range"]["end"]["line"] = iter.range.end.line;
    replyCH["range"]["end"]["character"] = iter.range.end.column;
    replyCH["selectionRange"]["start"]["line"] = iter.selectionRange.start.line;
    replyCH["selectionRange"]["start"]["character"] = iter.selectionRange.start.column;
    replyCH["selectionRange"]["end"]["line"] = iter.selectionRange.end.line;
    replyCH["selectionRange"]["end"]["character"] = iter.selectionRange.end.column;
    replyCH["detail"] = iter.detail;
    replyCH["data"]["isKernel"] = iter.isKernel;
    replyCH["data"]["symbolId"] = std::to_string(iter.symbolId);
    return true;
}

bool FromJSON(const nlohmann::json &params, DocumentLinkParams &reply)
{
    if (!FromJSON(params["textDocument"], reply.textDocument)) {
        return false;
    }
    return true;
}

bool FromJSON(const nlohmann::json &params, DidChangeWatchedFilesParam &reply)
{
    for (int i = 0; i < static_cast<int>(params["changes"].size()); i++) {
        FileWatchedEvent event;
        event.textDocument.uri.file = params["changes"][i].value("uri", "");
        event.type = static_cast<FileChangeType>(params["changes"][i].value("type", -1));
        reply.changes.push_back(event);
    }
    return true;
}

bool ToJSON(const CompletionItem &iter, nlohmann::json &reply)
{
    reply["label"] = iter.label;
    reply["kind"] = static_cast<int>(iter.kind);
    reply["detail"] = iter.detail;
    reply["documentation"] = iter.documentation;
    reply["sortText"] = iter.sortText;
    reply["filterText"] = iter.filterText;
    reply["insertText"] = iter.insertText;
    reply["insertTextFormat"] = static_cast<int>(iter.insertTextFormat);
    reply["deprecated"] = iter.deprecated;
    if (iter.additionalTextEdits.has_value()) {
        nlohmann::json editItems;
        for (auto &textEdit : iter.additionalTextEdits.value()) {
            nlohmann::json temp;
            temp["range"]["start"]["line"] = textEdit.range.start.line;
            temp["range"]["start"]["character"] = textEdit.range.start.column;
            temp["range"]["end"]["line"] = textEdit.range.end.line;
            temp["range"]["end"]["character"] = textEdit.range.end.column;
            temp["newText"] = textEdit.newText;
            editItems.push_back(temp);
        }
        reply["additionalTextEdits"] = editItems;
    }
    return true;
}

static nlohmann::json BuildSingleCodeActionJson(const CodeAction &action)
{
    nlohmann::json temp;
    temp["title"] = action.title;
    temp["kind"] = action.kind;
    if (action.diagnostics.has_value()) {
        nlohmann::json diagVec;
        for (const auto &diag : action.diagnostics.value()) {
            nlohmann::json diagJson;
            if (ToJSON(diag, diagJson)) {
                diagVec.push_back(diagJson);
            }
        }
        temp["diagnostics"] = diagVec;
    }
    if (action.edit.has_value()) {
        nlohmann::json editJson;
        if (ToJSON(action.edit.value(), editJson)) {
            temp["edit"] = editJson;
        }
    }
    return temp;
}

static nlohmann::json BuildCodeActionsJson(const std::vector<CodeAction> &actions)
{
    nlohmann::json actionsJson;
    for (const auto &action : actions) {
        actionsJson.push_back(BuildSingleCodeActionJson(action));
    }
    return actionsJson;
}

bool ToJSON(const DiagnosticToken &iter, nlohmann::json &reply)
{
    reply["range"]["start"]["line"] = iter.range.start.line;
    reply["range"]["start"]["character"] = iter.range.start.column;
    reply["range"]["end"]["line"] = iter.range.end.line;
    reply["range"]["end"]["character"] = iter.range.end.column;
    reply["severity"] = iter.severity;
    reply["code"] = iter.code;
    reply["source"] = iter.source;
    reply["message"] = iter.message;
    if (iter.category.has_value()) {
        reply["category"] = iter.category.value();
    }
    if (!iter.tags.empty()) {
        nlohmann::json tags;
        for (auto &tag : iter.tags) {
            tags.push_back(tag);
        }
        reply["tags"] = tags;
    }
    if (iter.relatedInformation.has_value()) {
        for (auto &info : iter.relatedInformation.value()) {
            nlohmann::json jsonInfo;
            if (!ToJSON(info, jsonInfo)) {
                continue;
            }
            reply["relatedInformation"].push_back(jsonInfo);
        }
    }
    if (iter.codeActions.has_value()) {
        nlohmann::json actions = BuildCodeActionsJson(iter.codeActions.value());
        reply["codeActions"] = actions;
        reply["data"]["codeActions"] = actions;
    }
    return true;
}
// LCOV_EXCL_START
bool FromJSON(const nlohmann::json &params, DiagnosticToken &result)
{
    result.range.start.line = params["range"]["start"].value("line", -1);
    result.range.start.column = params["range"]["start"].value("character", -1);
    result.range.end.line = params["range"]["end"].value("line", -1);
    result.range.end.column = params["range"]["end"].value("character", -1);
    result.severity = params.value("severity", -1);
    result.source = params.value("source", "");
    result.message = params.value("message", "");
    if (params.contains("relatedInformation") && !params["relatedInformation"].is_null()
        && params["relatedInformation"].is_array()) {
        std::vector<DiagnosticRelatedInformation> temp;
        const auto& relatedInfos = params["relatedInformation"];
        for (const auto &item : relatedInfos) {
            DiagnosticRelatedInformation info;
            FromJSON(item, info);
            temp.push_back(std::move(info));
        }
        result.relatedInformation = std::optional<std::vector<DiagnosticRelatedInformation>>(std::move(relatedInfos));
    }
    return true;
}
// LCOV_EXCL_STOP
bool ToJSON(const DiagnosticRelatedInformation &info, nlohmann::json &reply)
{
    reply["message"] = info.message;
    reply["location"]["uri"] = info.location.uri.file;
    reply["location"]["range"]["start"]["line"] = info.location.range.start.line;
    reply["location"]["range"]["start"]["character"] = info.location.range.start.column;
    reply["location"]["range"]["end"]["line"] = info.location.range.end.line;
    reply["location"]["range"]["end"]["character"] = info.location.range.end.column;
    return true;
}

bool FromJSON(const nlohmann::json &param, DiagnosticRelatedInformation &info)
{
    info.message = param.value("message", "");
    info.location.range.start.line = param["location"]["range"]["start"].value("line", -1);
    info.location.range.start.column = param["location"]["range"]["start"].value("character", -1);
    info.location.range.end.line = param["location"]["range"]["end"].value("line", -1);
    info.location.range.end.column = param["location"]["range"]["end"].value("character", -1);
    info.location.uri.file = param["location"].value("uri", "");
    return true;
}

bool ToJSON(const PublishDiagnosticsParams &params, nlohmann::json &reply)
{
    nlohmann::json jsonDiagnostics;
    for (auto &iter : params.diagnostics) {
        nlohmann::json value;
        if (!ToJSON(iter, value)) {
            continue;
        }
        (void)jsonDiagnostics.push_back(value);
    }
    reply["uri"] = params.uri.file;
    if (params.diagnostics.empty()) {
        reply["diagnostics"] = nlohmann::json::array(); // to make "diagnostics":[] instead of null
    } else {
        reply["diagnostics"] = jsonDiagnostics;
    }
    if (params.version.has_value()) {
        reply["version"] = params.version.value();
    }
    return true;
}

bool ToJSON(const WorkspaceEdit &params, nlohmann::json &reply)
{
    if (!params.changes.empty()) {
        nlohmann::json changesJson;
        for (const auto &change : params.changes) {
            const std::string &uri = change.first;
            const std::vector<TextEdit> &edits = change.second;
            nlohmann::json editItems;
            for (const auto &edit : edits) {
                nlohmann::json editJson;
                editJson["range"]["start"]["line"] = edit.range.start.line;
                editJson["range"]["start"]["character"] = edit.range.start.column;
                editJson["range"]["end"]["line"] = edit.range.end.line;
                editJson["range"]["end"]["character"] = edit.range.end.column;
                editJson["newText"] = edit.newText;
                editItems.push_back(editJson);
            }
            changesJson[uri] = editItems;
        }
        reply["changes"] = changesJson;
    }
    if (!params.documentChanges.empty()) {
        reply["documentChanges"] = params.documentChanges;
    }
    return true;
}

bool ToJSON(const TextDocumentEdit &params, nlohmann::json &reply)
{
    reply["textDocument"]["uri"] = params.textDocument.uri.file;
    reply["textDocument"]["version"] = params.textDocument.version;
    nlohmann::json editItems;
    for (auto &iter : params.textEdits) {
        nlohmann::json temp;
        temp["range"]["start"]["line"] = iter.range.start.line;
        temp["range"]["start"]["character"] = iter.range.start.column;
        temp["range"]["end"]["line"] = iter.range.end.line;
        temp["range"]["end"]["character"] = iter.range.end.column;
        temp["newText"] = iter.newText;
        (void) editItems.push_back(temp);
    }
    reply["edits"] = editItems;
    return true;
}

bool ToJSON(const CreateFile &params, nlohmann::json &reply)
{
    reply["kind"] = params.kind;
    reply["uri"] = params.uri;
    return true;
}

bool FromJSON(const nlohmann::json &params, DocumentSymbolParams &dsReply)
{
    if (params["textDocument"].is_null()) {
        return false;
    }
    nlohmann::json textDocument = params["textDocument"];
    if (textDocument["uri"].is_null()) {
        return false;
    }
    dsReply.textDocument.uri.file = textDocument.value("uri", "");
    dsReply.isolateSymbolChildren = params.contains("isolateSymbolChildren") &&
        params["isolateSymbolChildren"] == true;
    return true;
}

bool ToJSON(const DocumentSymbol &item, nlohmann::json &result)
{
    return ToJSON(item, result, false);
}

bool ToJSON(const DocumentSymbol &item, nlohmann::json &result, bool isolateSymbolChildren)
{
    result["name"] = item.name;
    result["kind"] = static_cast<int>(item.kind);
    result["detail"] = item.detail;
    result["range"]["start"]["line"] = item.range.start.line;
    result["range"]["start"]["character"] = item.range.start.column;
    result["range"]["end"]["line"] = item.range.end.line;
    result["range"]["end"]["character"] = item.range.end.column;
    result["selectionRange"]["start"]["line"] = item.selectionRange.start.line;
    result["selectionRange"]["start"]["character"] = item.selectionRange.start.column;
    result["selectionRange"]["end"]["line"] = item.selectionRange.end.line;
    result["selectionRange"]["end"]["character"] = item.selectionRange.end.column;
    // Older clients snapshot the accumulated child lists. Allow callers to
    // request independent sibling trees without changing legacy responses.
    nlohmann::json childJson;
    for (const auto &child: item.children) {
        if (isolateSymbolChildren) {
            childJson = nullptr;
        }
        if (!ToJSON(child, childJson, isolateSymbolChildren)) {
            continue;
        }
        result["children"].push_back(childJson);
    }
    return true;
}

bool ToJSON(const CallHierarchyOutgoingCall &iter, nlohmann::json &reply)
{
    (void) ToJSON(iter.to, reply["to"]);
    for (const auto &item: iter.fromRanges) {
        nlohmann::json range;
        range["start"]["line"] = item.start.line;
        range["start"]["character"] = item.start.column;
        range["end"]["line"] = item.end.line;
        range["end"]["character"] = item.end.column;
        reply["fromRanges"].push_back(range);
    }
    return true;
}

bool ToJSON(const CallHierarchyIncomingCall &iter, nlohmann::json &reply)
{
    (void) ToJSON(iter.from, reply["from"]);
    for (const auto &item: iter.fromRanges) {
        nlohmann::json range;
        range["start"]["fileID"] = item.start.fileID;
        range["start"]["line"] = item.start.line;
        range["start"]["character"] = item.start.column;
        range["end"]["fileID"] = item.end.fileID;
        range["end"]["line"] = item.end.line;
        range["end"]["character"] = item.end.column;
        reply["fromRanges"].push_back(range);
    }
    return true;
}

bool ToJSON(const CodeAction &params, nlohmann::json &reply)
{
    reply["title"] = params.title;
    reply["kind"] = params.kind;
    if (params.diagnostics.has_value()) {
        nlohmann::json diagVec;
        for (const auto &diag : params.diagnostics.value()) {
            nlohmann::json diagJson;
            if (ToJSON(diag, diagJson)) {
                diagVec.push_back(diagJson);
            }
        }
        reply["diagnostics"] = diagVec;
    }
    if (params.edit.has_value()) {
        nlohmann::json editJson;
        if (ToJSON(params.edit.value(), editJson)) {
            reply["edit"] = editJson;
        }
    }
    if (params.command.has_value()) {
        nlohmann::json commandJson;
        if (ToJSON(params.command.value(), commandJson)) {
            reply["command"] = commandJson;
        }
    }
    return true;
}

const std::string CodeAction::QUICKFIX_ADD_IMPORT = "quickfix.addImport";
const std::string CodeAction::QUICKFIX_REMOVE_IMPORT = "quickfix.removeImport";
const std::string CodeAction::QUICKFIX_REMOVE_UNUSED_SYMBOL = "quickfix.removeUnusedSymbol";
const std::string CodeAction::QUICKFIX_IMPLEMENT_MEMBERS = "quickfix.implementMembers";
const std::string CodeAction::REFACTOR_KIND = "refactor";
const std::string CodeAction::INFO_KIND = "info";
const std::string Command::APPLY_EDIT_COMMAND = "cjLsp.applyTweak";

bool FromJSON(const nlohmann::json &params, CodeActionContext &reply)
{
    nlohmann::json diagnostics = params["diagnostics"];
    if (diagnostics.is_null() || !diagnostics.is_array()) {
        return false;
    }
    for (nlohmann::json item : diagnostics) {
        DiagnosticToken diag;
        FromJSON(item, diag);
        reply.diagnostics.push_back(std::move(diag));
    }
    if (params.contains("only")) {
        nlohmann::json only = params["only"];
        if (!only.is_null() && only.is_array()) {
            for (const auto &item : only) {
                reply.only->push_back(item);
            }
        }
    }
    return true;
}

bool FromJSON(const nlohmann::json &params, CodeActionParams &reply)
{
    if (params["textDocument"].is_null()) {
        return false;
    }
    reply.textDocument.uri.file = params["textDocument"].value("uri", "");
    reply.range.start.line = params["range"]["start"].value("line", -1);
    reply.range.start.column = params["range"]["start"].value("character", -1);
    reply.range.end.line = params["range"]["end"].value("line", -1);
    reply.range.end.column = params["range"]["end"].value("character", -1);
    if (!params["context"].is_null()) {
        FromJSON(params["context"], reply.context);
    }
    return true;
}

bool FromJSON(const nlohmann::json &params, TweakArgs &reply)
{
    reply.file.file = params.value("file", "");
    reply.selection.start.line = params["selection"]["start"].value("line", -1);
    reply.selection.start.column = params["selection"]["start"].value("character", -1);
    reply.selection.end.line = params["selection"]["end"].value("line", -1);
    reply.selection.end.column = params["selection"]["end"].value("character", -1);
    reply.tweakID = params.value("tweakID", "");
    if (params.contains("extraOptions") && params["extraOptions"].is_object()) {
        const auto &extraOptions = params["extraOptions"];
        for (auto it = extraOptions.begin(); it != extraOptions.end(); ++it) {
            const auto &v = it.value();
            if (v.is_string()) {
                reply.extraOptions[it.key()] = v.get<std::string>();
            } else if (v.is_array() || v.is_object() || v.is_boolean() || v.is_number()) {
                // Serialize non-string values so tweaks can parse them as needed.
                reply.extraOptions[it.key()] = v.dump();
            }
        }
    }
    return true;
}

bool FromJSON(const nlohmann::json &params, ExecuteCommandParams &reply)
{
    reply.command = params.value("command", "");
    reply.arguments = params["arguments"];
    return true;
}

bool ToJSON(const ApplyWorkspaceEditParams &params, nlohmann::json &reply)
{
    if (!params.edit.changes.empty() || !params.edit.documentChanges.empty()) {
        nlohmann::json edit;
        ToJSON(params.edit, edit);
        reply["edit"] = edit;
    }
    return true;
}

bool FromJSON(const nlohmann::json &params, FileRefactorReqParams &reply)
{
    if (!FromJSON(params["file"], reply.file)) {
        return false;
    }
    if (!FromJSON(params["targetPath"], reply.targetPath)) {
        return true;
    }
    if (!FromJSON(params["selectedElement"], reply.selectedElement)) {
        return false;
    }
    return true;
}

bool ToJSON(const FileRefactorRespParams &item, nlohmann::json &reply)
{
    for (const auto &change : item.changes) {
        const std::string &uri = change.first;
        const std::set<FileRefactorChange> &refactors = change.second;
        nlohmann::json items;
        for (const auto &refactor : refactors) {
            nlohmann::json temp;
            temp["type"] = static_cast<int>(refactor.type);
            temp["range"]["start"]["line"] = refactor.range.start.line;
            temp["range"]["start"]["character"] = refactor.range.start.column;
            temp["range"]["end"]["line"] = refactor.range.end.line;
            temp["range"]["end"]["character"] = refactor.range.end.column;
            temp["content"] = refactor.content;
            items.push_back(temp);
        }
        reply["changes"][uri] = items;
    }
    return true;
}

bool ToJSON(const WorkDoneProgressCreateParams &params, nlohmann::json &reply)
{
    reply["token"] = params.token;
    return true;
}

bool ToJSON(const WorkDoneProgressParams &params, nlohmann::json &reply)
{
    reply["token"] = params.token;

    if (params.workDoneProgressBegin.has_value()) {
        const auto &begin = params.workDoneProgressBegin.value();
        reply["value"]["kind"] = "begin";
        reply["value"]["title"] = begin.title;

        if (begin.message.has_value()) {
            reply["value"]["message"] = begin.message.value();
        }

        if (begin.percentage.has_value()) {
            reply["value"]["percentage"] = begin.percentage.value();
        }

        if (begin.cancellable.has_value()) {
            reply["value"]["cancellable"] = begin.cancellable.value();
        }
    } else if (params.workDoneProgressReport.has_value()) {
        const auto &report = params.workDoneProgressReport.value();
        reply["value"]["kind"] = "report";

        if (report.message.has_value()) {
            reply["value"]["message"] = report.message.value();
        }

        if (report.percentage.has_value()) {
            reply["value"]["percentage"] = report.percentage.value();
        }

        if (report.cancellable.has_value()) {
            reply["value"]["cancellable"] = report.cancellable.value();
        }
    } else if (params.workDoneProgressEnd.has_value()) {
        const auto &end = params.workDoneProgressEnd.value();
        reply["value"]["kind"] = "end";

        if (end.message.has_value()) {
            reply["value"]["message"] = end.message.value();
        }
    }

    return true;
}
} // namespace ark

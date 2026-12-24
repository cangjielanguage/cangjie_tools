// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>
#include "Protocol.h"

using json = nlohmann::json;
using namespace ark;

namespace {
// Line/column/index literals used by the scenarios below (named for G.CNS.02).
constexpr int CATEGORY_3 = 3;
constexpr int CODE_2 = 2;
constexpr int COL_2 = 2;
constexpr int COL_3 = 3;
constexpr int COL_4 = 4;
constexpr int INDEX_2 = 2;
constexpr int LENGTH_3 = 3;
constexpr int LENGTH_5 = 5;
constexpr int LINE_3 = 3;
constexpr int PERCENT_50 = 50;
constexpr std::int64_t VERSION_2 = 2;
constexpr std::int64_t VERSION_7 = 7;
} // namespace

class ProtocolCoverageTest : public ::testing::Test {
protected:
    void SetUp() override
    {
        // Reset global state before each test
        MessageHeaderEndOfLine::SetIsDeveco(false);
    }
};


// ---------------------------------------------------------------------------
// Optional / malformed field handling of the remaining protocol types
// ---------------------------------------------------------------------------

TEST_F(ProtocolCoverageTest, FromJsonSignatureHelpContext_OptionalFields)
{
    SignatureHelpContext ctx;
    // triggerKind is mandatory
    EXPECT_FALSE(FromJSON(json::parse(R"jn({})jn"), ctx));
    EXPECT_FALSE(FromJSON(json::parse(R"jn({"triggerKind": null})jn"), ctx));
    EXPECT_FALSE(FromJSON(json::parse(R"jn({"triggerKind": -1})jn"), ctx));
    EXPECT_FALSE(FromJSON(json::parse(R"jn({"triggerKind": 99})jn"), ctx));
    // trigger character and retrigger flag are optional (null counts as absent)
    EXPECT_TRUE(FromJSON(json::parse(R"jn({"triggerKind": 1})jn"), ctx));
    EXPECT_EQ(ctx.triggerCharacter, "");
    EXPECT_FALSE(ctx.isRetrigger);
    EXPECT_TRUE(FromJSON(json::parse(
        R"jn({"triggerKind": 2, "triggerCharacter": null, "isRetrigger": true})jn"), ctx));
    EXPECT_EQ(ctx.triggerCharacter, "");
    EXPECT_TRUE(ctx.isRetrigger);
    EXPECT_TRUE(FromJSON(json::parse(R"jn({"triggerKind": 2, "triggerCharacter": "("})jn"), ctx));
    EXPECT_EQ(ctx.triggerCharacter, "(");
    // active signature help with signatures and parameters
    EXPECT_TRUE(FromJSON(json::parse(R"jn({
        "triggerKind": 1,
        "activeSignatureHelp": {
            "activeSignature": 1, "activeParameter": 0,
            "signatures": [{"label": "f(a: Int64)", "parameters": [{"label": "a"}]},
                           {"label": "g()", "parameters": []}]
        }})jn"), ctx));
    EXPECT_EQ(ctx.activeSignatureHelp.activeSignature, 1u);
    EXPECT_EQ(ctx.activeSignatureHelp.activeParameter, 0u);
    ASSERT_EQ(ctx.activeSignatureHelp.signatures.size(), 2u);
    EXPECT_EQ(ctx.activeSignatureHelp.signatures[0].parameters, std::vector<std::string>({"a"}));
    EXPECT_EQ(ctx.activeSignatureHelp.signatures[1].label, "g()");
    // activeSignatureHelp present but both members null
    EXPECT_TRUE(FromJSON(json::parse(
        R"jn({"triggerKind": 1, "activeSignatureHelp": {"activeSignature": null, "activeParameter": null,
            "signatures": []}})jn"),
        ctx));
    SignatureHelpParams shp;
    EXPECT_FALSE(FromJSON(json::parse(R"jn({"context": {"triggerKind": 1}})jn"), shp));
    EXPECT_TRUE(FromJSON(json::parse(
        R"jn({"textDocument": {"uri": "file:///a.cj"}, "position": {"line": 1, "character": 2}})jn"), shp));
    EXPECT_TRUE(FromJSON(json::parse(
        R"jn({"textDocument": {"uri": "file:///a.cj"}, "position": {"line": 1, "character": 2},
        "context": {"triggerKind": 2, "triggerCharacter": "("}})jn"), shp));
    EXPECT_EQ(shp.context.triggerCharacter, "(");
}

TEST_F(ProtocolCoverageTest, FromJsonInitializeParams_WorkspaceAndCapabilities)
{
    InitializeParams reply;
    EXPECT_FALSE(FromJSON(json::parse(R"jn({})jn"), reply));
    EXPECT_FALSE(FromJSON(json::parse(R"jn({"capabilities": null})jn"), reply));
    EXPECT_FALSE(FromJSON(json::parse(R"jn({"capabilities": []})jn"), reply));
    // no textDocument capabilities at all
    EXPECT_TRUE(FromJSON(json::parse(R"jn({"rootUri": null, "capabilities": {}})jn"), reply));
    EXPECT_TRUE(reply.rootUri.file.empty());
    EXPECT_TRUE(reply.initializationOptions.is_null());
    // DevEco style root and single file mode without a directory part
    EXPECT_TRUE(FromJSON(json::parse(R"jn({
        "rootUri": "file:///ws",
        "initializationOptions": {"cangjieRootUri": "file:/deveco/ws"},
        "capabilities": {"textDocument": {}}})jn"), reply));
    EXPECT_EQ(reply.rootUri.file, "file:/deveco/ws");
    EXPECT_TRUE(MessageHeaderEndOfLine::GetIsDeveco());
    MessageHeaderEndOfLine::SetIsDeveco(false);
    EXPECT_TRUE(FromJSON(json::parse(R"jn({
        "initializationOptions": {"singleFilePath": "/tmp/a.cj"},
        "capabilities": {"textDocument": {}}})jn"), reply));
    EXPECT_FALSE(reply.rootUri.file.empty());
    InitializeParams single;
    EXPECT_TRUE(FromJSON(json::parse(R"jn({
        "initializationOptions": {"singleFilePath": "a.cj"},
        "capabilities": {"textDocument": {}}})jn"), single));
    EXPECT_FALSE(single.rootUri.file.empty());
    // textDocument capabilities
    // a completion capability without completionItem is rejected
    InitializeParams noItem;
    EXPECT_FALSE(FromJSON(json::parse(
        R"jn({"capabilities": {"textDocument": {"completion": {"completionItem": null}}}})jn"), noItem));
    EXPECT_TRUE(FromJSON(json::parse(R"jn({
        "capabilities": {"textDocument": {
        "documentHighlight": {}, "typeHierarchy": {}, "publishDiagnostics": {"versionSupport": true},
        "completion": {"completionItem": {}}, "hover": {}, "documentLink": {}}}})jn"), reply));
    EXPECT_TRUE(reply.capabilities.textDocumentClientCapabilities.documentHighlightClientCapabilities);
    EXPECT_TRUE(reply.capabilities.textDocumentClientCapabilities.typeHierarchyCapabilities);
    EXPECT_TRUE(reply.capabilities.textDocumentClientCapabilities.diagnosticVersionSupport);
    EXPECT_TRUE(reply.capabilities.textDocumentClientCapabilities.hoverClientCapabilities);
    EXPECT_TRUE(reply.capabilities.textDocumentClientCapabilities.documentLinkClientCapabilities);
    InitializeParams bare;
    EXPECT_TRUE(FromJSON(json::parse(R"jn({"capabilities": {"textDocument": {"publishDiagnostics": {}}}})jn"), bare));
    EXPECT_FALSE(bare.capabilities.textDocumentClientCapabilities.diagnosticVersionSupport);
}

template <typename T1>
static void FromJsonTextDocumentAndCompletionParamsEdgeCasesPart1(T1 &rp)
{
    DidCloseTextDocumentParams close;
    EXPECT_FALSE(FromJSON(json::parse(R"jn({"textDocument": "x"})jn"), close));
    EXPECT_FALSE(FromJSON(json::parse(R"jn({"textDocument": {"uri": null}})jn"), close));
    EXPECT_TRUE(FromJSON(json::parse(R"jn({"textDocument": {"uri": "file:///a.cj"}})jn"), close));
    EXPECT_EQ(close.textDocument.uri.file, "file:///a.cj");
    TrackCompletionParams track;
    EXPECT_FALSE(FromJSON(json::parse(R"jn({})jn"), track));
    EXPECT_TRUE(FromJSON(json::parse(R"jn({"label": "foo"})jn"), track));
    EXPECT_EQ(track.label, "foo");
    CompletionContext ctx;
    EXPECT_FALSE(FromJSON(json::parse(R"jn({"triggerKind": null})jn"), ctx));
    EXPECT_TRUE(FromJSON(json::parse(R"jn({"triggerKind": 2, "triggerCharacter": "."})jn"), ctx));
    EXPECT_EQ(ctx.triggerKind, CompletionTriggerKind::TRIGGER_CHAR);
    EXPECT_EQ(ctx.triggerCharacter, ".");
    CompletionContext invoked;
    EXPECT_TRUE(FromJSON(json::parse(R"jn({"triggerKind": 1, "triggerCharacter": "."})jn"), invoked));
    EXPECT_TRUE(invoked.triggerCharacter.empty());
    EXPECT_EQ(invoked.triggerKind, CompletionTriggerKind::INVOKED);
    CompletionParams cp;
    EXPECT_FALSE(FromJSON(json::parse(
        R"jn({"textDocument": {"uri": "file:///a.cj"}, "position": null})jn"), cp));
    EXPECT_TRUE(FromJSON(json::parse(
        R"jn({"textDocument": {"uri": "file:///a.cj"}, "position": {"line": 0, "character": 0}})jn"), cp));
    EXPECT_TRUE(FromJSON(json::parse(
        R"jn({"textDocument": {"uri": "file:///a.cj"}, "position": {"line": 0, "character": 0},
        "context": {"triggerKind": 1}})jn"), cp));
    SemanticTokensParams st;
    EXPECT_FALSE(FromJSON(json::parse(R"jn({"textDocument": {"uri": null}})jn"), st));
    EXPECT_TRUE(FromJSON(json::parse(R"jn({"textDocument": {"uri": "file:///a.cj"}})jn"), st));
    EXPECT_EQ(st.textDocument.uri.file, "file:///a.cj");
    TextDocumentIdentifier id;
    EXPECT_FALSE(FromJSON(json::parse(R"jn({"uri": null})jn"), id));
    EXPECT_TRUE(FromJSON(json::parse(R"jn({"uri": "file:///b.cj"})jn"), id));
    TextDocumentParams tdp;
    EXPECT_FALSE(FromJSON(json::parse(R"jn({"textDocument": null})jn"), tdp));
    EXPECT_FALSE(FromJSON(json::parse(R"jn({"textDocument": {"uri": null}})jn"), tdp));
    EXPECT_TRUE(FromJSON(json::parse(R"jn({"textDocument": {"uri": "file:///b.cj"}})jn"), tdp));
    DocumentSymbolParams dsp;
    EXPECT_FALSE(FromJSON(json::parse(R"jn({"textDocument": null})jn"), dsp));
    EXPECT_TRUE(FromJSON(json::parse(R"jn({"textDocument": {"uri": "file:///b.cj"}})jn"), dsp));
    EXPECT_FALSE(FromJSON(json::parse(R"jn({"textDocument": null})jn"), rp));
}

template <typename T1>
static void FromJsonTextDocumentAndCompletionParamsEdgeCasesPart2(T1 &rp)
{
    EXPECT_FALSE(FromJSON(json::parse(
        R"jn({"textDocument": {"uri": "file:///b.cj"}, "newName": null})jn"), rp));
    EXPECT_FALSE(FromJSON(json::parse(
        R"jn({"textDocument": {"uri": "file:///b.cj"}, "newName": "x", "position": {"line": 1}})jn"), rp));
    EXPECT_FALSE(FromJSON(json::parse(
        R"jn({"textDocument": {"uri": "file:///b.cj"}, "newName": "x", "position": 1})jn"), rp));
    EXPECT_TRUE(FromJSON(json::parse(
        R"jn({"textDocument": {"uri": "file:///b.cj"}, "newName": "x",
        "position": {"line": 1, "character": 2}})jn"), rp));
    EXPECT_EQ(rp.newName, "x");
    EXPECT_EQ(rp.position.column, COL_2);
}

TEST_F(ProtocolCoverageTest, FromJsonTextDocumentAndCompletionParamsEdgeCases)
{
    RenameParams rp;
    FromJsonTextDocumentAndCompletionParamsEdgeCasesPart1(rp);
    FromJsonTextDocumentAndCompletionParamsEdgeCasesPart2(rp);
}

TEST_F(ProtocolCoverageTest, FromJsonDidChangeTextDocumentParams_ContentChanges)
{
    DidChangeTextDocumentParams reply;
    EXPECT_FALSE(FromJSON(json::parse(R"jn({"textDocument": "x"})jn"), reply));
    EXPECT_FALSE(FromJSON(json::parse(R"jn({"textDocument": {"uri": "file:///a.cj"}})jn"), reply));
    EXPECT_FALSE(FromJSON(json::parse(
        R"jn({"textDocument": {"uri": "file:///a.cj", "version": 1}, "contentChanges": []})jn"), reply));
    // entries without text, with a partial range or without a range are filtered
    EXPECT_TRUE(FromJSON(json::parse(R"jn({
        "textDocument": {"uri": "file:///a.cj", "version": 2},
        "contentChanges": [
            {"text": null},
            {"text": "a", "range": {"start": null, "end": {"line": 1, "character": 1}}},
            {"text": "a", "range": {"start": {"line": 1}, "end": {"line": 1, "character": 1}}},
            {"text": "a", "range": {"start": {"line": 1}, "end": {"line": 1, "character": 1}}},
            {"text": "a", "range": {"start": {"line": 1, "character": 0},
                                   "end": {"line": 1, "character": 1}}, "rangeLength": 3},
            {"text": "b", "range": {"start": {"line": 2, "character": 0},
                                   "end": {"line": 2, "character": 1}}, "rangeLength": null},
            "plain"
        ]})jn"), reply));
    ASSERT_EQ(reply.contentChanges.size(), 2u);
    EXPECT_EQ(reply.contentChanges[0].rangeLength, LENGTH_3);
    EXPECT_EQ(reply.contentChanges[0].range->start.line, 1);
    EXPECT_EQ(reply.contentChanges[1].range->end.column, 1);
    EXPECT_EQ(reply.textDocument.version, VERSION_2);
    // only invalid entries -> failure
    DidChangeTextDocumentParams invalid;
    EXPECT_FALSE(FromJSON(json::parse(R"jn({
        "textDocument": {"uri": "file:///a.cj", "version": 3}, "contentChanges": [{"text": null}]})jn"), invalid));
}

static void FromJsonHierarchyItemsAndWatchedFilesPart1()
{
    TypeHierarchyItem th;
    EXPECT_FALSE(FromJSON(json::parse(R"jn({"item": 1})jn"), th));
    EXPECT_TRUE(FromJSON(json::parse(R"jn({"item": {
        "name": "A", "kind": 5, "uri": "file:///a.cj",
        "range": {"start": {"line": 1, "character": 2}, "end": {"line": 3, "character": 4}},
        "selectionRange": {"start": {"line": 1, "character": 2}, "end": {"line": 1, "character": 3}},
        "data": {"isKernel": true, "isChildOrSuper": true, "symbolId": "77"}}})jn"), th));
    EXPECT_EQ(th.name, "A");
    EXPECT_EQ(th.range.end.line, LINE_3);
    EXPECT_EQ(th.selectionRange.end.column, COL_3);
    EXPECT_TRUE(th.isKernel);
    EXPECT_TRUE(th.isChildOrSuper);
    EXPECT_EQ(th.symbolId, 77u);
    nlohmann::json thJson;
    EXPECT_TRUE(ToJSON(th, thJson));
    EXPECT_EQ(thJson["data"]["symbolId"], "77");
    TypeHierarchyItem th2;
    EXPECT_TRUE(FromJSON(json::parse(R"jn({"item": {
        "range": {"start": {"line": 0, "character": 0}, "end": {"line": 0, "character": 0}},
        "selectionRange": {"start": {"line": 0, "character": 0}, "end": {"line": 0, "character": 0}},
        "data": {}}})jn"), th2));
    EXPECT_EQ(th2.symbolId, lsp::INVALID_SYMBOL_ID);
    EXPECT_EQ(th2.name, "");
    CallHierarchyItem ch;
    EXPECT_FALSE(FromJSON(json::parse(R"jn({"item": "x"})jn"), ch));
    EXPECT_TRUE(FromJSON(json::parse(R"jn({"item": {
        "name": "B", "kind": 12, "uri": "file:///b.cj", "detail": "d",
        "range": {"start": {"line": 0, "character": 0}, "end": {"line": 1, "character": 0}},
        "selectionRange": {"start": {"line": 0, "character": 0}, "end": {"line": 0, "character": 1}},
        "data": {"isKernel": false, "symbolId": "5"}}})jn"), ch));
    EXPECT_EQ(ch.detail, "d");
    EXPECT_EQ(ch.selectionRange.start.fileID, 1u);
    EXPECT_EQ(ch.symbolId, 5u);
    nlohmann::json chJson;
    EXPECT_TRUE(ToJSON(ch, chJson));
    EXPECT_EQ(chJson["detail"], "d");
    CallHierarchyItem ch2;
    EXPECT_TRUE(FromJSON(json::parse(R"jn({"item": {
        "range": {"start": {"line": 0, "character": 0}, "end": {"line": 0, "character": 0}},
        "selectionRange": {"start": {"line": 0, "character": 0}, "end": {"line": 0, "character": 0}},
        "data": {}}})jn"), ch2));
    EXPECT_EQ(ch2.symbolId, lsp::INVALID_SYMBOL_ID);
}

static void FromJsonHierarchyItemsAndWatchedFilesPart2()
{
    DocumentLinkParams dl;
    EXPECT_FALSE(FromJSON(json::parse(R"jn({"textDocument": {"uri": null}})jn"), dl));
    EXPECT_TRUE(FromJSON(json::parse(R"jn({"textDocument": {"uri": "file:///c.cj"}})jn"), dl));
    DidChangeWatchedFilesParam watched;
    EXPECT_TRUE(FromJSON(json::parse(R"jn({"changes": [{"uri": "file:///a.cj", "type": 1},
                                                     {"uri": "file:///b.cj", "type": 3}]})jn"), watched));
    ASSERT_EQ(watched.changes.size(), 2u);
    EXPECT_EQ(watched.changes[1].type, FileChangeType::DELETED);
    EXPECT_EQ(watched.changes[1].textDocument.uri.file, "file:///b.cj");
    DidChangeWatchedFilesParam none;
    EXPECT_TRUE(FromJSON(json::parse(R"jn({"changes": []})jn"), none));
    EXPECT_TRUE(none.changes.empty());
}

TEST_F(ProtocolCoverageTest, FromJsonHierarchyItemsAndWatchedFiles)
{
    FromJsonHierarchyItemsAndWatchedFilesPart1();
    FromJsonHierarchyItemsAndWatchedFilesPart2();
}

TEST_F(ProtocolCoverageTest, ToJsonCommand_CodeLens_CompletionItem)
{
    Command cmd;
    cmd.title = "t";
    cmd.command = Command::APPLY_EDIT_COMMAND;
    ExecutableRange arg;
    arg.uri = "file:///a.cj";
    arg.tweakId = "tw";
    arg.range = {{0, 1, 1}, {0, 1, 4}};
    arg.extraOptions = {{"plain", "v"}, {"obj", "{\"a\": 1}"}, {"bad", "{not json"}};
    cmd.arguments.insert(arg);
    nlohmann::json cmdJson;
    EXPECT_TRUE(ToJSON(cmd, cmdJson));
    ASSERT_EQ(cmdJson["arguments"].size(), 1u);
    EXPECT_EQ(cmdJson["arguments"][0]["tweakID"], "tw");
    // the extra options are flattened into the argument object
    EXPECT_EQ(cmdJson["arguments"][0]["selection"]["start"]["line"], 1);
    EXPECT_EQ(cmdJson["arguments"][0]["obj"], json::parse(R"jn({"a": 1})jn"));
    EXPECT_EQ(cmdJson["arguments"][0]["bad"], "{not json");
    EXPECT_EQ(cmdJson["arguments"][0]["plain"], "v");
    // a range starting with '[' that is not valid json
    arg.extraOptions = {{"arr", "[1,"}};
    cmd.arguments.clear();
    cmd.arguments.insert(arg);
    EXPECT_TRUE(ToJSON(cmd, cmdJson));
    EXPECT_EQ(cmdJson["arguments"][0]["arr"], "[1,");
    // an empty extra option value
    arg.extraOptions = {{"empty", ""}};
    cmd.arguments.clear();
    cmd.arguments.insert(arg);
    EXPECT_TRUE(ToJSON(cmd, cmdJson));
    EXPECT_EQ(cmdJson["arguments"][0]["empty"], "");

    CodeLens lens;
    lens.command.arguments = cmd.arguments;
    nlohmann::json lensJson;
    EXPECT_TRUE(ToJSON(lens, lensJson));
    // CodeLens serialises plain executable ranges (no extra options)
    EXPECT_EQ(lensJson["command"]["arguments"][0]["uri"], "file:///a.cj");
    EXPECT_EQ(lensJson["command"]["arguments"][0]["range"]["start"]["line"], 1);

    CompletionItem item;
    item.additionalTextEdits = std::vector<TextEdit>{};
    TextEdit edit;
    edit.newText = "n";
    edit.range = {{0, 2, 0}, {0, 2, 2}};
    item.additionalTextEdits->push_back(edit);
    nlohmann::json itemJson;
    EXPECT_TRUE(ToJSON(item, itemJson));
    ASSERT_EQ(itemJson["additionalTextEdits"].size(), 1u);
    EXPECT_EQ(itemJson["additionalTextEdits"][0]["newText"], "n");
}

template <typename T1, typename T2, typename T3>
static void ToJsonDiagnosticsCodeActionsWorkspaceEditPart1(T1 &edit, T2 &we, T3 &pub)
{
    DiagnosticRelatedInformation info;
    info.message = "see";
    info.location.uri.file = "file:///o.cj";
    info.location.range = {{0, 3, 0}, {0, 3, 2}};
    nlohmann::json infoJson;
    EXPECT_TRUE(ToJSON(info, infoJson));
    EXPECT_EQ(infoJson["location"]["uri"], "file:///o.cj");
    edit.newText = "n";
    edit.range = {{0, 2, 0}, {0, 2, 2}};
    DiagnosticToken diag;
    diag.range = {{0, 1, 0}, {0, 1, 2}};
    diag.tags = {1, 2};
    diag.category = CATEGORY_3;
    diag.relatedInformation = std::vector<DiagnosticRelatedInformation>{info};
    CodeAction action;
    action.title = "fix";
    action.kind = CodeAction::REFACTOR_KIND;
    action.diagnostics = std::vector<DiagnosticToken>{DiagnosticToken{}};
    we.changes["file:///o.cj"] = std::vector<TextEdit>{};
    we.documentChanges.push_back(json::parse(R"jn({"kind": "create", "uri": "file:///n.cj"})jn"));
    action.edit = we;
    action.command = Command{};
    diag.codeActions = std::vector<CodeAction>{action};
    nlohmann::json diagJson;
    EXPECT_TRUE(ToJSON(diag, diagJson));
    EXPECT_EQ(diagJson["tags"], (json{1, 2}));
    EXPECT_EQ(diagJson["category"], CATEGORY_3);
    ASSERT_EQ(diagJson["relatedInformation"].size(), 1u);
    ASSERT_EQ(diagJson["codeActions"].size(), 1u);
    EXPECT_EQ(diagJson["codeActions"][0]["edit"]["documentChanges"][0]["uri"], "file:///n.cj");
    EXPECT_EQ(diagJson["data"]["codeActions"][0]["title"], "fix");
    EXPECT_FALSE(diagJson["codeActions"][0].contains("command"));
    nlohmann::json actionJson;
    EXPECT_TRUE(ToJSON(action, actionJson));
    EXPECT_EQ(actionJson["diagnostics"][0]["severity"], 0);
    pub.uri.file = "file:///p.cj";
    pub.diagnostics = {diag};
    pub.version = VERSION_7;
}

template <typename T1, typename T2, typename T3, typename T4>
static void ToJsonDiagnosticsCodeActionsWorkspaceEditPart2(T1 &edit, T2 &we, T3 &pub, T4 &pubJson)
{
    EXPECT_TRUE(ToJSON(pub, pubJson));
    EXPECT_EQ(pubJson["version"], VERSION_7);
    pub.diagnostics.clear();
    pub.version = std::nullopt;
    pubJson = nlohmann::json{};
    EXPECT_TRUE(ToJSON(pub, pubJson));
    EXPECT_EQ(pubJson["diagnostics"], json::array());
    EXPECT_FALSE(pubJson.contains("version"));
    WorkspaceEdit emptyEdit;
    nlohmann::json weJson;
    EXPECT_TRUE(ToJSON(emptyEdit, weJson));
    EXPECT_TRUE(weJson.empty());
    TextDocumentEdit tde;
    tde.textDocument.uri.file = "file:///q.cj";
    tde.textDocument.version = VERSION_2;
    tde.textEdits = {edit};
    nlohmann::json tdeJson;
    EXPECT_TRUE(ToJSON(tde, tdeJson));
    EXPECT_EQ(tdeJson["edits"][0]["newText"], "n");
    CreateFile create;
    create.uri = "file:///n.cj";
    nlohmann::json createJson;
    EXPECT_TRUE(ToJSON(create, createJson));
    EXPECT_EQ(createJson["kind"], "create");
    ApplyWorkspaceEditParams apply;
    apply.edit = emptyEdit;
    nlohmann::json applyJson;
    EXPECT_TRUE(ToJSON(apply, applyJson));
    EXPECT_FALSE(applyJson.contains("edit"));
    apply.edit = we;
    EXPECT_TRUE(ToJSON(apply, applyJson));
    EXPECT_TRUE(applyJson.contains("edit"));
}

TEST_F(ProtocolCoverageTest, ToJsonDiagnosticsCodeActionsWorkspaceEdit)
{
    TextEdit edit;
    WorkspaceEdit we;
    PublishDiagnosticsParams pub;
    nlohmann::json pubJson;
    ToJsonDiagnosticsCodeActionsWorkspaceEditPart1(edit, we, pub);
    ToJsonDiagnosticsCodeActionsWorkspaceEditPart2(edit, we, pub, pubJson);
}

TEST_F(ProtocolCoverageTest, FromJsonCodeActionContext_AndParams)
{
    CodeActionContext ctx;
    EXPECT_FALSE(FromJSON(json::parse(R"jn({"diagnostics": {}})jn"), ctx));
    EXPECT_TRUE(FromJSON(json::parse(R"jn({"diagnostics": [], "only": null})jn"), ctx));
    EXPECT_TRUE(FromJSON(json::parse(R"jn({"diagnostics": [], "only": "x"})jn"), ctx));
    EXPECT_FALSE(ctx.only.has_value());
    // the production code dereferences the optional without engaging it
    ctx.only.emplace();
    EXPECT_TRUE(FromJSON(json::parse(R"jn({"diagnostics": [{"message": "m",
        "range": {"start": {"line": 1, "character": 0}, "end": {"line": 1, "character": 2}}}], "only": ["a", "b"]})jn"),
        ctx));
    ASSERT_EQ(ctx.diagnostics.size(), 1u);
    EXPECT_EQ(ctx.diagnostics[0].message, "m");
    ASSERT_TRUE(ctx.only.has_value());
    EXPECT_EQ((*ctx.only).size(), 2u);
    CodeActionParams params;
    EXPECT_FALSE(FromJSON(json::parse(R"jn({"textDocument": null})jn"), params));
    EXPECT_TRUE(FromJSON(json::parse(R"jn({"textDocument": {"uri": "file:///a.cj"},
        "range": {"start": {"line": 1, "character": 0}, "end": {"line": 1, "character": 1}},
        "context": null})jn"), params));
    // engage the optional first: the production code pushes into it without engaging it
    params.context.only.emplace();
    EXPECT_TRUE(FromJSON(json::parse(R"jn({"textDocument": {"uri": "file:///a.cj"},
        "range": {"start": {"line": 1, "character": 0}, "end": {"line": 1, "character": 1}},
        "context": {"diagnostics": [], "only": ["quickfix"]}})jn"), params));
    EXPECT_EQ(params.range.start.line, 1);
    ASSERT_TRUE(params.context.only.has_value());
}

template <typename T1, typename T2>
static void FromJsonTweakArgsExecuteCommandFileRefactorProgressPart1(T1 &progress, T2 &progressJson)
{
    TweakArgs args;
    EXPECT_TRUE(FromJSON(json::parse(R"jn({
        "file": "file:///a.cj", "tweakID": "tw",
        "selection": {"start": {"line": 1, "character": 2}, "end": {"line": 3, "character": 4}},
        "extraOptions": {"s": "v", "a": [1, 2], "o": {"k": 1}, "b": true, "n": 3}})jn"), args));
    EXPECT_EQ(args.file.file, "file:///a.cj");
    EXPECT_EQ(args.selection.end.column, COL_4);
    EXPECT_EQ(args.extraOptions["s"], "v");
    EXPECT_EQ(args.extraOptions["a"], "[1,2]");
    EXPECT_EQ(json::parse(args.extraOptions["o"]), json::parse(R"jn({"k": 1})jn"));
    EXPECT_EQ(args.extraOptions["b"], "true");
    EXPECT_EQ(args.extraOptions["n"], "3");
    TweakArgs noExtra;
    EXPECT_TRUE(FromJSON(json::parse(R"jn({"selection": {"start": {}, "end": {}}, "extraOptions": 1})jn"), noExtra));
    EXPECT_TRUE(noExtra.extraOptions.empty());
    ExecuteCommandParams exec;
    EXPECT_TRUE(FromJSON(json::parse(R"jn({"command": "c", "arguments": [1]})jn"), exec));
    EXPECT_EQ(exec.command, "c");
    EXPECT_EQ(exec.arguments, json::parse("[1]"));
    FileRefactorReqParams fr;
    EXPECT_FALSE(FromJSON(json::parse(R"jn({"file": {"uri": null}})jn"), fr));
    EXPECT_TRUE(FromJSON(json::parse(R"jn({"file": {"uri": "file:///a.cj"}, "targetPath": {"uri": null}})jn"), fr));
    EXPECT_TRUE(fr.targetPath.uri.file.empty());
    EXPECT_FALSE(FromJSON(json::parse(
        R"jn({"file": {"uri": "file:///a.cj"}, "targetPath": {"uri": "file:///b.cj"},
        "selectedElement": {"uri": null}})jn"), fr));
    EXPECT_EQ(fr.targetPath.uri.file, "file:///b.cj");
    FileRefactorRespParams resp;
    FileRefactorChange change;
    change.type = FileRefactorChangeType::ADD;
    change.content = "import std.math.*";
    resp.changes["file:///a.cj"].insert(change);
    nlohmann::json respJson;
    EXPECT_TRUE(ToJSON(resp, respJson));
    EXPECT_EQ(respJson["changes"]["file:///a.cj"][0]["type"], 1);
    EXPECT_EQ(respJson["changes"]["file:///a.cj"][0]["content"], "import std.math.*");
    progress.token = "tok";
    EXPECT_TRUE(ToJSON(progress, progressJson));
    EXPECT_EQ(progressJson["token"], "tok");
    EXPECT_FALSE(progressJson.contains("value"));
}

template <typename T1, typename T2>
static void FromJsonTweakArgsExecuteCommandFileRefactorProgressPart2(T1 &progress, T2 &progressJson)
{
    progress.workDoneProgressBegin = WorkDoneProgressBegin{"t", true, "m", 50};
    progressJson = nlohmann::json{};
    EXPECT_TRUE(ToJSON(progress, progressJson));
    EXPECT_EQ(progressJson["value"]["kind"], "begin");
    EXPECT_EQ(progressJson["value"]["percentage"], PERCENT_50);
    progress.workDoneProgressBegin = WorkDoneProgressBegin{"t", std::nullopt, std::nullopt, std::nullopt};
    progressJson = nlohmann::json{};
    EXPECT_TRUE(ToJSON(progress, progressJson));
    EXPECT_FALSE(progressJson["value"].contains("message"));
    WorkDoneProgressParams report;
    report.workDoneProgressReport = WorkDoneProgressReport{false, "r", 1};
    progressJson = nlohmann::json{};
    EXPECT_TRUE(ToJSON(report, progressJson));
    EXPECT_EQ(progressJson["value"]["kind"], "report");
    EXPECT_EQ(progressJson["value"]["cancellable"], false);
    WorkDoneProgressParams bareReport;
    bareReport.workDoneProgressReport = WorkDoneProgressReport{};
    progressJson = nlohmann::json{};
    EXPECT_TRUE(ToJSON(bareReport, progressJson));
    EXPECT_EQ(progressJson["value"].size(), 1u);
    WorkDoneProgressParams end;
    end.workDoneProgressEnd = WorkDoneProgressEnd{"bye"};
    progressJson = nlohmann::json{};
    EXPECT_TRUE(ToJSON(end, progressJson));
    EXPECT_EQ(progressJson["value"]["kind"], "end");
    WorkDoneProgressParams bareEnd;
    bareEnd.workDoneProgressEnd = WorkDoneProgressEnd{};
    progressJson = nlohmann::json{};
    EXPECT_TRUE(ToJSON(bareEnd, progressJson));
    EXPECT_FALSE(progressJson["value"].contains("message"));
    WorkDoneProgressCreateParams create;
    create.token = "c";
    nlohmann::json createJson;
    progressJson = nlohmann::json{};
    EXPECT_TRUE(ToJSON(create, createJson));
    EXPECT_EQ(createJson["token"], "c");
}

TEST_F(ProtocolCoverageTest, FromJsonTweakArgsExecuteCommandFileRefactorProgress)
{
    WorkDoneProgressParams progress;
    nlohmann::json progressJson = nlohmann::json{};
    FromJsonTweakArgsExecuteCommandFileRefactorProgressPart1(progress, progressJson);
    FromJsonTweakArgsExecuteCommandFileRefactorProgressPart2(progress, progressJson);
}

TEST_F(ProtocolCoverageTest, ToJsonDocumentSymbol_HierarchyCalls_Breakpoints)
{
    DocumentSymbol child;
    child.name = "child";
    DocumentSymbol parent;
    parent.name = "parent";
    parent.children = {child};
    nlohmann::json symbolJson;
    EXPECT_TRUE(ToJSON(parent, symbolJson));
    ASSERT_EQ(symbolJson["children"].size(), 1u);
    EXPECT_EQ(symbolJson["children"][0]["name"], "child");

    CallHierarchyOutgoingCall out;
    out.to.name = "f";
    out.fromRanges = {Range{{0, 1, 0}, {0, 1, 1}}};
    nlohmann::json outJson;
    EXPECT_TRUE(ToJSON(out, outJson));
    EXPECT_EQ(outJson["to"]["name"], "f");
    ASSERT_EQ(outJson["fromRanges"].size(), 1u);
    CallHierarchyIncomingCall in;
    in.from.name = "f";
    in.fromRanges = {Range{{0, 2, 0}, {0, 2, 2}}};
    nlohmann::json inJson;
    EXPECT_TRUE(ToJSON(in, inJson));
    EXPECT_EQ(inJson["fromRanges"][0]["start"]["fileID"], 0);

    BreakpointLocation bp;
    bp.uri = "file:///a.cj";
    bp.range = {{0, 1, 0}, {0, 1, 0}};
    nlohmann::json bpJson;
    EXPECT_TRUE(ToJSON(bp, bpJson));
    EXPECT_EQ(bpJson["range"]["start"]["line"], 1);
    ExecutableRange er;
    er.uri = "file:///a.cj";
    er.className = "C";
    nlohmann::json erJson;
    EXPECT_TRUE(ToJSON(er, erJson));
    EXPECT_EQ(erJson["className"], "C");
}


TEST_F(ProtocolCoverageTest, FromJsonPositionParamsValidationEdges)
{
    nlohmann::json docNull = R"({"textDocument":{"uri":null},"position":{"line":0,"character":0}})"_json;
    nlohmann::json lineNull = R"({"textDocument":{"uri":"a.cj"},"position":{"line":null,"character":0}})"_json;
    nlohmann::json charNull = R"({"textDocument":{"uri":"a.cj"},"position":{"line":0,"character":null}})"_json;
    nlohmann::json posNotObj = R"({"textDocument":{"uri":"a.cj"},"position":[]})"_json;
    nlohmann::json badTd = R"({"textDocument":null,"position":{"line":0,"character":0}})"_json;

    TextDocumentPositionParams tp;
    EXPECT_FALSE(FromJSON(docNull, tp));
    EXPECT_FALSE(FromJSON(posNotObj, tp));
    EXPECT_FALSE(FromJSON(lineNull, tp));
    EXPECT_FALSE(FromJSON(charNull, tp));

    OverrideMethodsParams om;
    EXPECT_FALSE(FromJSON(badTd, om));
    EXPECT_FALSE(FromJSON(docNull, om));
    EXPECT_FALSE(FromJSON(posNotObj, om));
    EXPECT_FALSE(FromJSON(lineNull, om));
    EXPECT_FALSE(FromJSON(charNull, om));
    nlohmann::json omOk = R"({"textDocument":{"uri":"a.cj"},"position":{"line":1,"character":2},"isExtend":true})"_json;
    EXPECT_TRUE(FromJSON(omOk, om));
    EXPECT_TRUE(om.isExtend);
    EXPECT_EQ(om.position.line, 1);
    EXPECT_EQ(om.position.column, COL_2);

    ExportsNameParams ep;
    EXPECT_FALSE(FromJSON(badTd, ep));
    EXPECT_FALSE(FromJSON(docNull, ep));
    EXPECT_FALSE(FromJSON(posNotObj, ep));
    EXPECT_FALSE(FromJSON(lineNull, ep));
    EXPECT_FALSE(FromJSON(charNull, ep));
    nlohmann::json epOk =
        R"({"textDocument":{"uri":"a.cj"},"position":{"line":3,"character":4},"packageName":"pkg"})"_json;
    EXPECT_TRUE(FromJSON(epOk, ep));
    EXPECT_EQ(ep.packageName, "pkg");
}

TEST_F(ProtocolCoverageTest, SignatureHelpContextOptionalEdges)
{
    SignatureHelpContext ctx;
    EXPECT_FALSE(FromJSON(R"({})"_json, ctx));
    EXPECT_FALSE(FromJSON(R"({"triggerKind":null})"_json, ctx));
    EXPECT_FALSE(FromJSON(R"({"triggerKind":-1})"_json, ctx));
    EXPECT_FALSE(FromJSON(R"({"triggerKind":4})"_json, ctx));

    SignatureHelpContext full;
    nlohmann::json fullJson =
        R"({"triggerKind":1,"triggerCharacter":".","isRetrigger":true,)"
        R"("activeSignatureHelp":{"activeParameter":2,"activeSignature":1,"signatures":[{"label":"f",)"
        R"("parameters":[{"label":"a"}]}]}})"_json;
    EXPECT_TRUE(FromJSON(fullJson, full));
    EXPECT_TRUE(full.isRetrigger);
    EXPECT_EQ(full.triggerCharacter, ".");
    EXPECT_EQ(full.activeSignatureHelp.activeParameter, 2u);
    EXPECT_EQ(full.activeSignatureHelp.activeSignature, 1u);
    ASSERT_EQ(full.activeSignatureHelp.signatures.size(), 1u);
    EXPECT_EQ(full.activeSignatureHelp.signatures[0].label, "f");
    ASSERT_EQ(full.activeSignatureHelp.signatures[0].parameters.size(), 1u);
    EXPECT_EQ(full.activeSignatureHelp.signatures[0].parameters[0], "a");

    SignatureHelpContext nulls;
    EXPECT_TRUE(FromJSON(R"({"triggerKind":1,"isRetrigger":null,"activeSignatureHelp":null})"_json, nulls));
    EXPECT_FALSE(nulls.isRetrigger);

    SignatureHelpContext partial;
    EXPECT_TRUE(FromJSON(
        R"({"triggerKind":1,"activeSignatureHelp":{"activeParameter":null,"activeSignature":null,)"
        R"("signatures":[]}})"_json, partial));
    EXPECT_TRUE(FromJSON(
        R"({"triggerKind":1,"activeSignatureHelp":{"activeSignature":0,"signatures":[]}})"_json, partial));
    EXPECT_EQ(partial.activeSignatureHelp.activeSignature, 0u);

    SignatureHelpParams sp;
    nlohmann::json pos = R"({"textDocument":{"uri":"a.cj"},"position":{"line":0,"character":1}})"_json;
    EXPECT_TRUE(FromJSON(pos, sp));
    nlohmann::json posNullCtx =
        R"({"textDocument":{"uri":"a.cj"},"position":{"line":0,"character":1},"context":null})"_json;
    EXPECT_TRUE(FromJSON(posNullCtx, sp));
    nlohmann::json posCtxOk =
        R"({"textDocument":{"uri":"a.cj"},"position":{"line":0,"character":1},"context":{"triggerKind":1}})"_json;
    EXPECT_TRUE(FromJSON(posCtxOk, sp));
    nlohmann::json posCtxBad =
        R"({"textDocument":{"uri":"a.cj"},"position":{"line":0,"character":1},"context":{"triggerKind":-1}})"_json;
    EXPECT_FALSE(FromJSON(posCtxBad, sp));
    EXPECT_FALSE(FromJSON(R"({"textDocument":{"uri":null},"position":{"line":0,"character":1}})"_json, sp));
}

static void InitializeParamsOptionsAndCapabilitiesPart1()
{
    InitializeParams p;
    EXPECT_FALSE(FromJSON(R"({})"_json, p));
    EXPECT_FALSE(FromJSON(R"({"capabilities":null})"_json, p));
    EXPECT_FALSE(FromJSON(R"({"capabilities":5})"_json, p));
    nlohmann::json rootOnly = R"({"capabilities":{},"rootUri":"file:///root"})"_json;
    EXPECT_TRUE(FromJSON(rootOnly, p));
    EXPECT_EQ(p.rootUri.file, "file:///root");
    EXPECT_TRUE(FromJSON(R"({"capabilities":{"textDocument":{}}})"_json, p));
    EXPECT_TRUE(FromJSON(R"({"capabilities":{"textDocument":{}},"initializationOptions":{}})"_json, p));
    bool oldDeveco = MessageHeaderEndOfLine::GetIsDeveco();
    MessageHeaderEndOfLine::SetIsDeveco(false);
    InitializeParams d;
    nlohmann::json emptyRoot =
        R"({"capabilities":{"textDocument":{}},"initializationOptions":{"cangjieRootUri":""}})"_json;
    EXPECT_TRUE(FromJSON(emptyRoot, d));
    EXPECT_TRUE(MessageHeaderEndOfLine::GetIsDeveco());
    MessageHeaderEndOfLine::SetIsDeveco(false);
    nlohmann::json devRoot =
        R"({"capabilities":{"textDocument":{}},"initializationOptions":{"cangjieRootUri":"file:/deveco/ws"}})"_json;
    EXPECT_TRUE(FromJSON(devRoot, d));
    EXPECT_EQ(d.rootUri.file, "file:/deveco/ws");
    EXPECT_TRUE(MessageHeaderEndOfLine::GetIsDeveco());
    MessageHeaderEndOfLine::SetIsDeveco(oldDeveco);
    InitializeParams s1;
    nlohmann::json singlePath =
        R"({"capabilities":{"textDocument":{}},"initializationOptions":{"singleFilePath":"/tmp/dir/a.cj"}})"_json;
    EXPECT_TRUE(FromJSON(singlePath, s1));
    EXPECT_FALSE(s1.rootUri.file.empty());
    InitializeParams s2;
    nlohmann::json singleName =
        R"({"capabilities":{"textDocument":{}},"initializationOptions":{"singleFilePath":"a.cj"}})"_json;
    EXPECT_TRUE(FromJSON(singleName, s2));
    EXPECT_FALSE(s2.rootUri.file.empty());
    InitializeParams s3;
    nlohmann::json singleEmpty =
        R"({"capabilities":{"textDocument":{}},"initializationOptions":{"singleFilePath":""}})"_json;
    EXPECT_TRUE(FromJSON(singleEmpty, s3));
}

template <typename T1, typename T2>
static void InitializeParamsOptionsAndCapabilitiesPart2(T1 &caps1, T2 &q)
{
    EXPECT_FALSE(FromJSON(caps1, q));
    nlohmann::json caps2 =
        R"({"capabilities":{"textDocument":{"documentHighlight":{},"typeHierarchy":{},)"
        R"("publishDiagnostics":{"versionSupport":true},"completion":{"completionItem":{}},"hover":{},)"
        R"("documentLink":{}}}})"_json;
    InitializeParams r;
    EXPECT_TRUE(FromJSON(caps2, r));
    nlohmann::json caps3 = R"({"capabilities":{"textDocument":{"completion":5}}})"_json;
    InitializeParams t;
    EXPECT_TRUE(FromJSON(caps3, t));
}

TEST_F(ProtocolCoverageTest, InitializeParamsOptionsAndCapabilities)
{
    nlohmann::json caps1 =
        R"({"capabilities":{"textDocument":{"documentHighlight":1,"typeHierarchy":{},)"
        R"("publishDiagnostics":{"versionSupport":null},"completion":{"completionItem":null},"hover":1,)"
        R"("documentLink":{}}}})"_json;
    InitializeParams q;
    InitializeParamsOptionsAndCapabilitiesPart1();
    InitializeParamsOptionsAndCapabilitiesPart2(caps1, q);
}

TEST_F(ProtocolCoverageTest, CompletionContextAndParamsEdges)
{
    CompletionContext c;
    EXPECT_FALSE(FromJSON(R"({})"_json, c));
    EXPECT_FALSE(FromJSON(R"({"triggerKind":null})"_json, c));
    EXPECT_TRUE(FromJSON(R"({"triggerKind":2,"triggerCharacter":"."})"_json, c));
    EXPECT_EQ(c.triggerCharacter, ".");
    CompletionContext c2;
    EXPECT_TRUE(FromJSON(R"({"triggerKind":2,"triggerCharacter":null})"_json, c2));
    EXPECT_EQ(c2.triggerCharacter, "");
    CompletionContext c3;
    EXPECT_TRUE(FromJSON(R"({"triggerKind":1,"triggerCharacter":"."})"_json, c3));
    EXPECT_EQ(c3.triggerCharacter, "");

    CompletionParams p;
    nlohmann::json pos = R"({"textDocument":{"uri":"a.cj"},"position":{"line":0,"character":1}})"_json;
    EXPECT_TRUE(FromJSON(pos, p));
    nlohmann::json posNullCtx =
        R"({"textDocument":{"uri":"a.cj"},"position":{"line":0,"character":1},"context":null})"_json;
    EXPECT_TRUE(FromJSON(posNullCtx, p));
    nlohmann::json posCtxOk =
        R"({"textDocument":{"uri":"a.cj"},"position":{"line":0,"character":1},"context":{"triggerKind":1}})"_json;
    EXPECT_TRUE(FromJSON(posCtxOk, p));
    nlohmann::json posCtxBad =
        R"({"textDocument":{"uri":"a.cj"},"position":{"line":0,"character":1},"context":{}})"_json;
    EXPECT_FALSE(FromJSON(posCtxBad, p));
}

TEST_F(ProtocolCoverageTest, DidChangeTextDocumentEdges)
{
    DidChangeTextDocumentParams p;
    EXPECT_FALSE(FromJSON(R"({"textDocument":null})"_json, p));
    EXPECT_FALSE(FromJSON(R"({"textDocument":{"uri":null,"version":1},"contentChanges":[]})"_json, p));
    EXPECT_FALSE(FromJSON(R"({"textDocument":{"uri":"a.cj"}})"_json, p));
    EXPECT_FALSE(FromJSON(R"({"textDocument":{"uri":"a.cj","version":1},"contentChanges":[]})"_json, p));

    nlohmann::json badChanges =
        R"({"textDocument":{"uri":"a.cj","version":1},"contentChanges":[{"text":null},{"range":{"start":null,)"
        R"("end":{}},"text":"x"},{"range":{"start":{},"end":null},"text":"x"},{"range":{"start":5,"end":{}},)"
        R"("text":"x"},{"range":{"start":{},"end":5},"text":"x"},{"range":{"start":{"line":null,"character":0},)"
        R"("end":{"line":0,"character":0}},"text":"x"},{"range":{"start":{"line":0,"character":null},)"
        R"("end":{"line":0,"character":0}},"text":"x"},{"range":{"start":{"line":0,"character":0},)"
        R"("end":{"line":null,"character":0}},"text":"x"},{"range":{"start":{"line":0,"character":0},)"
        R"("end":{"line":0,"character":null}},"text":"x"}]})"_json;
    EXPECT_FALSE(FromJSON(badChanges, p));

    DidChangeTextDocumentParams ok;
    nlohmann::json good =
        R"({"textDocument":{"uri":"a.cj","version":2},"contentChanges":[{"text":"plain"},)"
        R"({"range":{"start":{"line":1,"character":2},"end":{"line":3,"character":4}},"text":"edit"},)"
        R"({"range":{"start":{"line":1,"character":2},"end":{"line":3,"character":4}},"rangeLength":5,)"
        R"("text":"edit2"}]})"_json;
    EXPECT_TRUE(FromJSON(good, ok));
    ASSERT_EQ(ok.contentChanges.size(), 3u);
    EXPECT_EQ(ok.contentChanges[1].range->start.line, 1);
    EXPECT_EQ(ok.contentChanges[INDEX_2].rangeLength, LENGTH_5);
}

TEST_F(ProtocolCoverageTest, RenameDocumentSymbolAndCodeActionEdges)
{
    RenameParams r;
    EXPECT_FALSE(FromJSON(R"({"textDocument":null})"_json, r));
    EXPECT_FALSE(FromJSON(R"({"textDocument":{"uri":null},"newName":"n"})"_json, r));
    EXPECT_FALSE(FromJSON(R"({"textDocument":{"uri":"a.cj"},"newName":null})"_json, r));
    EXPECT_FALSE(FromJSON(
        R"({"textDocument":{"uri":"a.cj"},"newName":"n","position":{"line":null,"character":0}})"_json, r));
    EXPECT_TRUE(FromJSON(
        R"({"textDocument":{"uri":"a.cj"},"newName":"n","position":{"line":1,"character":2}})"_json, r));

    DocumentSymbolParams d;
    EXPECT_FALSE(FromJSON(R"({"textDocument":null})"_json, d));
    EXPECT_FALSE(FromJSON(R"({"textDocument":{"uri":null}})"_json, d));
    EXPECT_TRUE(FromJSON(R"({"textDocument":{"uri":"a.cj"}})"_json, d));

    TextDocumentIdentifier ti;
    EXPECT_FALSE(FromJSON(R"({"uri":null})"_json, ti));
    EXPECT_TRUE(FromJSON(R"({"uri":"a.cj"})"_json, ti));

    TextDocumentParams tdp;
    EXPECT_FALSE(FromJSON(R"({"textDocument":null})"_json, tdp));
    EXPECT_FALSE(FromJSON(R"({"textDocument":{"uri":null}})"_json, tdp));
    EXPECT_TRUE(FromJSON(R"({"textDocument":{"uri":"a.cj"}})"_json, tdp));

    CodeActionContext ctx;
    EXPECT_FALSE(FromJSON(R"({"diagnostics":null})"_json, ctx));
    EXPECT_FALSE(FromJSON(R"({"diagnostics":5})"_json, ctx));
    // production code dereferences the optional without engaging it
    ctx.only.emplace();
    EXPECT_TRUE(FromJSON(R"({"diagnostics":[],"only":["quickfix"]})"_json, ctx));
    EXPECT_TRUE(FromJSON(R"({"diagnostics":[],"only":null})"_json, ctx));

    ApplyWorkspaceEditParams a;
    nlohmann::json out;
    EXPECT_TRUE(ToJSON(a, out));
    a.edit.changes["file:///a.cj"] = {};
    nlohmann::json out2;
    EXPECT_TRUE(ToJSON(a, out2));
    a.edit.documentChanges.push_back(nlohmann::json::object());
    nlohmann::json out3;
    EXPECT_TRUE(ToJSON(a, out3));

    TweakArgs tw;
    nlohmann::json twJson =
        R"({"file":"a.cj","selection":{"start":{"line":1,"character":2},"end":{"line":3,"character":4}},)"
        R"("tweakID":"t","extraOptions":{"s":"x","a":[1,2],"o":{"k":1},"b":true,"n":3,"z":null}})"_json;
    EXPECT_TRUE(FromJSON(twJson, tw));
    EXPECT_EQ(tw.extraOptions["s"], "x");
    EXPECT_EQ(tw.extraOptions["a"], "[1,2]");
    EXPECT_EQ(tw.extraOptions["b"], "true");
    EXPECT_EQ(tw.extraOptions["n"], "3");
    EXPECT_EQ(tw.extraOptions.count("z"), 0u);
}

TEST_F(ProtocolCoverageTest, TypeHierarchyInvalidSymbolId)
{
    TypeHierarchyItem th;
    nlohmann::json thJson =
        R"({"item":{"name":"n","kind":5,"uri":"a.cj","range":{"start":{"line":0,"character":0},"end":{"line":0,)"
        R"("character":1}},"selectionRange":{"start":{"line":0,"character":0},"end":{"line":0,"character":1}},)"
        R"("data":{"symbolId":"notanumber"}}})"_json;
#ifdef NO_EXCEPTIONS
    (void)thJson;
#else
    EXPECT_TRUE(FromJSON(thJson, th));
    EXPECT_EQ(th.symbolId, ark::lsp::INVALID_SYMBOL_ID);
#endif
    CallHierarchyItem ch;
    nlohmann::json chJson =
        R"({"item":{"name":"n","kind":5,"uri":"a.cj","range":{"start":{"line":0,"character":0},"end":{"line":0,)"
        R"("character":1}},"selectionRange":{"start":{"line":0,"character":0},"end":{"line":0,"character":1}},)"
        R"("data":{"symbolId":"123"}}})"_json;
    EXPECT_TRUE(FromJSON(chJson, ch));
    EXPECT_EQ(ch.symbolId, 123u);
}

template <typename T1>
static void MalformedFromJsonAndToJsonBranchesPart1(T1 &ip)
{
    TextDocumentPositionParams pos;
    EXPECT_FALSE(FromJSON(R"({"position":{"line":1,"character":2}})"_json, pos));
    EXPECT_FALSE(FromJSON(R"({"textDocument":{},"position":5})"_json, pos));
    EXPECT_FALSE(FromJSON(R"({"textDocument":{"uri":null},"position":{"line":1,"character":2}})"_json, pos));
    EXPECT_FALSE(FromJSON(R"({"textDocument":{"uri":"a.cj"},"position":5})"_json, pos));
    EXPECT_FALSE(FromJSON(R"({"textDocument":{"uri":"a.cj"},"position":{"line":null,"character":2}})"_json, pos));
    EXPECT_FALSE(FromJSON(R"({"textDocument":{"uri":"a.cj"},"position":{"line":1,"character":null}})"_json, pos));
    OverrideMethodsParams ov;
    EXPECT_FALSE(FromJSON(R"({"position":{"line":1,"character":2}})"_json, ov));
    EXPECT_FALSE(FromJSON(R"({"textDocument":{},"position":5})"_json, ov));
    EXPECT_FALSE(FromJSON(R"({"textDocument":{"uri":null},"position":{"line":1,"character":2}})"_json, ov));
    EXPECT_FALSE(FromJSON(R"({"textDocument":{"uri":"a.cj"},"position":5})"_json, ov));
    EXPECT_FALSE(FromJSON(R"({"textDocument":{"uri":"a.cj"},"position":{"line":null,"character":2}})"_json, ov));
    EXPECT_FALSE(FromJSON(R"({"textDocument":{"uri":"a.cj"},"position":{"line":1,"character":null}})"_json, ov));
    ExportsNameParams ex;
    EXPECT_FALSE(FromJSON(R"({"position":{"line":1,"character":2}})"_json, ex));
    EXPECT_FALSE(FromJSON(R"({"textDocument":{},"position":5})"_json, ex));
    EXPECT_FALSE(FromJSON(R"({"textDocument":{"uri":null},"position":{"line":1,"character":2}})"_json, ex));
    EXPECT_FALSE(FromJSON(R"({"textDocument":{"uri":"a.cj"},"position":5})"_json, ex));
    EXPECT_FALSE(FromJSON(R"({"textDocument":{"uri":"a.cj"},"position":{"line":null,"character":2}})"_json, ex));
    EXPECT_FALSE(FromJSON(R"({"textDocument":{"uri":"a.cj"},"position":{"line":1,"character":null}})"_json, ex));
    SignatureHelpContext shc;
    EXPECT_TRUE(FromJSON(R"({"triggerKind":1,"triggerCharacter":null,"isRetrigger":null})"_json, shc));
    EXPECT_TRUE(FromJSON(R"({"triggerKind":1,"isRetrigger":true,"activeSignatureHelp":null})"_json, shc));
    EXPECT_TRUE(FromJSON(
        R"({"triggerKind":1,"activeSignatureHelp":{"activeParameter":null,"signatures":[]}})"_json, shc));
    EXPECT_TRUE(FromJSON(
        R"({"triggerKind":1,"activeSignatureHelp":{"activeParameter":2,"activeSignature":null,)"
        R"("signatures":[]}})"_json, shc));
    EXPECT_TRUE(FromJSON(
        R"({"triggerKind":1,"activeSignatureHelp":{"activeParameter":1,"activeSignature":0,)"
        R"("signatures":[]}})"_json, shc));
    EXPECT_TRUE(FromJSON(R"({"triggerKind":1,"activeSignatureHelp":{"signatures":[]}})"_json, shc));
    SignatureHelpParams shp;
    EXPECT_TRUE(FromJSON(
        R"({"textDocument":{"uri":"a.cj"},"position":{"line":1,"character":2},"context":null})"_json, shp));
    MessageHeaderEndOfLine::SetIsDeveco(false);
    EXPECT_TRUE(FromJSON(R"({"capabilities":{"textDocument":{}},"initializationOptions":{"other":1}})"_json, ip));
    EXPECT_EQ(ip.rootUri.file, "");
}

template <typename T1>
static void MalformedFromJsonAndToJsonBranchesPart2(T1 &ip)
{
    EXPECT_TRUE(FromJSON(
        R"({"capabilities":{"textDocument":{}},"rootUri":"file:///root",)"
        R"("initializationOptions":{"cangjieRootUri":null}})"_json, ip));
    EXPECT_TRUE(FromJSON(
        R"({"capabilities":{"textDocument":{}},"rootUri":"file:///root",)"
        R"("initializationOptions":{"cangjieRootUri":""}})"_json, ip));
    InitializeParams ipEmptySingle;
    EXPECT_TRUE(FromJSON(
        R"({"capabilities":{"textDocument":{}},"initializationOptions":{"singleFilePath":""}})"_json, ipEmptySingle));
    EXPECT_EQ(ipEmptySingle.rootUri.file, "");
    InitializeParams ipSingleSlash;
    EXPECT_TRUE(FromJSON(
        R"({"capabilities":{"textDocument":{}},)"
        R"("initializationOptions":{"singleFilePath":"C:/dir/a.cj"}})"_json, ipSingleSlash));
    EXPECT_FALSE(ipSingleSlash.rootUri.file.empty());
    InitializeParams ipSingleNoSlash;
    EXPECT_TRUE(FromJSON(
        R"({"capabilities":{"textDocument":{}},)"
        R"("initializationOptions":{"singleFilePath":"noslash.cj"}})"_json, ipSingleNoSlash));
    EXPECT_FALSE(ipSingleNoSlash.rootUri.file.empty());
    MessageHeaderEndOfLine::SetIsDeveco(false);
    InitializeParams ipCaps;
    EXPECT_TRUE(FromJSON(
        R"({"capabilities":{"textDocument":{"documentHighlight":null,"typeHierarchy":1,)"
        R"("publishDiagnostics":{"versionSupport":null},"completion":{"completionItem":{}},"hover":null,)"
        R"("documentLink":"x"}}})"_json, ipCaps));
    InitializeParams ipCapsAll;
    EXPECT_TRUE(FromJSON(R"({"capabilities": {"textDocument": {
        "documentHighlight": {}, "typeHierarchy": {}, "publishDiagnostics": {"versionSupport": true},
        "completion": {"completionItem": {}}, "hover": {}, "documentLink": {}
    }}})"_json, ipCapsAll));
    CompletionContext cc;
    EXPECT_FALSE(FromJSON(R"({})"_json, cc));
    EXPECT_FALSE(FromJSON(R"({"triggerKind":null})"_json, cc));
    EXPECT_TRUE(FromJSON(R"({"triggerKind":1})"_json, cc));
    EXPECT_TRUE(FromJSON(R"({"triggerKind":2})"_json, cc));
    EXPECT_TRUE(FromJSON(R"({"triggerKind":2,"triggerCharacter":null})"_json, cc));
    EXPECT_TRUE(FromJSON(R"({"triggerKind":2,"triggerCharacter":"."})"_json, cc));
    CompletionParams cp;
    EXPECT_TRUE(FromJSON(
        R"({"textDocument":{"uri":"a.cj"},"position":{"line":1,"character":2},"context":null})"_json, cp));
}

template <typename T1, typename T2>
static void MalformedFromJsonAndToJsonBranchesPart3(T1 &st, T2 &diag)
{
    EXPECT_FALSE(FromJSON(R"({"textDocument":5})"_json, st));
    EXPECT_FALSE(FromJSON(R"({"textDocument":{"uri":null}})"_json, st));
    DidChangeTextDocumentParams dc;
    EXPECT_FALSE(FromJSON(R"({"textDocument":{"uri":null,"version":1},"contentChanges":[{"text":"x"}]})"_json, dc));
    EXPECT_FALSE(FromJSON(
        R"({"textDocument":{"uri":"a.cj","version":null},"contentChanges":[{"text":"x"}]})"_json, dc));
    nlohmann::json badChanges = R"({"textDocument": {"uri": "a.cj", "version": 1}, "contentChanges": [
        {"text": null},
        {"text": "a", "range": {"start": null, "end": {}}},
        {"text": "a", "range": {"start": {}, "end": null}},
        {"text": "a", "range": {"start": 5, "end": {}}},
        {"text": "a", "range": {"start": {}, "end": 5}},
        {"text": "a", "range": {"start": {"line": null, "character": 0}, "end": {"line": 0, "character": 0}}},
        {"text": "a", "range": {"start": {"line": 0, "character": null}, "end": {"line": 0, "character": 0}}},
        {"text": "a", "range": {"start": {"line": 0, "character": 0}, "end": {"line": null, "character": 0}}},
        {"text": "a", "range": {"start": {"line": 0, "character": 0}, "end": {"line": 0, "character": null}}},
        {"text":"ok"}
    ]})"_json;
    EXPECT_TRUE(FromJSON(badChanges, dc));
    ASSERT_EQ(dc.contentChanges.size(), 1u);
    RenameParams rp;
    EXPECT_FALSE(FromJSON(R"({"textDocument":{"uri":null},"newName":null})"_json, rp));
    diag.range.start = Cangjie::Position{0, 1, 2};
    diag.range.end = Cangjie::Position{0, 3, 4};
    diag.severity = 1;
    diag.code = CODE_2;
    diag.source = "src";
    diag.message = "msg";
    diag.tags.push_back(1);
    diag.category = CATEGORY_3;
    diag.relatedInformation.emplace();
    diag.relatedInformation->push_back(DiagnosticRelatedInformation{});
    diag.codeActions.emplace();
    CodeAction innerAction;
    innerAction.title = "t";
    innerAction.diagnostics.emplace();
    innerAction.diagnostics->push_back(diag);
    diag.codeActions->push_back(innerAction);
    nlohmann::json diagJson;
    EXPECT_TRUE(ToJSON(diag, diagJson));
}

template <typename T1, typename T2>
static void MalformedFromJsonAndToJsonBranchesPart4(T1 &diag, T2 &pub)
{
    pub.uri.file = "file:///a.cj";
    pub.diagnostics.push_back(diag);
    nlohmann::json pubJson;
    EXPECT_TRUE(ToJSON(pub, pubJson));
    DocumentSymbol ds;
    ds.name = "s";
    DocumentSymbol child;
    child.name = "c";
    ds.children.push_back(child);
    nlohmann::json dsJson;
    EXPECT_TRUE(ToJSON(ds, dsJson));
    ASSERT_TRUE(dsJson.contains("children"));
    EXPECT_FALSE(dsJson["children"].empty());
    CodeAction ca;
    ca.title = "ca";
    ca.diagnostics.emplace();
    ca.diagnostics->push_back(diag);
    ca.edit.emplace();
    ca.command.emplace();
    ca.command->title = "cmd";
    ca.command->command = "cmd.id";
    nlohmann::json caJson;
    EXPECT_TRUE(ToJSON(ca, caJson));
    ApplyWorkspaceEditParams we;
    nlohmann::json weJson;
    EXPECT_TRUE(ToJSON(we, weJson));
    we.edit.documentChanges.push_back(nlohmann::json::object());
    nlohmann::json weJson2;
    EXPECT_TRUE(ToJSON(we, weJson2));
    TweakArgs tw;
    EXPECT_TRUE(FromJSON(
        R"({"file":"a.cj","selection":{"start":{"line":0,"character":0},"end":{"line":0,"character":1}},)"
        R"("tweakID":"t","extraOptions":{"z":null,"s":"x"}})"_json, tw));
}

TEST_F(ProtocolCoverageTest, MalformedFromJsonAndToJsonBranches)
{
    InitializeParams ip;
    SemanticTokensParams st;
    DiagnosticToken diag;
    PublishDiagnosticsParams pub;
    MalformedFromJsonAndToJsonBranchesPart1(ip);
    MalformedFromJsonAndToJsonBranchesPart2(ip);
    MalformedFromJsonAndToJsonBranchesPart3(st, diag);
    MalformedFromJsonAndToJsonBranchesPart4(diag, pub);
}

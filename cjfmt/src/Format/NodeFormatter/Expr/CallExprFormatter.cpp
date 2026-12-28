// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include "Format/NodeFormatter/Expr/CallExprFormatter.h"
#include "Format/ASTToFormatSource.h"
#include "cangjie/AST/Node.h"

namespace Cangjie::Format {
using namespace Cangjie::AST;

namespace {
bool ShouldKeepBreakAfterClosure(const FuncArg& arg, const FuncArg& next, const SourceManager& sm)
{
    if (arg.end.line >= next.begin.line) {
        return false;
    }
    auto chain = As<ASTKind::OPTIONAL_CHAIN_EXPR>(arg.expr.get());
    auto closure = As<ASTKind::TRAIL_CLOSURE_EXPR>(chain ? chain->expr.get() : arg.expr.get());
    auto call = closure ? As<ASTKind::CALL_EXPR>(closure->expr.get()) : nullptr;
    if (!call || !closure->lambda || closure->lambda->begin.line == closure->lambda->end.line) {
        return false;
    }
    // These suffixes can expand a member call after the outer list has chosen its breaks.
    if (auto optional = As<ASTKind::OPTIONAL_EXPR>(call->baseFunc.get())) {
        return optional->baseExpr->astKind == ASTKind::MEMBER_ACCESS;
    }
    return call->baseFunc->astKind == ASTKind::MEMBER_ACCESS &&
        call->rightParenPos.line == closure->lambda->begin.line &&
        sm.GetContentBetween(call->rightParenPos, closure->lambda->begin).find("/*") != std::string::npos;
}
} // namespace

void CallExprFormatter::ASTToDoc(Doc& doc, Ptr<Cangjie::AST::Node> node, int level, FuncOptions& funcOptions)
{
    auto expr = As<ASTKind::CALL_EXPR>(node);
    AddCallExpr(doc, *expr, level, funcOptions);
}

void CallExprFormatter::AddCallExpr(
    Doc& doc, const Cangjie::AST::CallExpr& callExpr, int level, FuncOptions funcOptions)
{
    doc.type = DocType::CONCAT;
    doc.indent = level;
    Doc group(DocType::GROUP, level, "");

    group.members.emplace_back(astToFormatSource.ASTToDoc(callExpr.baseFunc.get(), level, funcOptions));
    if (callExpr.baseFunc->astKind == ASTKind::LAMBDA_EXPR && callExpr.args.empty()) {
        group.members.emplace_back(DocType::STRING, level, "()");
        doc.members.emplace_back(group);
        return;
    }
    group.members.emplace_back(DocType::STRING, level, "(");
    doc.members.emplace_back(group);

    if (astToFormatSource.ShouldPreserveMultilineCallLayout(callExpr) ||
        astToFormatSource.IsMultipleLineArg(callExpr.args)) {
        AddBreakLineCallArgs(doc, callExpr, level);
        return;
    }
    Doc args(DocType::ARGS, level, "");
    if (!callExpr.args.empty()) {
        args.members.emplace_back(DocType::SOFTLINE, level + 1, "");
        for (size_t i = 0; i < callExpr.args.size(); ++i) {
            const auto& n = callExpr.args[i];
            // A nested call's own continuation should be one level deeper than
            // the continuation of its containing argument list.
            args.members.emplace_back(astToFormatSource.ASTToDoc(n.get(), level + 1));
            if (n->commaPos != INVALID_POSITION) {
                args.members.emplace_back(DocType::STRING, level, ",");
            }
            if (i + 1 < callExpr.args.size()) {
                const bool keepBreak = ShouldKeepBreakAfterClosure(*n, *callExpr.args[i + 1], astToFormatSource.sm);
                Doc separator(keepBreak ? DocType::LINE : DocType::SOFTLINE_WITH_SPACE, level + 1, "");
                separator.breakKind = BreakKind::LIST;
                args.members.emplace_back(std::move(separator));
            }
        }
    }
    doc.members.emplace_back(args);
    doc.members.emplace_back(DocType::STRING, level, ")");
    if (callExpr.hasSemi) {
        doc.members.emplace_back(DocType::STRING, level, ";");
    }
}

void CallExprFormatter::AddBreakLineCallArgs(Doc& doc, const Cangjie::AST::CallExpr& callExpr, int level)
{
    for (auto it = callExpr.args.begin(); it != callExpr.args.end(); ++it) {
        doc.members.emplace_back(DocType::LINE, level + 1, "");
        doc.members.emplace_back(astToFormatSource.ASTToDoc(it->get(), level + 1));
        if ((*it)->commaPos != INVALID_POSITION) {
            doc.members.emplace_back(DocType::STRING, level + 1, ",");
        }
        if (*it == callExpr.args.back()) {
            break;
        }
    }
    doc.members.emplace_back(DocType::LINE, level, "");
    doc.members.emplace_back(DocType::STRING, level, ")");
    if (callExpr.hasSemi) {
        doc.members.emplace_back(DocType::STRING, level, ";");
    }
}
} // namespace Cangjie::Format

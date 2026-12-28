// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include "Format/NodeFormatter/Node/FuncParamListFormatter.h"
#include "Format/ASTToFormatSource.h"
#include "Format/NodeFormatter/ListLayout.h"
#include "cangjie/AST/Node.h"

namespace Cangjie::Format {
using namespace Cangjie::AST;

void FuncParamListFormatter::ASTToDoc(Doc& doc, Ptr<Cangjie::AST::Node> node, int level, FuncOptions& funcOptions)
{
    auto paramList = As<ASTKind::FUNC_PARAM_LIST>(node);
    AddFuncParamList(doc, *paramList, level, funcOptions);
}

bool FuncParamListFormatter::IsMultipleLineMacroExpandParam(const AST::FuncParamList& funcParamList)
{
    if (funcParamList.params.size() > 1) {
        for (auto& n : funcParamList.params) {
            if (n->astKind == ASTKind::MACRO_EXPAND_PARAM) {
                return true;
            }
        }
    } else if (funcParamList.params.size() == 1) {
        if (funcParamList.params[0]->astKind == ASTKind::MACRO_EXPAND_PARAM) {
            auto  pMacroExpendParam = As<ASTKind::MACRO_EXPAND_PARAM>(funcParamList.params[0]);
            if (pMacroExpendParam->invocation.rightSquarePos != INVALID_POSITION &&
                pMacroExpendParam->invocation.rightSquarePos.line !=
                pMacroExpendParam->invocation.attrs.back().End().line) {
                return true;
            }
            if (pMacroExpendParam->invocation.decl &&
                pMacroExpendParam->invocation.decl->astKind == AST::ASTKind::MACRO_EXPAND_PARAM) {
                return true;
            }
        }
    }
    return false;
}

void FuncParamListFormatter::AddFuncParamList(
    Doc& doc, const AST::FuncParamList& funcParamList, int level, FuncOptions funcOptions)
{
    doc.type = DocType::CONCAT;
    doc.indent = level;
    if (funcParamList.params.empty()) {
        AddEmptyParam(doc, level);
        return;
    }
    doc.members.emplace_back(DocType::STRING, level, "(");

    bool isMultipleLineMacroExpandParam = IsMultipleLineMacroExpandParam(funcParamList);
    if (isMultipleLineMacroExpandParam ||
        ShouldPreserveMultilineLayout(funcParamList.rightParenPos.line, funcParamList.params)) {
        astToFormatSource.AddBreakLineParam(doc, funcParamList, level, funcOptions);
        return;
    }

    // Keep separators outside each parameter so fitting measures one complete parameter and comma.
    Doc args(DocType::FILL, level + 1, "");
    if (funcParamList.params.front()->astKind == ASTKind::FUNC_PARAM) {
        args.members.emplace_back(DocType::SOFTLINE, level + 1, "");
    }
    for (auto& n : funcParamList.params) {
        args.members.emplace_back(astToFormatSource.ASTToDoc(n.get(), level + 1, funcOptions));
        if (n != funcParamList.params.back()) {
            args.members.emplace_back(DocType::STRING, level + 1, ",");
            Doc separator(DocType::SOFTLINE_WITH_SPACE, level + 1, "");
            separator.breakKind = BreakKind::LIST;
            args.members.emplace_back(std::move(separator));
        }
        if (n == funcParamList.params.back() && n->commaPos != INVALID_POSITION) {
            args.members.emplace_back(DocType::STRING, level + 1, ", ...");
        }
    }
    doc.members.emplace_back(std::move(args));
    doc.members.emplace_back(DocType::STRING, level, ")");
}

bool FuncParamListFormatter::ShouldPreserveMultilineLayout(const int& rightParentPosLine,
    const std::vector<OwnedPtr<AST::FuncParam>>& params) const
{
    return PreserveExpandedList(rightParentPosLine, params);
}

void FuncParamListFormatter::AddEmptyParam(Doc& doc, int level)
{
    doc.members.emplace_back(DocType::STRING, level, "()");
}
} // namespace Cangjie::Format

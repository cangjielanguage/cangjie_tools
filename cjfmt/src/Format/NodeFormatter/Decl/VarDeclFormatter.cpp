// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include "Format/NodeFormatter/Decl/VarDeclFormatter.h"
#include "Format/ASTToFormatSource.h"
#include "cangjie/AST/Node.h"

namespace Cangjie::Format {
using namespace Cangjie::AST;

void VarDeclFormatter::ASTToDoc(Doc& doc, Ptr<Cangjie::AST::Node> node, int level, FuncOptions& funcOptions)
{
    auto varDecl = As<ASTKind::VAR_DECL>(node);
    AddVarDecl(doc, *varDecl, level, funcOptions);
}

void VarDeclFormatter::AddVarDecl(Doc& outer, const Cangjie::AST::VarDecl& varDecl, int level, FuncOptions funcOptions)
{
    outer.type = DocType::CONCAT;
    outer.indent = level;
    astToFormatSource.AddAnnotations(outer, varDecl.annotations, level, !varDecl.TestAttr(Attribute::ENUM_CONSTRUCTOR));
    auto& doc = varDecl.initializer && !varDecl.annotations.empty() ?
        outer.members.emplace_back(DocType::CONCAT, level, "") : outer;
    astToFormatSource.AddModifier(doc, varDecl.modifiers, level);
    if (!funcOptions.patternOrEnum) {
        doc.members.emplace_back(DocType::STRING, level, varDecl.isVar ? "var " : varDecl.isConst ? "" : "let ");
    }

    doc.members.emplace_back(DocType::STRING, level, varDecl.identifier.GetRawText());
    if (varDecl.type) {
        doc.members.emplace_back(DocType::STRING, level, ": ");
        doc.members.emplace_back(astToFormatSource.ASTToDoc(varDecl.type.get(), level));
    }
    if (varDecl.initializer) {
        astToFormatSource.AddAssignment(doc, astToFormatSource.ASTToDoc(varDecl.initializer.get(), level), level);
    }
}
} // namespace Cangjie::Format
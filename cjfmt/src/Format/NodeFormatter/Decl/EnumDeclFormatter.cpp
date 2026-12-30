// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include "Format/NodeFormatter/Decl/EnumDeclFormatter.h"
#include "Format/ASTToFormatSource.h"
#include "cangjie/AST/Node.h"

namespace Cangjie::Format {
using namespace Cangjie::AST;

void EnumConstructorsProcessor::DocToString(std::string&, int& pos, std::pair<Doc, Mode>& current,
    std::vector<std::pair<Doc, Mode>>& leftCmd)
{
    auto& parts = current.first.members;
    auto& values = parts.front();
    // Only real constructors decide whether to expand. The optional ellipsis may wrap independently.
    const bool forced = !values.members.empty() && values.members.back().type == DocType::BREAK_PARENT;
    const bool expand = forced || !Fits({values, Mode::MODE_FLAT}, options.lineLength - pos);
    auto push = [&](Doc& part) {
        const bool split = expand && part.type == DocType::SOFTLINE_WITH_SPACE;
        leftCmd.emplace_back(std::move(part), split ? Mode::MODE_BREAK : Mode::MODE_FLAT);
    };
    for (size_t i = parts.size(); i > 1; --i) {
        push(parts[i - 1]);
    }
    for (auto it = values.members.rbegin(); it != values.members.rend(); ++it) {
        push(*it);
    }
}

void EnumDeclFormatter::AddEnumDecl(Doc& doc, const Cangjie::AST::EnumDecl& enumDecl, int level)
{
    doc.type = DocType::CONCAT;
    doc.indent = level;

    if (!enumDecl.annotations.empty()) {
        astToFormatSource.AddAnnotations(doc, enumDecl.annotations, level);
    }
    astToFormatSource.AddModifier(doc, enumDecl.modifiers, level);
    doc.members.emplace_back(DocType::STRING, level, "enum ");
    doc.members.emplace_back(DocType::STRING, level, enumDecl.identifier.GetRawText());
    auto& generic = enumDecl.generic;
    if (generic) {
        astToFormatSource.AddGenericParams(doc, *generic, level);
    }
    if (!enumDecl.inheritedTypes.empty()) {
        AddEnumInheritedTypes(doc, enumDecl, level);
    }
    if (generic) {
        astToFormatSource.AddGenericBound(doc, *generic, level);
    }
    doc.members.emplace_back(DocType::STRING, level, " {");
    doc.members.emplace_back(DocType::LINE, level + 1, "");
    bool preserveMultilineConstructors = enumDecl.constructors.size() > 1 &&
        enumDecl.constructors.front()->begin.line != enumDecl.constructors.back()->begin.line;
    Doc valueGroup(DocType::GROUP, level + 1, "");
    FuncOptions funcOptions;
    funcOptions.patternOrEnum = true;
    for (auto& cons : enumDecl.constructors) {
        if (cons != enumDecl.constructors.front() || HasFirstOptionalSeparator(enumDecl)) {
            valueGroup.members.emplace_back(DocType::STRING, level + 1, "| ");
        }
        valueGroup.members.emplace_back(astToFormatSource.ASTToDoc(cons.get(), level + 1, funcOptions));
        if (cons != enumDecl.constructors.back()) {
            valueGroup.members.emplace_back(DocType::SOFTLINE_WITH_SPACE, level + 1, "");
        }
    }
    // Preserve forced breaks before comment budgets introduce line suffix boundaries.
    Doc list(DocType::ENUM_CONSTRUCTORS, level + 1, "");
    if (preserveMultilineConstructors || DocProcessor::MeasureFlat(valueGroup) < 0) {
        valueGroup.members.emplace_back(DocType::BREAK_PARENT, level + 1, "");
    }
    list.members.emplace_back(std::move(valueGroup));
    if (enumDecl.hasEllipsis) {
        list.members.emplace_back(DocType::SOFTLINE_WITH_SPACE, level + 1, "");
        list.members.emplace_back(DocType::STRING, level + 1, "| ...");
    }
    doc.members.emplace_back(std::move(list));
    AddEnumMembers(doc, enumDecl, level);
    doc.members.emplace_back(DocType::LINE, level, "");
    doc.members.emplace_back(DocType::STRING, level, "}");
}

void EnumDeclFormatter::AddEnumMembers(Doc& doc, const Cangjie::AST::EnumDecl& enumDecl, int level)
{
    if (!enumDecl.members.empty()) {
        doc.members.emplace_back(DocType::SEPARATE, level + 1, "");
        doc.members.emplace_back(DocType::LINE, level + 1, "");
        astToFormatSource.AddBodyMembers(doc, enumDecl.members, level + 1);
    }
}

void EnumDeclFormatter::AddEnumInheritedTypes(Doc& doc, const Cangjie::AST::EnumDecl& enumDecl, int level)
{
    doc.members.emplace_back(DocType::STRING, level, " <: ");
    Doc group(DocType::GROUP, level + 1, "");
    for (auto& type : enumDecl.inheritedTypes) {
        group.members.emplace_back(astToFormatSource.ASTToDoc(type.get(), level + 1));
        if (type != enumDecl.inheritedTypes.back()) {
            group.members.emplace_back(DocType::SOFTLINE_WITH_SPACE, level + 1, "");
            group.members.emplace_back(DocType::STRING, level + 1, "&");
            group.members.emplace_back(DocType::SOFTLINE_WITH_SPACE, level + 1, "");
        }
    }
    doc.members.emplace_back(group);
}

void EnumDeclFormatter::ASTToDoc(Doc& doc, Ptr<Cangjie::AST::Node> node, int level, FuncOptions&)
{
    auto enumDecl = As<ASTKind::ENUM_DECL>(node);
    AddEnumDecl(doc, *enumDecl, level);
}

bool EnumDeclFormatter::HasFirstOptionalSeparator(const EnumDecl& ed)
{
    if (!ed.constructors.empty() && !ed.bitOrPosVector.empty() &&
        (ed.constructors.front()->begin > ed.bitOrPosVector.front())) {
        return true;
    }
    if (ed.bitOrPosVector.empty()) { // enum E { }
        return false;
    }
    if (ed.constructors.empty()) { // enum E { | }
        return true;
    }
    return ed.bitOrPosVector.front() < ed.constructors.front()->GetBegin();
}
} // namespace Cangjie::Format

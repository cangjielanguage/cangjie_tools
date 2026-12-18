// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include "StructuralRuleGFUNC03.h"
#include "cangjie/Basic/Match.h"

namespace Cangjie::CodeCheck {
using namespace Cangjie;
using namespace Cangjie::AST;
using namespace Meta;

static bool IsSubClass(Ptr<AST::Ty> base, Ptr<AST::Ty> derived)
{
    std::vector<Ptr<AST::Ty>> pending{derived};
    std::set<Ptr<AST::Ty>> visited;
    while (!pending.empty()) {
        auto type = pending.back();
        pending.pop_back();
        if (!type || !type->IsClassLike() || !visited.insert(type).second) {
            continue;
        }
        if (base == type) {
            return true;
        }
        auto decl = StaticCast<AST::ClassLikeDecl*>(AST::Ty::GetDeclOfTy(type).get());
        if (!decl) {
            continue;
        }
        for (auto& super : decl->inheritedTypes) {
            pending.push_back(super->GetTy().Ty());
        }
    }
    return false;
}

static std::vector<Ptr<AST::Ty>> GetDataTys(const std::vector<AST::ModalTy>& modalTys)
{
    std::vector<Ptr<AST::Ty>> dataTys;
    dataTys.reserve(modalTys.size());
    for (auto& modalTy : modalTys) {
        dataTys.emplace_back(modalTy.Ty());
    }
    return dataTys;
}

static bool IsNotSameParams(std::vector<Ptr<AST::Ty>>& current, std::vector<Ptr<AST::Ty>>& target)
{
    if (current.size() != target.size()) {
        return true;
    }
    for (size_t i = 0; i < current.size(); i++) {
        if (current[i]->String() != target[i]->String()) {
            return true;
        }
    }
    return false;
}

static bool HasParentChildTypeRelation(std::vector<Ptr<AST::Ty>>& current, std::vector<Ptr<AST::Ty>>& target)
{
    if (current.size() != target.size()) {
        return false;
    }
    for (size_t i = 0; i < current.size(); i++) {
        if (!IsSubClass(current[i], target[i]) && !IsSubClass(target[i], current[i])) {
            return false;
        }
    }
    return true;
}

void StructuralRuleGFUNC03::FuncDeclProcessor(Ptr<Node> node)
{
    auto funcDecl = StaticCast<AST::FuncDecl*>(node);
    auto functy = DynamicCast<AST::FuncTy*>(funcDecl->GetTy().get());
    if (functy) {
        auto paramTys = GetDataTys(functy->paramTys);
        for (auto modifier : funcDecl->modifiers) {
            if (modifier.modifier== TokenKind::COMMON || modifier.modifier == TokenKind::SPECIFIC) {
                return;
            }
        }
        auto funcInfo = FuncInfo(funcDecl->identifier.GetRawText(), paramTys, blocks.top());
        localFuncInBlock[blocks.top()].insert(funcInfo);
        auto status = CheckFuncDecl(allFuncs, funcInfo);
        if (status == Status::IN_DIFF_SCOPE) {
            Diagnose(funcDecl->identifier.Begin(), funcDecl->identifier.End(),
                CodeCheckDiagKind::G_FUN_03_overload_in_different_scopes, funcDecl->identifier.Val());
        }
        if (status == Status::SUB_CLASS) {
            Diagnose(funcDecl->identifier.Begin(), funcDecl->identifier.End(),
                CodeCheckDiagKind::G_FUN_03_params_in_overload_funcs, funcDecl->identifier.Val());
        }
        allFuncs.insert(funcInfo);
    }
}

void StructuralRuleGFUNC03::FileProcessor(Ptr<Node> node)
{
    auto file = StaticCast<AST::File*>(node);
    auto& decls = file->decls;
    for (auto& decl : decls) {
        // The second part of the condition is for checking user code that does not conform to Cangjie syntax,
        // to prevent compilation failure.
        if (decl->astKind != ASTKind::FUNC_DECL || !decl->GetTy() || decl->GetTy()->kind != TypeKind::TYPE_FUNC) {
            continue;
        }
        auto funcDecl = StaticCast<AST::FuncDecl*>(decl.get());
        auto functy = DynamicCast<AST::FuncTy*>(funcDecl->GetTy().get());
        if (!functy) {
            continue;
        }
        auto paramTys = GetDataTys(functy->paramTys);
        for (auto modifier : funcDecl->modifiers) {
            if (modifier.modifier== TokenKind::COMMON || modifier.modifier == TokenKind::SPECIFIC) {
                return;
            }
        }
        auto funcInfo = FuncInfo(funcDecl->identifier.GetRawText(), paramTys, nullptr);
        auto status = CheckFuncDecl(allFuncs, funcInfo);
        if (status == Status::SUB_CLASS) {
            Diagnose(funcDecl->identifier.Begin(), funcDecl->identifier.End(),
                CodeCheckDiagKind::G_FUN_03_params_in_overload_funcs, funcDecl->identifier.Val());
        }
        allFuncs.insert(funcInfo);
    }
}

StructuralRuleGFUNC03::Status StructuralRuleGFUNC03::CheckFuncDecl(std::set<FuncInfo>& allFuncs, FuncInfo target)
{
    for (auto func : allFuncs) {
        if (func.identifier != target.identifier) {
            continue;
        }
        if (func.block != target.block && IsNotSameParams(func.paramTys, target.paramTys)) {
            return Status::IN_DIFF_SCOPE;
        }
        if (func.block == target.block && HasParentChildTypeRelation(func.paramTys, target.paramTys)) {
            return Status::SUB_CLASS;
        }
    }
    return Status::NONE;
}

void StructuralRuleGFUNC03::CheckFuncOverload(Ptr<Node> node)
{
    if (!node) {
        return;
    }

    auto preVisit = [this](Ptr<Node> node) -> VisitAction {
        if (node->astKind == ASTKind::FILE) {
            FileProcessor(node);
        }
        if (node->astKind == ASTKind::FUNC_DECL) {
            if (!blocks.empty()) {
                FuncDeclProcessor(node);
            }
        }
        if (node->astKind == ASTKind::BLOCK) {
            auto block = StaticCast<AST::Block*>(node);
            blocks.push(block);
        }
        return VisitAction::WALK_CHILDREN;
    };

    auto postVisit = [this](Ptr<Node> node) -> VisitAction {
        if (node->astKind == ASTKind::BLOCK) {
            auto block = StaticCast<AST::Block*>(node);
            for (auto func : localFuncInBlock[block]) {
                allFuncs.erase(func);
            }
            localFuncInBlock.erase(block);
            if (!blocks.empty()) {
                blocks.pop();
            }
        }
        return VisitAction::KEEP_DECISION;
    };

    Walker walker(node, preVisit, postVisit);
    walker.Walk();
}

void StructuralRuleGFUNC03::MatchPattern(ASTContext& ctx, Ptr<Node> node)
{
    (void)ctx;
    CheckFuncOverload(node);
}
} // namespace Cangjie::CodeCheck

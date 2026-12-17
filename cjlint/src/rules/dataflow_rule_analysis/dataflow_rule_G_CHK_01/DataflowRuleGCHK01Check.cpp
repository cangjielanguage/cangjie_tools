// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include "DataflowRuleGCHK01Check.h"
#include <queue>
#include <unordered_map>
#include <unordered_set>
#include "cangjie/AST/Match.h"
#include "cangjie/Utils/Utils.h"
#include "common/CommonFunc.h"

namespace Cangjie::CodeCheck {

using namespace Cangjie::CHIR;

using namespace Cangjie::CodeCheck::TaintData;

// Chech whether a exit node exist in a block in focus
static bool IsAnyReturnInBlock(CHIR::Block* block)
{
    auto exprs = block->GetExpressions();
    auto ret = std::find_if(
        exprs.begin(), exprs.end(), [](auto& expr) { return expr->GetExprKind() == CHIR::ExprKind::EXIT; });
    return ret != exprs.end();
}

static void GetDecontaminatBlockHelper(CHIR::Block* block, std::set<CHIR::Block*>& blockSet)
{
    std::vector<CHIR::Block*> pending{block};
    while (!pending.empty()) {
        auto current = pending.back();
        pending.pop_back();
        if (!blockSet.insert(current).second) {
            continue;
        }
        for (auto successor : current->GetSuccessors()) {
            pending.push_back(successor);
        }
    }
}

// Obtains the block after decontamination.
static std::set<CHIR::Block*> GetDecontaminatBlock(CHIR::Value* value)
{
    std::set<CHIR::Block*> blockSet;
    std::unordered_set<CHIR::Value*> visited;
    std::vector<CHIR::Value*> pending{value};
    while (!pending.empty()) {
        auto current = pending.back();
        pending.pop_back();
        if (!current || !visited.insert(current).second) {
            continue;
        }
        for (auto user : current->GetUsers()) {
            if (user->GetExprKind() != CHIR::ExprKind::BRANCH) {
                pending.push_back(user->GetResult());
                continue;
            }
            auto branch = StaticCast<CHIR::Branch*>(user);
            if (branch->GetCondition() != current) {
                continue;
            }
            auto trueBlock = branch->GetTrueBlock();
            auto falseBlock = branch->GetFalseBlock();
            if (IsAnyReturnInBlock(trueBlock)) {
                GetDecontaminatBlockHelper(falseBlock, blockSet);
            }
            if (IsAnyReturnInBlock(falseBlock)) {
                GetDecontaminatBlockHelper(trueBlock, blockSet);
            }
        }
    }
    return blockSet;
}

static bool IsMemberFunc(CHIR::Value* value)
{
    if (value->IsFuncWithBody()) {
        auto func = StaticCast<CHIR::Function*>(value);
        if (func->TestAttr(Attribute::STATIC)) {
            return false;
        }
        if (func->GetParentCustomTypeDef() || func->GetFuncKind() == CHIR::FuncKind::LAMBDA) {
            return true;
        }
    }
    return false;
}

static std::string GetArgName(CHIR::Value* value)
{
    std::unordered_set<CHIR::Value*> visited;
    while (value && value->IsLocalVar()) {
        auto localVar = StaticCast<CHIR::LocalVar*>(value);
        if (auto debug = localVar->GetDebugExpr()) {
            return debug->GetSrcCodeIdentifier();
        }
        auto expr = localVar->GetExpr();
        if (!expr || expr->GetExprKind() != CHIR::ExprKind::LOAD) {
            return localVar->GetIdentifier();
        }
        if (!visited.insert(value).second) {
            return "";
        }
        value = StaticCast<CHIR::Load*>(expr)->GetLocation();
    }
    return value ? value->GetSrcCodeIdentifier() : "";
}

template <typename T> bool DataflowRuleGCHK01Check::IsAlarmNotNeeded(T* apply)
{
    auto funcName = apply->GetCallee()->GetSrcCodeIdentifier();
    for (auto taintedFunc : taintPropagate) {
        if (taintedFunc.first.funcName == funcName) {
            return true;
        }
    }
    return false;
}

template <typename T> void DataflowRuleGCHK01Check::CheckApplyInUsers(T* apply, CHIR::Value* arg)
{
    if (IsAlarmNotNeeded<T>(apply)) {
        return;
    }
    auto args = apply->GetArgs();
    for (uint32_t i = 0; i < args.size(); ++i) {
        auto identifier = GetArgName(arg);
        auto block = apply->GetParentBlock();
        if (args[i] == arg &&
            (varInblockWithoutTainted.count(identifier) == 0 ||
                (varInblockWithoutTainted.count(identifier) > 0 &&
                    varInblockWithoutTainted[identifier].count(block) == 0))) {
            if (!reportedArgs.emplace(apply, i).second) {
                continue;
            }
            auto index = IsMemberFunc(apply->GetCallee()) ? i : i + 1;
            std::string tips = "the " + std::to_string(index) + "st argument is untrusted, we can't deliver it outter.";
            std::string identifier;
            if (auto callee = apply->GetCallee(); callee->IsLocalVar()) {
                auto lambda = StaticCast<const CHIR::LocalVar*>(callee)->GetExpr();
                CJC_ASSERT(lambda->GetExprKind() == CHIR::ExprKind::LAMBDA);
                identifier = StaticCast<const CHIR::Lambda*>(lambda)->GetSrcCodeIdentifier();
            } else {
                identifier = callee->GetSrcCodeIdentifier();
            }
            auto applyLoc = CommonFunc::GetCodePosition(apply);
            diagEngine->Diagnose(
                applyLoc.first, applyLoc.second, CodeCheckDiagKind::G_CHK_01_illegal_func_arg, identifier, tips);
        }
    }
}

template <typename T> void DataflowRuleGCHK01Check::CheckInvokeInUsers(T* invoke, CHIR::Value* arg)
{
    auto args = invoke->GetArgs();
    for (uint32_t i = 0; i < args.size(); ++i) {
        auto identifier = GetArgName(arg);
        auto block = invoke->GetParentBlock();
        if (args[i] == arg &&
            (varInblockWithoutTainted.count(identifier) == 0 ||
                (varInblockWithoutTainted.count(identifier) > 0 &&
                    varInblockWithoutTainted[identifier].count(block) == 0))) {
            if (!reportedArgs.emplace(invoke, i).second) {
                continue;
            }
            auto index = IsMemberFunc(invoke->GetOperand(0)) ? i : i + 1;
            std::string tips = "the " + std::to_string(index) + "st argument is untrusted, we can't deliver it outter.";
            auto invokeLoc = CommonFunc::GetCodePosition(invoke);
            diagEngine->Diagnose(invokeLoc.first, invokeLoc.second, CodeCheckDiagKind::G_CHK_01_illegal_func_arg,
                invoke->GetMethodName(), tips);
        }
    }
}

static CommonFunc::PositionPair GetCorrectCodeLoc(CHIR::Store* store)
{
    auto pos = CommonFunc::GetCodePosition(store);
    if (pos.first == Cangjie::Position{0, 0, 0}) {
        auto block = store->GetParentBlock();
        return CommonFunc::GetCodePosition(block->GetTerminator());
    }
    return pos;
}

void DataflowRuleGCHK01Check::CheckStoreInUsers(CHIR::Store* store, std::set<std::string>& taintedVars)
{
    auto localVar = DynamicCast<CHIR::LocalVar*>(store->GetLocation());
    if (localVar && localVar->IsRetValue()) {
        auto storeLoc = GetCorrectCodeLoc(store);
        diagEngine->Diagnose(storeLoc.first, storeLoc.second, CodeCheckDiagKind::G_CHK_01_illegal_return);
    } else {
        auto identifier = store->GetLocation()->GetSrcCodeIdentifier();
        taintedVars.insert(identifier);
        auto blockSet = GetDecontaminatBlock(store->GetLocation());
        varInblockWithoutTainted[identifier] = blockSet;
    }
}

void DataflowRuleGCHK01Check::CheckApplyUser(CHIR::Expression* user, CHIR::Value* result)
{
    if (user->GetExprKind() == CHIR::ExprKind::APPLY) {
        auto newApply = StaticCast<CHIR::Apply*>(user);
        CheckApplyInUsers<CHIR::Apply>(newApply, result);
        return;
    }
    if (user->GetExprKind() == CHIR::ExprKind::TRY_APPLY) {
        auto newApply = StaticCast<CHIR::TryApply*>(user);
        CheckApplyInUsers<CHIR::TryApply>(newApply, result);
        return;
    }
    if (user->GetExprKind() == CHIR::ExprKind::INVOKE) {
        auto invoke = StaticCast<CHIR::Invoke*>(user);
        CheckInvokeInUsers<CHIR::Invoke>(invoke, result);
        return;
    }
    if (user->GetExprKind() == CHIR::ExprKind::INVOKESTATIC) {
        auto invoke = StaticCast<CHIR::InvokeStatic*>(user);
        CheckInvokeInUsers<CHIR::InvokeStatic>(invoke, result);
        return;
    }
    if (user->GetExprKind() == CHIR::ExprKind::TRY_INVOKE) {
        auto invoke = StaticCast<CHIR::TryInvoke*>(user);
        CheckInvokeInUsers<CHIR::TryInvoke>(invoke, result);
        return;
    }
}

template <typename T> void DataflowRuleGCHK01Check::CheckApplyUsers(T* apply, std::set<std::string>& taintedVars)
{
    auto users = apply->GetResult()->GetUsers();
    for (auto user : users) {
        if (user->GetExprKind() == CHIR::ExprKind::STORE) {
            auto store = StaticCast<CHIR::Store*>(user);
            CheckStoreInUsers(store, taintedVars);
            continue;
        }
        // Let-type Warning
        CheckApplyUser(user, apply->GetResult());
    }
}

template <typename T> void DataflowRuleGCHK01Check::CheckApply(T* apply, std::set<std::string>& taintedVars)
{
    for (auto taintedFunc : taintSource) {
        if (CommonFunc::FindCHIRFunction(apply->GetCallee(), taintedFunc.first) && apply->GetResult()) {
            auto identifier = apply->GetResult()->GetIdentifier();
            taintedVars.insert(identifier);
            auto blockSet = GetDecontaminatBlock(apply->GetResult());
            varInblockWithoutTainted[identifier] = blockSet;
            CheckApplyUsers(apply, taintedVars);
            return;
        }
    }
    for (auto taintedFunc : taintPropagate) {
        if (CommonFunc::FindCHIRFunction(apply->GetCallee(), taintedFunc.first)) {
            auto args = apply->GetArgs();
            auto arg = std::find_if(args.begin(), args.end(), [&taintedVars](auto& arg) {
                auto identifier = GetArgName(arg);
                return taintedVars.count(identifier) > 0;
            });
            if (arg != args.end()) {
                auto result = taintedFunc.second.dst == RET_VAL ? apply->GetResult() : args[taintedFunc.second.dst - 1];
                auto identifier = GetArgName(result);
                taintedVars.insert(identifier);
                auto blockSet = GetDecontaminatBlock(result);
                varInblockWithoutTainted[identifier] = blockSet;
                auto users = result->GetUsers();
                auto user = std::find_if(users.begin(), users.end(),
                    [](auto& user) { return user->GetExprKind() == CHIR::ExprKind::STORE; });
                if (user != users.end()) {
                    auto store = StaticCast<CHIR::Store*>(*user);
                    CheckStoreInUsers(store, taintedVars);
                }
                return;
            }
        }
    }
}

void DataflowRuleGCHK01Check::CheckExpr(
    CHIR::Value* value, CHIR::LocalVar* result, std::set<std::string>& taintedVars)
{
    auto identifier = value->GetSrcCodeIdentifier().empty() ? value->GetIdentifier() : value->GetSrcCodeIdentifier();
    if (taintedVars.count(identifier) == 0) {
        return;
    }
    taintedVars.insert(result->GetIdentifier());
    auto users = result->GetUsers();
    for (auto user : users) {
        if (user->GetExprKind() != CHIR::ExprKind::STORE) {
            CheckApplyUser(user, result);
            continue;
        }
        auto store = StaticCast<CHIR::Store*>(user);
        auto storeLoc = store->GetLocation();
        if (auto localVar = DynamicCast<CHIR::LocalVar*>(storeLoc); localVar && localVar->IsRetValue()) {
            auto loc = GetCorrectCodeLoc(store);
            diagEngine->Diagnose(loc.first, loc.second, CodeCheckDiagKind::G_CHK_01_illegal_return);
            continue;
        }
        if (store->GetLocation() == result) {
            taintedVars.erase(identifier);
        } else {
            auto newVar = store->GetLocation()->GetSrcCodeIdentifier();
            taintedVars.insert(newVar);
            auto blockSet = GetDecontaminatBlock(store->GetLocation());
            varInblockWithoutTainted[newVar] = blockSet;
        }
    }
}

void DataflowRuleGCHK01Check::CheckStore(CHIR::Store* store, std::set<std::string>& taintedVars)
{
    auto value = store->GetValue();
    auto identifier = GetArgName(value);
    if (taintedVars.count(identifier) > 0) {
        auto storeLoc = store->GetLocation();
        auto localVar = DynamicCast<CHIR::LocalVar*>(storeLoc);
        if (localVar && localVar->IsRetValue()) {
            auto loc = GetCorrectCodeLoc(store);
            diagEngine->Diagnose(loc.first, loc.second, CodeCheckDiagKind::G_CHK_01_illegal_return);
        }
        taintedVars.insert(GetArgName(storeLoc));
    }
}

/**
 * Added support for tuple type data checking, for example
 * '''
 * var a1: (String,String,String,String) = (getArgs()[0],getArgs()[1],getArgs()[2],getArgs()[3])
 * var a2 = a1[0]
 * return a2
 * '''
 */
void DataflowRuleGCHK01Check::CheckTuple(CHIR::Tuple* tuple, std::set<std::string>& taintedVars)
{
    auto operands = tuple->GetElementValues();
    auto iter = std::find_if(operands.begin(), operands.end(), [&taintedVars](auto& operand) {
        auto identifier = GetArgName(operand);
        return taintedVars.count(identifier) > 0;
    });
    if (iter != operands.end()) {
        auto users = tuple->GetResult()->GetUsers();
        if (users.size() == 1 && users[0]->GetExprKind() == CHIR::ExprKind::STORE) {
            auto store = StaticCast<CHIR::Store*>(users[0]);
            CheckStoreInUsers(store, taintedVars);
        }
    }
}

void DataflowRuleGCHK01Check::CheckStoreElementRef(CHIR::StoreElementRef* storeElementRef,
    std::set<std::string>& taintedVars)
{
    auto base = storeElementRef->GetValue();
    auto identifier = GetArgName(base);
    if (taintedVars.count(identifier) > 0) {
        taintedVars.insert(GetArgName(storeElementRef->GetBase()));
    }
}

void DataflowRuleGCHK01Check::CheckField(CHIR::Field* field, std::set<std::string>& taintedVars)
{
    auto identifier = GetArgName(field->GetBase());
    if (taintedVars.count(identifier) > 0) {
        taintedVars.insert(GetArgName(field->GetResult()));
    }
}

void DataflowRuleGCHK01Check::CheckTaintExpr(CHIR::Expression* expr, std::set<std::string>& taintedVars)
{
    switch (expr->GetExprKind()) {
        case CHIR::ExprKind::APPLY:
            CheckApply(StaticCast<CHIR::Apply*>(expr), taintedVars);
            break;
        case CHIR::ExprKind::TRY_APPLY:
            CheckApply(StaticCast<CHIR::TryApply*>(expr), taintedVars);
            break;
        case CHIR::ExprKind::LOAD: {
            auto load = StaticCast<CHIR::Load*>(expr);
            CheckExpr(load->GetLocation(), load->GetResult(), taintedVars);
            break;
        }
        case CHIR::ExprKind::STORE:
            CheckStore(StaticCast<CHIR::Store*>(expr), taintedVars);
            break;
        case CHIR::ExprKind::CLASS_STATIC_CAST:
        case CHIR::ExprKind::NUMERIC_CAST: {
            auto typeCast = StaticCast<CHIR::TypeCast*>(expr);
            CheckExpr(typeCast->GetSourceValue(), typeCast->GetResult(), taintedVars);
            break;
        }
        case CHIR::ExprKind::BOX: {
            auto box = StaticCast<CHIR::Box*>(expr);
            CheckExpr(box->GetSourceValue(), box->GetResult(), taintedVars);
            break;
        }
        case CHIR::ExprKind::TUPLE:
            CheckTuple(StaticCast<CHIR::Tuple*>(expr), taintedVars);
            break;
        case CHIR::ExprKind::STORE_ELEMENT_REF:
            CheckStoreElementRef(StaticCast<CHIR::StoreElementRef*>(expr), taintedVars);
            break;
        case CHIR::ExprKind::FIELD:
            CheckField(StaticCast<CHIR::Field*>(expr), taintedVars);
            break;
        default:
            break;
    }
}

void DataflowRuleGCHK01Check::CheckFuncBody(CHIR::Block& entryBlock)
{
    // A block can be revisited as new taint reaches it. Report each call argument once.
    reportedArgs.clear();
    struct BlockState {
        std::set<std::string> taintedVars;
        bool queued = false;
    };
    std::unordered_map<CHIR::Block*, BlockState> inputs;
    std::queue<CHIR::Block*> pending;
    auto enqueue = [&](CHIR::Block* block, const std::set<std::string>& vars) {
        auto [it, inserted] = inputs.try_emplace(block);
        auto& state = it->second;
        auto oldSize = state.taintedVars.size();
        state.taintedVars.insert(vars.begin(), vars.end());
        // Visit even clean blocks once, then revisit only when a predecessor adds taint.
        if (!state.queued && (inserted || state.taintedVars.size() != oldSize)) {
            pending.push(block);
            state.queued = true;
        }
    };

    enqueue(&entryBlock, perilousGlobalVars);
    while (!pending.empty()) {
        auto block = pending.front();
        pending.pop();
        auto& state = inputs.at(block);
        state.queued = false;
        auto taintedVars = state.taintedVars;
        for (auto expr : block->GetExpressions()) {
            if (expr->GetExprKind() == CHIR::ExprKind::LAMBDA) {
                enqueue(StaticCast<CHIR::Lambda*>(expr)->GetEntryBlock(), perilousGlobalVars);
                continue;
            }
            CheckTaintExpr(expr, taintedVars);
        }
        for (auto successor : block->GetSuccessors()) {
            enqueue(successor, taintedVars);
        }
    }
}

void DataflowRuleGCHK01Check::CheckBlock(CHIR::Block* block)
{
    if (!block) {
        return;
    }
    for (auto expr : block->GetExpressions()) {
        if (expr->GetExprKind() == CHIR::ExprKind::APPLY) {
            auto apply = StaticCast<CHIR::Apply*>(expr);
            CheckApply<CHIR::Apply>(apply, perilousGlobalVars);
        }
    }
}

void DataflowRuleGCHK01Check::GetPerilousGlobalVar(CHIR::GlobalVar* globalVar)
{
    auto func = globalVar->GetInitFunc();
    if (func) {
        CheckBlock(func->GetEntryBlock());
    }
}

void DataflowRuleGCHK01Check::CheckBasedOnCHIR(CHIR::Package& package)
{
    auto globalVars = package.GetGlobalVarsWithInit();
    for (auto var : globalVars) {
        GetPerilousGlobalVar(var);
    }
    auto funcs = package.GetGlobalFuncsWithBody(false);
    for (auto& func : funcs) {
        auto identifier = func->GetIdentifier();
        // Check whether the function is the initialization function of global variables.
        // If yes, skip this step.
        // 5 means the length of the string "@_CGV$"
        if (identifier.size() > 5 && identifier.compare(0, 5, "@_CGV")) {
            CheckFuncBody(*func->GetEntryBlock());
        }
    }
}

} // namespace Cangjie::CodeCheck

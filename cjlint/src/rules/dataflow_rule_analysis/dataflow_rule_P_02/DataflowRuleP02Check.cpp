// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include "DataflowRuleP02Check.h"
#include <tuple>
#include <unordered_set>
#include "cangjie/AST/Match.h"
#include "cangjie/CHIR/IR/Package.h"
#include "cangjie/CHIR/Utils/Visitor/Visitor.h"
#include "common/CommonFunc.h"

namespace Cangjie::CodeCheck {

using namespace Cangjie::CHIR;

// Check whether the store node corresponds to the return value
static bool IsReturnStore(const CHIR::Store *store)
{
    auto localVar = DynamicCast<CHIR::LocalVar>(store->GetLocation());
    if (localVar && localVar->GetExpr() && localVar->GetExpr()->GetExprKind() == CHIR::ExprKind::ALLOCATE) {
        auto allocate = StaticCast<CHIR::Allocate *>(localVar->GetExpr());
        if (allocate->GetResult()->IsRetValue()) {
            return true;
        }
    }
    return false;
}

static bool IsMtxLoad(const CHIR::Load *load)
{
    auto location = load->GetLocation();
    if (location && location->GetType() && CommonFunc::PrintType(location->GetType()) == "ReentrantMutex") {
        return true;
    }
    return false;
}

static bool IsNotLetGlobalVar(const CHIR::Load *load)
{
    auto location = load->GetLocation();
    return !location->TestAttr(Attribute::READONLY);
}

DataflowRuleP02Check::MemberVarInChain DataflowRuleP02Check::GetAccessedMember(const CHIR::Value *value)
{
    auto expr = StaticCast<CHIR::LocalVar *>(value)->GetExpr();
    if (expr->GetExprKind() == CHIR::ExprKind::GET_ELEMENT_REF) {
        return GetMemberVarInChain<CHIR::GetElementRef>(StaticCast<CHIR::GetElementRef *>(expr));
    }
    if (expr->GetExprKind() == CHIR::ExprKind::STORE_ELEMENT_REF) {
        return GetMemberVarInChain<CHIR::StoreElementRef>(StaticCast<CHIR::StoreElementRef *>(expr));
    }
    if (expr->GetExprKind() == CHIR::ExprKind::FIELD) {
        return GetMemberVarInChain(expr);
    }
    return {};
}

void DataflowRuleP02Check::AddElementToSet(const CHIR::Value *value)
{
    if (!value->IsLocalVar()) {
        varStoreInSpawn.insert(value);
        return;
    }
    auto member = GetAccessedMember(value);
    if (!member.path.empty()) {
        varInChainStoreInSpawn.insert(member);
    }
}

template <typename T>
static void AddElementToMapWithMutexHelper(std::map<T, std::map<CHIR::Value*, std::set<Cangjie::Position>>>& varMap,
    T& value, CHIR::Value* mutex, Cangjie::Position& pos)
{
    if (varMap.count(value) == 0) {
        varMap[value] = {{mutex, {pos}}};
    } else if (varMap[value].count(mutex) == 0) {
        varMap[value].insert({mutex, {pos}});
    } else {
        varMap[value][mutex].insert(pos);
    }
}

template <typename T>
static void AddElementToMapWithoutMutexHelper(
    std::map<T, std::set<Cangjie::Position>>& varMap, T& value, Cangjie::Position& pos)
{
    if (varMap.count(value) == 0) {
        varMap[value] = {pos};
    } else if (varMap[value].count(pos) == 0) {
        varMap[value].insert(pos);
    }
}

void DataflowRuleP02Check::AddElementToMap(
    const CHIR::Value *value, Cangjie::Position pos, const LockState &lock)
{
    // A lock was acquired, but its identity is unavailable for comparison.
    if (lock.held && !lock.mutex) {
        return;
    }
    if (!value->IsLocalVar()) {
        if (lock.held) {
            AddElementToMapWithMutexHelper(varWithDiffLock, value, lock.mutex, pos);
        } else {
            AddElementToMapWithoutMutexHelper(varWithoutLock, value, pos);
        }
        return;
    }
    auto member = GetAccessedMember(value);
    if (member.path.empty()) {
        return;
    }
    if (!lock.held) {
        // A partial path still identifies an unprotected access at this position.
        AddElementToMapWithoutMutexHelper(varInChainWithoutLock, member, pos);
    } else if (member.base) {
        AddElementToMapWithMutexHelper(varInChainWithDiffLock, member, lock.mutex, pos);
    }
}

static CHIR::Value *GetClosureMutex(const CHIR::Invoke *invoke)
{
    auto localVar = StaticCast<CHIR::LocalVar *>(invoke->GetObject());
    if (localVar->GetDebugExpr()) {
        return localVar;
    }
    auto expr = localVar->GetExpr();
    if (!expr) {
        return nullptr;
    }
    return expr->GetOperand(0);
}

static CHIR::Type *GetPathInChain(const CHIR::Type *ty, size_t index, std::string &str)
{
    auto baseTy = ty;
    while (baseTy->IsRef()) {
        baseTy = StaticCast<CHIR::RefType *>(baseTy)->GetBaseType();
    }
    if (!baseTy) {
        return nullptr;
    }
    if (baseTy->IsClass()) {
        auto classTy = StaticCast<CHIR::ClassType *>(baseTy);
        auto classDef = classTy->GetClassDef();
        auto memberVar = classDef->GetInstanceVar(index);
        str += ("." + memberVar.name);
        return memberVar.type;
    } else if (baseTy->IsStruct()) {
        auto structTy = StaticCast<CHIR::StructType *>(baseTy);
        auto structDef = structTy->GetStructDef();
        auto memberVar = structDef->GetInstanceVar(index);
        str += ("." + memberVar.name);
        return memberVar.type;
    }
    return nullptr;
}

static std::string GetPathStr(const CHIR::Value *base, const std::vector<uint64_t> &path, std::string prefix)
{
    auto baseTy = base->GetType();
    for (auto i : path) {
        if (!baseTy) {
            break;
        }
        baseTy = GetPathInChain(baseTy, i, prefix);
    }
    return prefix;
}

template <typename T>
DataflowRuleP02Check::MemberVarInChain DataflowRuleP02Check::GetMemberVarInChain(const T* getElementRef)
{
    auto base = getElementRef->GetBase();
    auto path = &getElementRef->GetPath();
    std::vector<std::string> suffixes;
    MemberVarInChain result;
    std::unordered_set<CHIR::Value*> visited;
    while (base) {
        if (!visited.insert(base).second) {
            return {};
        }
        if (!base->IsLocalVar()) {
            result = {base, GetPathStr(base, *path, base->GetSrcCodeIdentifier())};
            break;
        }
        auto localVar = StaticCast<CHIR::LocalVar *>(base);
        if (auto debug = localVar->GetDebugExpr()) {
            result = {base, GetPathStr(base, *path, debug->GetSrcCodeIdentifier())};
            break;
        }
        auto expr = localVar->GetExpr();
        if (!expr || expr->GetExprKind() != CHIR::ExprKind::LOAD) {
            break;
        }
        auto location = StaticCast<CHIR::Load *>(expr)->GetLocation();
        if (!location->IsLocalVar()) {
            result = {base, GetPathStr(location, *path, location->GetSrcCodeIdentifier())};
            break;
        }
        auto parent = StaticCast<CHIR::LocalVar *>(location)->GetExpr();
        if (!parent || parent->GetExprKind() != CHIR::ExprKind::GET_ELEMENT_REF) {
            break;
        }
        suffixes.push_back(GetPathStr(location, *path, ""));
        auto ref = StaticCast<CHIR::GetElementRef *>(parent);
        base = ref->GetBase();
        path = &ref->GetPath();
    }
    // The path is collected from the leaf to the root.
    for (auto it = suffixes.rbegin(); it != suffixes.rend(); ++it) {
        result.path += *it;
    }
    return result;
}

DataflowRuleP02Check::MemberVarInChain DataflowRuleP02Check::GetMemberVarInChain(
    CHIR::Expression *expr)
{
    std::vector<std::string> suffixes;
    MemberVarInChain result;
    std::unordered_set<CHIR::Expression*> visited;
    CHIR::GetElementRef *ref = nullptr;
    while (expr) {
        if (!visited.insert(expr).second) {
            return {};
        }
        if (expr->GetExprKind() == CHIR::ExprKind::GET_ELEMENT_REF) {
            ref = StaticCast<CHIR::GetElementRef *>(expr);
            break;
        }
        CHIR::Value *base = nullptr;
        if (expr->GetExprKind() == CHIR::ExprKind::FIELD) {
            auto field = StaticCast<CHIR::Field *>(expr);
            base = field->GetBase();
            suffixes.push_back(GetPathStr(base, field->GetPath(), base->GetSrcCodeIdentifier()));
        } else if (expr->GetExprKind() == CHIR::ExprKind::LOAD) {
            base = StaticCast<CHIR::Load *>(expr)->GetLocation();
        } else {
            result.base = expr->GetResult();
            break;
        }
        if (!base->IsLocalVar()) {
            result.base = base;
            break;
        }
        expr = StaticCast<CHIR::LocalVar *>(base)->GetExpr();
    }
    if (ref) {
        result = GetMemberVarInChain<CHIR::GetElementRef>(ref);
        if (!result.base) {
            return {};
        }
    }
    for (auto it = suffixes.rbegin(); it != suffixes.rend(); ++it) {
        result.path += *it;
    }
    return result;
}

static bool IsGlobalOrMemberVarInChain(const CHIR::Value *value)
{
    if (!value->IsLocalVar()) {
        return true;
    }
    auto localVar = StaticCast<CHIR::LocalVar *>(value);
    auto expr = localVar->GetExpr();
    if (expr->GetExprKind() == CHIR::ExprKind::GET_ELEMENT_REF) {
        return true;
    }
    return false;
}

void DataflowRuleP02Check::CheckNonTerminal(
    const CHIR::Expression *expr, LockState &mutexLock)
{
    switch (expr->GetExprKind()) {
        case CHIR::ExprKind::STORE: {
            auto store = StaticCast<CHIR::Store *>(expr);
            auto value = store->GetLocation();
            AddElementToSet(value);
            if (!IsReturnStore(store)) {
                AddElementToMap(value, CommonFunc::GetCodePosition(store).first, mutexLock);
            }
            return;
        }
        case CHIR::ExprKind::STORE_ELEMENT_REF: {
            auto storeElementRef = StaticCast<CHIR::StoreElementRef *>(expr);
            auto value = storeElementRef->GetResult();
            AddElementToSet(value);
            AddElementToMap(value, CommonFunc::GetCodePosition(storeElementRef).first, mutexLock);
            return;
        }
        case CHIR::ExprKind::LOAD: {
            auto load = StaticCast<CHIR::Load *>(expr);
            auto users = load->GetResult()->GetUsers();
            /**
             * Skip the 'Load' Node In the Member Chain
             * class A {
             *  var a = 1
             *  func foo() {
             *      println(a) // %1: Load(this)-> %2: GetElementRef(%1, 1)
             *  }
             * }
             */
            if (users.size() == 1 && users[0]->GetExprKind() == CHIR::ExprKind::GET_ELEMENT_REF) {
                return;
            }
            auto value = load->GetLocation();
            // Temporary modification because CHIR didn't assign an position to load.
            auto pos = CommonFunc::GetCodePosition(load).first != Cangjie::Position(0, 0, 0)
                ? CommonFunc::GetCodePosition(load)
                : CommonFunc::GetCodePosition(value);
            if (IsGlobalOrMemberVarInChain(value) && !IsMtxLoad(load) && IsNotLetGlobalVar(load)) {
                AddElementToMap(value, pos.first, mutexLock);
            }
            return;
        }
        case CHIR::ExprKind::LAMBDA: {
            CheckSpawnClosure(StaticCast<const CHIR::Lambda*>(expr));
            return;
        }
        case CHIR::ExprKind::INVOKE:
            UpdateMutexLock(StaticCast<CHIR::Invoke *>(expr), mutexLock);
            return;
        default:
            return;
    }
}

void DataflowRuleP02Check::UpdateMutexLock(const CHIR::Invoke *invoke, LockState &mutexLock)
{
    auto name = invoke->GetMethodName();
    if ((name != "lock" && name != "unlock") || CommonFunc::PrintType(invoke->GetMethodType()) != "(Lock)->Unit") {
        return;
    }
    if (name == "unlock") {
        mutexLock = {};
        return;
    }
    auto mutex = GetClosureMutex(invoke);
    if (mutex && mutex->IsLocalVar()) {
        auto lockExpr = StaticCast<CHIR::LocalVar *>(mutex)->GetExpr();
        mutex = lockExpr ? GetMemberVarInChain(lockExpr).base : nullptr;
    }
    mutexLock = {true, mutex};
}

void DataflowRuleP02Check::CheckSpawnClosure(const CHIR::Lambda *spawnClosure)
{
    std::vector<std::pair<CHIR::Block *, LockState>> pending{{spawnClosure->GetEntryBlock(), {}}};
    std::set<std::tuple<CHIR::Block *, bool, CHIR::Value *>> visited;
    while (!pending.empty()) {
        auto [block, mutexLock] = pending.back();
        pending.pop_back();
        // The same block can be reached with different locks, including no lock.
        if (!visited.emplace(block, mutexLock.held, mutexLock.mutex).second) {
            continue;
        }
        for (auto expr : block->GetExpressions()) {
            if (!expr->IsTerminator()) {
                CheckNonTerminal(expr, mutexLock);
            }
        }
        for (auto successor : block->GetSuccessors()) {
            pending.emplace_back(successor, mutexLock);
        }
    }
}

template <typename T, typename = decltype(std::declval<T>().GetCallee())>
static CHIR::Function *GetSpawnClosure(const T *apply, AstFuncInfo spawenFunc)
{
    if (CommonFunc::FindCHIRFunction(apply->GetCallee(), spawenFunc)) {
        auto arg = StaticCast<CHIR::LocalVar *>(apply->GetArgs()[1]);
        auto argExpr = arg->GetExpr();
        if (!argExpr) {
            return nullptr;
        }
        auto func = argExpr->GetOperands()[0];
        if (func->IsFuncWithBody()) {
            return StaticCast<CHIR::Function *>(func);
        }
    }
    return nullptr;
}

template <typename T> void DataflowRuleP02Check::CheckApplyOrInVoke(const CHIR::Expression &expr)
{
    auto apply = StaticCast<T *>(&expr);
    auto spawnFunc = AstFuncInfo("init", "Future", {"Future", NOT_CARE}, ANY_TYPE, "std.core");
    if (CommonFunc::FindCHIRFunction(apply->GetCallee(), spawnFunc)) {
        auto lambdaVar = StaticCast<CHIR::LocalVar *>(apply->GetArgs()[1]);
        auto lambdaExpr = lambdaVar->GetExpr();
        if (lambdaExpr->GetExprKind() == CHIR::ExprKind::CLASS_STATIC_CAST) {
            auto cast = StaticCast<const CHIR::ClassStaticCast*>(lambdaExpr);
            CJC_ASSERT(cast->GetSourceValue()->IsLocalVar());
            lambdaExpr = StaticCast<const CHIR::LocalVar*>(cast->GetSourceValue())->GetExpr();
        }
        CJC_ASSERT(lambdaExpr->GetExprKind() == CHIR::ExprKind::LAMBDA);
        CheckSpawnClosure(StaticCast<const CHIR::Lambda*>(lambdaExpr));
    }
}

void DataflowRuleP02Check::CheckBasedOnCHIRFunc(CHIR::BlockGroup& body)
{
    Visitor::Visit(body, [this](CHIR::Expression &expr) {
        auto exprKind = expr.GetExprKind();
        if (exprKind == CHIR::ExprKind::LAMBDA) {
            CheckBasedOnCHIRFunc(*StaticCast<const CHIR::Lambda&>(expr).GetBody());
        }
        if (exprKind == CHIR::ExprKind::APPLY) {
            CheckApplyOrInVoke<CHIR::Apply>(expr);
        } else if (exprKind == CHIR::ExprKind::TRY_APPLY) {
            CheckApplyOrInVoke<CHIR::TryApply>(expr);
        }
        return CHIR::VisitResult::CONTINUE;
    });
}

void DataflowRuleP02Check::CheckBasedOnCHIR(CHIR::Package &package)
{
    auto funcs = package.GetGlobalFuncsWithBody(false);
    for (auto &func : funcs) {
        CheckBasedOnCHIRFunc(*func->GetBody());
    }
    PrintVarWithoutMutex();
    PrintVarInChainWithoutMutex();
    PrintVarWithDiffMutex();
    PrintVarInChainWithDiffMutex();
}

void DataflowRuleP02Check::PrintVarWithoutMutex()
{
    for (auto it : varWithoutLock) {
        if (varStoreInSpawn.count(it.first) == 0) {
            continue;
        }
        auto var = it.first;
        auto name = var->GetSrcCodeIdentifier();
        if (var->IsGlobalVarWithInitializer() && var->TestAttr(Attribute::STATIC)) {
            name = StaticCast<CHIR::GlobalVar *>(var)->
                GetParentCustomTypeDef()->GetSrcCodeIdentifier() + "." + name;
        }
        auto begpos = *it.second.begin();
        std::set<size_t> lineSets;
        for (auto pos : it.second) {
            lineSets.insert(pos.line);
        }
        std::string strLine;
        for (auto line : lineSets) {
            strLine += std::to_string(line);
            strLine += ",";
        }
        diagEngine->Diagnose(begpos, CodeCheckDiagKind::P_02_no_mutex, name, strLine);
    }
}

void DataflowRuleP02Check::PrintVarInChainWithoutMutex()
{
    for (auto it : varInChainWithoutLock) {
        if (varInChainStoreInSpawn.count(it.first) == 0) {
            continue;
        }
        auto name = it.first.path;
        auto begpos = *it.second.begin();
        std::set<size_t> lineSets;
        for (auto pos : it.second) {
            lineSets.insert(pos.line);
        }
        std::string strLine;
        for (auto line : lineSets) {
            strLine += std::to_string(line);
            strLine += ",";
        }
        diagEngine->Diagnose(begpos, CodeCheckDiagKind::P_02_no_mutex, name, strLine);
    }
}

void DataflowRuleP02Check::PrintVarWithDiffMutex()
{
    for (auto it : varWithDiffLock) {
        if (it.second.size() == 1) {
            continue;
        }
        std::string tips{};
        auto varName = it.first->GetSrcCodeIdentifier();
        for (auto mutexInfo : it.second) {
            for (auto pos : mutexInfo.second) {
                auto line = CommonFunc::GetCodePosition(mutexInfo.first).first.line;
                if (!line) {
                    return;
                }
                tips += "'" + varName + "'" + " used in line " + std::to_string(pos.line) +
                    " is protected by mutex in line " + std::to_string(line) + ", ";
            }
        }
        auto loc = CommonFunc::GetCodePosition(it.first);
        diagEngine->Diagnose(loc.first, loc.second, CodeCheckDiagKind::P_02_diff_mutex, tips);
    }
}

CommonFunc::PositionPair DataflowRuleP02Check::FindPositionOfMemberVar(const MemberVarInChain& memberVarInChain)
{
    auto memberChainName = memberVarInChain.path;
    // 5 is the length of string "this.", 0 means the begin of the string
    if (memberChainName.size() < 5 || memberChainName.substr(0, 5) != "this.") {
        return CommonFunc::GetCodePosition(memberVarInChain.base);
    }
    auto baseType = memberVarInChain.base->GetType();
    std::vector<Cangjie::CHIR::MemberVarInfo> members;
    if (baseType->IsRef()) {
        auto type = StaticCast<CHIR::RefType*>(baseType)->GetBaseType();
        auto classTy = DynamicCast<CHIR::ClassType*>(type);
        if (!classTy) {
            return CommonFunc::GetCodePosition(memberVarInChain.base);
        }
        auto classDef = classTy->GetClassDef();
        members = classDef->GetDirectInstanceVars();
    } else {
        auto structTy = DynamicCast<CHIR::StructType*>(baseType);
        if (!structTy) {
            return CommonFunc::GetCodePosition(memberVarInChain.base);
        }
        auto structDef = structTy->GetStructDef();
        members = structDef->GetAllInstanceVars();
    }
    size_t startPos = 5;
    size_t endPos = memberChainName.find('.', startPos);
    std::string memberVarName = endPos == std::string::npos ? memberChainName.substr(startPos)
                                                            : memberChainName.substr(startPos, endPos - startPos);
    auto it = std::find_if(
        members.begin(), members.end(), [&memberVarName](auto& member) { return member.name == memberVarName; });
    if (it == members.end()) {
        return CommonFunc::GetCodePosition(memberVarInChain.base);
    } else {
        auto loc = (*it).loc;
        auto begPos = Cangjie::Position(loc.GetFileID(), loc.GetBeginPos().line, loc.GetBeginPos().column);
        auto endPos = Cangjie::Position(loc.GetFileID(), loc.GetEndPos().line, loc.GetEndPos().column);
        return std::make_pair(begPos, endPos);
    }
}

void DataflowRuleP02Check::PrintVarInChainWithDiffMutex()
{
    for (auto it : varInChainWithDiffLock) {
        if (!it.first.base || it.second.size() == 1) {
            continue;
        }
        std::string tips{};
        auto fullName = it.first.path;
        // 5 is the length of string "this."
        auto varName = fullName.substr(0, 5) == "this." ? fullName.substr(5) : fullName;
        for (auto mutexInfo : it.second) {
            for (auto pos : mutexInfo.second) {
                auto line = CommonFunc::GetCodePosition(mutexInfo.first).first.line;
                if (!line) {
                    return;
                }
                tips += "'" + varName + "'" + " used in line " + std::to_string(pos.line) +
                    " is protected by mutex in line " + std::to_string(line) + ", ";
            }
        }
        auto pos = FindPositionOfMemberVar(it.first);
        diagEngine->Diagnose(pos.first, pos.second, CodeCheckDiagKind::P_02_diff_mutex, tips);
    }
}


} // namespace Cangjie::CodeCheck

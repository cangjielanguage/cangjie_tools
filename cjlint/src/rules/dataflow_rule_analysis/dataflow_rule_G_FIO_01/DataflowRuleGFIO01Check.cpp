// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include "DataflowRuleGFIO01Check.h"

using namespace Cangjie::CHIR;
using namespace Cangjie::CodeCheck;

template <> const std::optional<unsigned> Analysis<FIO01Domain>::blockLimit = std::nullopt;
template <> const AnalysisKind GenKillDomain<FIO01Domain>::mustOrMaybe = AnalysisKind::MAYBE;

static const std::vector<std::string> tempObject{"temp", "tmp", "temporary"};

static bool TempFileChecker(std::string path)
{
    (void)transform(path.begin(), path.end(), path.begin(), ::tolower);
    for (auto& item : tempObject) {
        if (path.find(item) != std::string::npos) {
            return true;
        }
    }
    return false;
}

// CHIR passes the receiver at index 0 and the path at index 1 for File.init and Path.init.
static constexpr size_t INIT_PATH_INDEX = 1;

static bool IsFsInit(const CHIRFuncInfo& info, const char* typeName)
{
    if (info.funcName != "init" || info.pkgName != "std.fs" || !info.parentTy) {
        return false;
    }
    const auto* def = info.parentTy->GetCustomTypeDef();
    return def != nullptr && def->GetSrcCodeIdentifier() == typeName;
}

static bool IsFileDelete(const CHIRFuncInfo& info)
{
    return info.funcName == "remove" && (info.pkgName == "std.fs" || info.pkgName == "std.os.posix");
}

static bool IsFileCreate(const CHIRFuncInfo& info)
{
    return info.funcName == "creat" && info.pkgName == "std.posix";
}

// For File(Path("..."), ...), recover the original string argument so diagnostics point to the literal.
static const Value* ResolvePathArg(const Value* path)
{
    auto* local = Cangjie::DynamicCast<const LocalVar>(path);
    auto* load = local != nullptr ? Cangjie::DynamicCast<Load>(local->GetExpr()) : nullptr;
    if (load == nullptr) {
        return path;
    }
    auto* location = load->GetLocation();
    for (auto* user : location->GetUsers()) {
        auto* init = Cangjie::DynamicCast<ApplyBase>(user);
        if (init == nullptr || !IsFsInit(CommonFunc::GetCHIRFuncInfo(init->GetCallee()), "Path")) {
            continue;
        }
        auto args = init->GetArgs();
        // Only the Path.init call whose receiver matches the loaded storage initializes this Path.
        if (args.size() > INIT_PATH_INDEX && args.front() == location) {
            return args[INIT_PATH_INDEX];
        }
    }
    return nullptr;
}

static const Value* GetFilePathArg(const ApplyBase* apply, const CHIRFuncInfo& info)
{
    if (IsFileCreate(info)) {
        auto args = apply->GetArgs();
        return args.empty() ? nullptr : args.front();
    }
    // Constructing a Path alone does not open a file.
    if (!IsFsInit(info, "File")) {
        return nullptr;
    }
    auto args = apply->GetArgs();
    return args.size() > INIT_PATH_INDEX ? ResolvePathArg(args[INIT_PATH_INDEX]) : nullptr;
}

static std::string GetFileName(const Value* value)
{
    if (!value->IsLocalVar()) {
        return "";
    }
    auto expr = Cangjie::StaticCast<Cangjie::CHIR::LocalVar*>(value)->GetExpr();
    if (expr->GetExprKind() == Cangjie::CHIR::ExprKind::CONSTANT) {
        auto constant = Cangjie::StaticCast<Cangjie::CHIR::Constant*>(expr);
        if (constant->IsStringLit()) {
            return constant->GetStringLitVal();
        }
    }
    return "";
}

static std::string GetRemovedFileName(const ApplyBase* apply)
{
    auto args = apply->GetArgs();
    const auto* path = args.empty() ? nullptr : ResolvePathArg(args.front());
    return path == nullptr ? "" : GetFileName(path);
}

template <typename T>
static void CheckApplyInAnalysisInit(T* apply, std::map<const std::string, size_t>& allocateIdxMap, size_t& allocateIdx)
{
    auto info = CommonFunc::GetCHIRFuncInfo(apply->GetCallee());
    const auto* path = GetFilePathArg(apply, info);
    if (path == nullptr) {
        return;
    }
    auto fileName = GetFileName(path);
    if (!fileName.empty() && TempFileChecker(fileName) && allocateIdxMap.find(fileName) == allocateIdxMap.end()) {
        allocateIdxMap.emplace(fileName, allocateIdx++);
    }
}

static void FIO01AnalysisHelper(
    Expression* expr, std::map<const std::string, size_t>& allocateIdxMap, size_t& allocateIdx)
{
    auto kind = expr->GetExprKind();
    if (kind == Cangjie::CHIR::ExprKind::APPLY) {
        auto apply = Cangjie::StaticCast<Cangjie::CHIR::Apply*>(expr);
        CheckApplyInAnalysisInit<Cangjie::CHIR::Apply>(apply, allocateIdxMap, allocateIdx);
    }
    if (kind == Cangjie::CHIR::ExprKind::TRY_APPLY) {
        auto apply = Cangjie::StaticCast<Cangjie::CHIR::TryApply*>(expr);
        CheckApplyInAnalysisInit<Cangjie::CHIR::TryApply>(apply, allocateIdxMap, allocateIdx);
    }
    if (expr->GetExprKind() == ExprKind::LAMBDA) {
        auto lambda = Cangjie::StaticCast<Cangjie::CHIR::Lambda*>(expr);
        auto blockGroup = lambda->GetBody();
        for (auto block : blockGroup->GetBlocks()) {
            for (auto expr : block->GetExpressions()) {
                FIO01AnalysisHelper(expr, allocateIdxMap, allocateIdx);
            }
        }
    }
}

FIO01Analysis::FIO01Analysis(Function* func, const std::vector<std::string>& files) : GenKillAnalysis(func)
{
    size_t allocateIdx = 0;
    for (auto fileName : files) {
        preFiles.emplace_back(fileName);
        allocateIdxMap.emplace(fileName, allocateIdx++);
    }
    for (auto bb : func->GetBody()->GetBlocks()) {
        for (auto expr : bb->GetExpressions()) {
            FIO01AnalysisHelper(expr, allocateIdxMap, allocateIdx);
        }
    }
    domainSize = allocateIdx;
}

template <typename T>
static void CheckApplyInGetFileName(
    T* apply, std::map<std::string, std::pair<Cangjie::Position, Cangjie::Position>>& fileNamePosMap)
{
    auto info = CommonFunc::GetCHIRFuncInfo(apply->GetCallee());
    const auto* path = GetFilePathArg(apply, info);
    if (path == nullptr) {
        return;
    }
    auto fileName = GetFileName(path);
    auto pos = CommonFunc::GetCodePosition(path);
    if (!fileName.empty() && TempFileChecker(fileName) && fileNamePosMap.find(fileName) == fileNamePosMap.end()) {
        fileNamePosMap.emplace(fileName, pos);
    }
}

static void GetFileNamePositionHelper(
    Expression* expr, std::map<std::string, std::pair<Cangjie::Position, Cangjie::Position>>& fileNamePosMap)
{
    auto kind = expr->GetExprKind();
    if (kind == Cangjie::CHIR::ExprKind::APPLY) {
        auto apply = Cangjie::StaticCast<Cangjie::CHIR::Apply*>(expr);
        CheckApplyInGetFileName<Cangjie::CHIR::Apply>(apply, fileNamePosMap);
    }
    if (kind == Cangjie::CHIR::ExprKind::TRY_APPLY) {
        auto apply = Cangjie::StaticCast<Cangjie::CHIR::TryApply*>(expr);
        CheckApplyInGetFileName<Cangjie::CHIR::TryApply>(apply, fileNamePosMap);
    }
    if (kind == ExprKind::LAMBDA) {
        auto lambda = Cangjie::StaticCast<Cangjie::CHIR::Lambda*>(expr);
        auto blockGroup = lambda->GetBody();
        for (auto block : blockGroup->GetBlocks()) {
            for (auto expr : block->GetExpressions()) {
                GetFileNamePositionHelper(expr, fileNamePosMap);
            }
        }
    }
}

static std::map<std::string, std::pair<Cangjie::Position, Cangjie::Position>> GetFileNamePosition(Function* func)
{
    std::map<std::string, std::pair<Cangjie::Position, Cangjie::Position>> fileNamePosMap;
    for (auto bb : func->GetBody()->GetBlocks()) {
        for (auto expr : bb->GetExpressions()) {
            GetFileNamePositionHelper(expr, fileNamePosMap);
        }
    }
    return fileNamePosMap;
}

void FIO01Analysis::InitializeFuncEntryState(FIO01Domain& state)
{
    state.kind = ReachableKind::REACHABLE;
    for (auto fileName : preFiles) {
        state.Gen(allocateIdxMap[fileName]);
    }
}

template <typename T>
static void CheckApplyInPropagate(
    const T* apply, FIO01Domain& state, std::map<const std::string, size_t>& allocateIdxMap)
{
    auto info = CommonFunc::GetCHIRFuncInfo(apply->GetCallee());
    if (IsFileDelete(info)) {
        auto fileName = GetRemovedFileName(apply);
        if (!fileName.empty() && TempFileChecker(fileName) && allocateIdxMap.find(fileName) != allocateIdxMap.end()) {
            state.Kill(allocateIdxMap[fileName]);
        }
        return;
    }
    const auto* path = GetFilePathArg(apply, info);
    if (path == nullptr) {
        return;
    }
    auto fileName = GetFileName(path);
    if (!fileName.empty() && allocateIdxMap.find(fileName) != allocateIdxMap.end()) {
        state.Gen(allocateIdxMap[fileName]);
    }
}
void FIO01Analysis::PropagateExpressionEffect(FIO01Domain& state, const Expression* expression)
{
    auto kind = expression->GetExprKind();
    if (kind == ExprKind::APPLY) {
        auto apply = Cangjie::StaticCast<Cangjie::CHIR::Apply*>(expression);
        CheckApplyInPropagate<Cangjie::CHIR::Apply>(apply, state, allocateIdxMap);
    }
}

std::optional<Block*> FIO01Analysis::PropagateTerminatorEffect(FIO01Domain& state, const Expression* terminator)
{
    auto kind = terminator->GetExprKind();
    if (kind == ExprKind::TRY_APPLY) {
        auto apply = Cangjie::StaticCast<Cangjie::CHIR::TryApply*>(terminator);
        CheckApplyInPropagate<Cangjie::CHIR::TryApply>(apply, state, allocateIdxMap);
    }
    return std::nullopt;
}

FIO01Domain FIO01Analysis::Bottom()
{
    return FIO01Domain(domainSize, &allocateIdxMap);
}

std::vector<std::string> DataflowRuleGFIO01Check::CheckDefaultParamFunc(CHIR::Function* func)
{
    std::vector<std::string> files{};
    auto analysis = std::make_unique<FIO01Analysis>(func);
    auto engine = Engine<FIO01Domain>(func, std::move(analysis));
    auto result = engine.IterateToFixpoint();
    if (!result) {
        return files;
    }
    const auto actionBeforeVisitExpr = [](const FIO01Domain&, Expression*, size_t) {};
    const auto actionAfterVisitExpr = [](const FIO01Domain&, Expression*, size_t) {};
    const auto actionOnTerminator = [&files](
                                        const FIO01Domain& state, const Expression* terminator, std::optional<Block*>) {
        if (terminator->GetExprKind() == CHIR::ExprKind::EXIT) {
            for (auto iter : *state.GetMap()) {
                if (state.IsTrueAt(iter.second)) {
                    files.emplace_back(iter.first);
                }
            }
        }
    };
    result->VisitWith(actionBeforeVisitExpr, actionAfterVisitExpr, actionOnTerminator);
    return files;
}

void DataflowRuleGFIO01Check::CheckNormalFunc(CHIR::Function* func, const std::vector<std::string>& files,
    std::map<std::string, std::pair<Cangjie::Position, Cangjie::Position>>& posMap)
{
    auto analysis = std::make_unique<FIO01Analysis>(func, files);
    auto engine = Engine<FIO01Domain>(func, std::move(analysis));
    auto result = engine.IterateToFixpoint();
    if (!result) {
        return;
    }

    const auto actionBeforeVisitExpr = [](const FIO01Domain&, Expression*, size_t) {};
    const auto actionAfterVisitExpr = [](const FIO01Domain&, Expression*, size_t) {};
    const auto actionOnTerminator = [this, &posMap](
                                        const FIO01Domain& state, const Expression* terminator, std::optional<Block*>) {
        if (terminator->GetExprKind() == CHIR::ExprKind::EXIT) {
            for (auto iter : *state.GetMap()) {
                if (state.IsTrueAt(iter.second)) {
                    auto returnPos = CommonFunc::GetCodePosition(terminator);
                    if (returnPos.first != Cangjie::Position(0, 0, 0)) {
                        diagEngine->Diagnose(posMap[iter.first].first, posMap[iter.first].second,
                            CodeCheckDiagKind::G_FIO_01, iter.first, returnPos.first.line, returnPos.first.column);
                    } else {
                        diagEngine->Diagnose(posMap[iter.first].first, posMap[iter.first].second,
                            CodeCheckDiagKind::G_FIO_01_compile_add_return, iter.first);
                    }
                }
            }
        }
    };
    result->VisitWith(actionBeforeVisitExpr, actionAfterVisitExpr, actionOnTerminator);
}

void DataflowRuleGFIO01Check::CheckBasedOnCHIR(CHIR::Package& package)
{
    // Collect the function translated from the default argument and bind it to the original function
    std::map<std::string, std::vector<std::string>> funcWithDefaultParams;
    std::map<std::string, std::map<std::string, std::pair<Cangjie::Position, Cangjie::Position>>> fileNamePosMap;
    for (auto func : package.GetGlobalFuncsWithBody(false)) {
        if (func->GetFuncKind() != FuncKind::DEFAULT_PARAMETER_FUNC) {
            continue;
        }
        auto files = CheckDefaultParamFunc(func);
        auto posMap = GetFileNamePosition(func);
        auto ownerFunc = func->GetParamDftValHostFunc()->GetIdentifier();
        if (funcWithDefaultParams.find(ownerFunc) == funcWithDefaultParams.end()) {
            funcWithDefaultParams[ownerFunc] = files;
            fileNamePosMap[ownerFunc] = posMap;
        } else {
            funcWithDefaultParams[ownerFunc].insert(funcWithDefaultParams[ownerFunc].end(), files.begin(), files.end());
            fileNamePosMap[ownerFunc].insert(posMap.begin(), posMap.end());
        }
    }

    for (auto func : package.GetGlobalFuncsWithBody(false)) {
        if (func->GetFuncKind() == FuncKind::DEFAULT_PARAMETER_FUNC) {
            continue;
        }
        // skip global var init func which is compilerAdd
        // Extract the first 5 characters to determine if it is a class automatically generated by the closure
        if (func->GetIdentifier().compare(0, 5, "@_CGV") == 0) {
            continue;
        }
        // Skip generic instantiation functions
        if (func->TestAttr(Attribute::GENERIC_INSTANTIATED)) {
            continue;
        }
        // Skip generic instantiation member functions
        if (func->GetOuterDeclaredOrExtendedDef() &&
            func->GetOuterDeclaredOrExtendedDef()->TestAttr(Attribute::GENERIC_INSTANTIATED)) {
            continue;
        }
        auto files = funcWithDefaultParams.find(func->GetIdentifier()) == funcWithDefaultParams.end()
            ? std::vector<std::string>()
            : funcWithDefaultParams[func->GetIdentifier()];
        auto posMap = GetFileNamePosition(func);
        if (fileNamePosMap.find(func->GetIdentifier()) != fileNamePosMap.end()) {
            fileNamePosMap[func->GetIdentifier()].insert(posMap.begin(), posMap.end());
            posMap = fileNamePosMap[func->GetIdentifier()];
        }
        CheckNormalFunc(func, files, posMap);
    }
}
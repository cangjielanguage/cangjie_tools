// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include "LSPCompilerInstance.h"

#include <algorithm>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>
#include "CjoManager.h"
#include "CompilerCangjieProject.h"
#include "DependencyGraph.h"
#include "cangjie/Driver/TempFileManager.h"
#include "common/Utils.h"
#ifdef __linux__
#include <malloc.h>
#endif

using namespace Cangjie;
using namespace AST;
using namespace Cangjie::FileUtil;
using namespace Cangjie::Utils;

namespace  {
inline bool ShouldSkipDecl(const Decl &decl)
{
    auto md = DynamicCast<const MacroDecl *>(&decl);
    const Decl &beCheckedDecl = md && md->desugarDecl ? *md->desugarDecl : decl;
    return beCheckedDecl.TestAnyAttr(Attribute::HAS_BROKEN, Attribute::IS_BROKEN)
        || !Ty::IsTyCorrect(beCheckedDecl.GetTy());
}

void RecoverIncompleteMacroMembers(File &file)
{
    if (!file.hasMacro) {
        return;
    }
    std::set<Position> missingMembers;
    std::vector<MacroInvocation *> declarations;
    Walker(&file, [&](Ptr<Node> node) {
        if (auto invocation = node->GetInvocation(); invocation && invocation->decl) {
            declarations.push_back(invocation.get());
        } else if (auto member = DynamicCast<MemberAccess>(node); member && member->field == INVALID_IDENTIFIER) {
            missingMembers.insert(member->dotPos);
        }
        return VisitAction::WALK_CHILDREN;
    }).Walk();
    if (missingMembers.empty()) {
        return;
    }
    const auto isIncompleteDot = [&missingMembers](const Token &token) {
        return token.kind == TokenKind::DOT && missingMembers.count(token.Begin()) != 0;
    };
    for (auto invocation : declarations) {
        auto &args = invocation->args;
        args.erase(std::remove_if(args.begin(), args.end(), isIncompleteDot), args.end());
    }
}

std::tuple<std::string, std::string> GetFullPackageNames(const ImportSpec& import)
{
    // Multi-imports are desugared after parser which should not be used for get package name.
    CJC_ASSERT(import.content.kind != ImportKind::IMPORT_MULTI);
    if (import.content.prefixPaths.empty()) {
        return std::tuple(import.content.identifier, "");
    }
    std::string packageName = import.content.GetPrefixPath();
    if (import.content.kind == ImportKind::IMPORT_ALL) {
        return std::tuple(packageName, "");
    }
    [[maybe_unused]] std::string maybePackageName = packageName + "." + import.content.identifier;
    return std::tuple(maybePackageName, packageName);
}
}

LSPCompilerInstance::LSPCompilerInstance(ark::Callbacks *cb, CompilerInvocation &invocation,
                                         std::unique_ptr<DiagnosticEngine> diag, std::string realPkgName,
                                         const std::unique_ptr<ark::ModuleManager> &moduleManger)
    : CompilerInstance(invocation, *diag), callback(cb), pkgNameForPath(std::move(realPkgName)),
      moduleManger(moduleManger)
{
    this->diagOwned = std::move(diag);
    (void)ExecuteCompilerApi("SetSourceCodeImportStatus", &ImportManager::SetSourceCodeImportStatus,
                             importManager, false);
}

std::unordered_map<std::string, ark::EdgeType> LSPCompilerInstance::UpdateUpstreamPkgs()
{
    const auto packages = GetSourcePackages();
    if (packages.empty()) {
        return {};
    }

    std::string curModule = GetCurrentModuleName();
    std::unordered_set<std::string> depends;
    if (!curModule.empty()) {
        depends = ark::CompilerCangjieProject::GetInstance()->GetOneModuleDeps(curModule, IsBuildScriptContext());
    }

    std::set<std::string> depPkgs;
    std::unordered_map<std::string, ark::EdgeType> depPkgsEdges;
    const std::unordered_map<TokenKind, ark::EdgeType> edgeKindMap = {
        {TokenKind::PUBLIC, ark::EdgeType::PUBLIC},
        {TokenKind::PROTECTED, ark::EdgeType::PROTECTED},
        {TokenKind::INTERNAL, ark::EdgeType::INTERNEL},
        {TokenKind::PRIVATE, ark::EdgeType::PRIVATE}
    };
    DependencyContext context = {depPkgs, depPkgsEdges, edgeKindMap};
    for (const auto &file : packages[0]->files) {
        for (auto &import : file->imports) {
            ProcessImport(import.get(), curModule, depends, context);
        }
    }
    if (!upstreamSourceSetName.empty()) {
        depPkgs.insert(upstreamSourceSetName + "-" +
                       ark::CompilerCangjieProject::GetInstance()->GetRealPackageName(pkgNameForPath));
    }
    upstreamPkgs = depPkgs;
    return depPkgsEdges;
}

void LSPCompilerInstance::UpdateDepPkgsEdges(const std::vector<std::string> &realDeps,
                                             TokenKind modifier,
                                             DependencyContext &context)
{
    for (const auto &realDep : realDeps) {
        if (context.depPkgsEdges.find(realDep) == context.depPkgsEdges.end() ||
            context.depPkgsEdges[realDep] < context.edgeKindMap.at(modifier)) {
            context.depPkgsEdges[realDep] = context.edgeKindMap.at(modifier);
        }
        context.depPkgs.insert(realDep);
    }
}

std::vector<std::string> LSPCompilerInstance::ResolveRealDeps(const std::string &dep)
{
    std::vector<std::string> realDeps;
    if (ark::CompilerCangjieProject::GetInstance()->IsCommonSpecificPkg(dep)) {
        std::vector<std::string> sourceSetGraph =
            ark::CompilerCangjieProject::GetInstance()->GetCommonSpecificSourceSetGraph(dep);
        for (const auto &sourceSet : sourceSetGraph) {
            if (sourceSet.empty()) {
                continue;
            }
            realDeps.push_back(sourceSet + "-" + dep);
        }
    }
    if (realDeps.empty()) {
        realDeps.push_back(dep);
    }
    return realDeps;
}

void LSPCompilerInstance::ProcessImport(const ark::ImportSpec *import,
                                        const std::string &curModule,
                                        const std::unordered_set<std::string> &depends,
                                        DependencyContext &context)
{
    if (import->IsImportMulti()) {
        return;
    }
    TokenKind modifier = import->modifier ? import->modifier->modifier : TokenKind::PRIVATE;
    auto [package, orPackage] = ::GetFullPackageNames(*import);
    package = Denoising(package);
    orPackage = Denoising(orPackage);
    if (package.empty() && orPackage.empty()) {
        return;
    }
    std::string dep = (package.size() > orPackage.size()) ? package : orPackage;
    auto realModule = SplitQualifiedName(dep).front();
    if (curModule != realModule && depends.count(realModule) == 0) {
        return;
    }
    std::vector<std::string> realDeps = ResolveRealDeps(dep);
    UpdateDepPkgsEdges(realDeps, modifier, context);
}
// LCOV_EXCL_START
void LSPCompilerInstance::UpdateDepGraph(bool isIncrement, const std::string &prePkgName)
{
    (void)UpdateUpstreamPkgs();
    {
        std::unique_lock<std::shared_mutex> lck(mtx);
        if (pkgNameForPath.empty() && !invocation.globalOptions.packagePaths.empty()) {
            pkgNameForPath = invocation.globalOptions.packagePaths[0];
            dependentPackageMap[pkgNameForPath].isInModule = false;
        }
        if (dependentPackageMap.count(pkgNameForPath)) {
            for (auto &item : dependentPackageMap[pkgNameForPath].importPackages) {
                if (!dependentPackageMap.count(item)) {
                    continue;
                }
                dependentPackageMap[item].downstreamPkgs.erase(pkgNameForPath);
            }
        }

        if (!prePkgName.empty() && prePkgName != pkgNameForPath) {
            dependentPackageMap[pkgNameForPath].downstreamPkgs =
                dependentPackageMap[prePkgName].downstreamPkgs;
            for (const auto &item : dependentPackageMap) {
                if (item.first == pkgNameForPath) {
                    continue;
                }
                if (dependentPackageMap[item.first].importPackages.count(pkgNameForPath)) {
                    dependentPackageMap[pkgNameForPath].downstreamPkgs.insert(item.first);
                }
            }
            if (dependentPackageMap.count(prePkgName)) {
                for (auto &iter : dependentPackageMap[prePkgName].importPackages) {
                    dependentPackageMap[iter].downstreamPkgs.erase(prePkgName);
                }
            }
            dependentPackageMap.erase(prePkgName);
        }

        dependentPackageMap[pkgNameForPath].importPackages = upstreamPkgs;
        dependentPackageMap[pkgNameForPath].inDegree = upstreamPkgs.size();
        if (isIncrement) {
            for (const auto &item : upstreamPkgs) {
                if (!dependentPackageMap.count(item)) {
                    dependentPackageMap[pkgNameForPath].importPackages.erase(item);
                    dependentPackageMap[pkgNameForPath].inDegree =
                        dependentPackageMap[pkgNameForPath].importPackages.size();
                    continue;
                }
                dependentPackageMap[item].downstreamPkgs.insert(pkgNameForPath);
            }
        }
    }
}
// LCOV_EXCL_STOP
void LSPCompilerInstance::UpdateDepGraph(
    const std::unique_ptr<ark::DependencyGraph> &graph, const std::string &fullPkgName)
{
    auto edges = UpdateUpstreamPkgs();
    graph->UpdateDependencies(fullPkgName, upstreamPkgs, edges);
}

void LSPCompilerInstance::PreCompileProcess()
{
    diag.Reset();
    diag.SetSourceManager(&GetSourceManager());

    (void)Parse();
    // parse completion need condition compile
    (void)ConditionCompile();
    AddSourceToMember();
}

void LSPCompilerInstance::CompilePassForComplete(
    const std::unique_ptr<ark::CjoManager> &cjoManager,
    const std::unique_ptr<ark::DependencyGraph> &graph, Position pos, const std::string &name)
{
    (void)name;
    // Faster Completion needs pass: Parse, ConditionCompile and ImportPackage.
    diag.Reset();
    diag.SetSourceManager(&GetSourceManager());
    (void)Parse();
    (void)ConditionCompile();
    if (pkgNameForPath.empty() && !invocation.globalOptions.packagePaths.empty()) {
        UpdateDepGraph(false);
    }
    const auto filePath = pos == INVALID_POSITION ? "" : GetSourceManager().GetSource(pos.fileID).path;
    if (!filePath.empty()) {
        SetActiveFilePath(filePath);
    }
    auto file = GetFileByPath(filePath).get();
    // If the position is not in ImportSpec, do not need to ImportPackage.
    if (file && !ark::InImportSpec(*file, pos)) {
        return;
    }
    ImportCjoToManager(cjoManager, graph);
    (void)ImportPackage();
}

Ptr<File> LSPCompilerInstance::GetFileByPath(const std::string& filePath)
{
    const auto package = GetSourcePackages()[0];
    for (auto &file : package->files) {
        if (file->filePath == filePath) {
            return file;
        }
    }
    return nullptr;
}
// LCOV_EXCL_START
std::unordered_set<std::string> LSPCompilerInstance::GetAllImportedCjo(
    const std::string &pkgName, std::unordered_map<std::string, bool> &isVisited)
{
    std::unordered_set<std::string> res;
    if (isVisited[pkgName]) {
        return res;
    }
    isVisited[pkgName] = true;
    if (!dependentPackageMap.count(pkgName)) {
        return res;
    }
    auto deps = dependentPackageMap[pkgName].importPackages;

    if (deps.empty()) {
        return res;
    }
    for (const auto &dependent : dependentPackageMap[pkgName].importPackages) {
        auto temp = GetAllImportedCjo(dependent, isVisited);
        res.insert(temp.begin(), temp.end());
    }
    res.insert(deps.begin(), deps.end());
    return res;
}

bool LSPCompilerInstance::ToImportPackage(const std::string &curModuleName,
                                          const std::string &cjoPackage)
{
    std::string cjoModuleName = ark::SplitFullPackage(cjoPackage).first;
    if (astDataMap.find(cjoPackage) == astDataMap.end() || astDataMap[cjoPackage].first.empty() ||
        cjoModuleName.empty()) {
        return false;
    }
    if (curModuleName.empty()) {
        return true;
    }
    if (!moduleManger) {
        return false;
    }
    auto &requireMap = IsBuildScriptContext()
        ? moduleManger->requireAllPackagesInBuild : moduleManger->requireAllPackages;
    auto found = requireMap.find(curModuleName);
    if (found != requireMap.end() && found->second.count(cjoModuleName)) {
        return true;
    }
    return false;
}

void LSPCompilerInstance::ImportUsrPackage(const std::string &curModuleName)
{
    std::unordered_map<std::string, bool> isVisited;
    const std::unordered_set<std::string> cjoPackageAll = GetAllImportedCjo(pkgNameForPath, isVisited);
    for (const auto &cjoPackage : cjoPackageAll) {
        if (ToImportPackage(curModuleName, cjoPackage)) {
            importManager->SetPackageCjoCache(cjoPackage, astDataMap[cjoPackage].first);
        }
    }
}
// LCOV_EXCL_STOP
void LSPCompilerInstance::ImportUsrCjo(const std::string &curModuleName,
    std::unordered_set<std::string> &visitedPackages)
{
    if (usrCjoFileCacheMap.count(curModuleName) != 0) {
        UsrCjoCacheMap &cjoCacheMap = usrCjoFileCacheMap[curModuleName];
        for (auto &item : cjoCacheMap) {
            if (visitedPackages.count(item.first) > 0) {
                continue;
            }
            visitedPackages.insert(item.first);
            importManager->SetPackageCjoCache(item.first, *item.second);
        }
    }
}

void LSPCompilerInstance::ImportAllUsrCjo(const std::string &curModuleName)
{
    std::unordered_set<std::string> visitedPackages;
    auto deps = ark::CompilerCangjieProject::GetInstance()->GetOneModuleDeps(curModuleName, IsBuildScriptContext());
    for (auto& module: deps) {
        ImportUsrCjo(module, visitedPackages);
    }
}

void LSPCompilerInstance::ImportCjoToManager(
    const std::unique_ptr<ark::CjoManager> &cjoManager, const std::unique_ptr<ark::DependencyGraph> &graph)
{
    std::string curModuleName = GetCurrentModuleName();

    // Import stdlib cjo, priority is low.
    for (const auto &cjoCache : cjoFileCacheMap) {
        importManager->SetPackageCjoCache(cjoCache.first, cjoCache.second);
    }

    // import cjo for bin dependencies in cjpm.toml
    ImportAllUsrCjo(curModuleName);

    // Import user's source code, priority is high.
    auto allDependencies = graph->FindAllDependencies(pkgNameForPath);
    if (allDependencies.empty() && !pkgNameForPath.empty()) {
        std::unordered_map<std::string, bool> isVisited;
        allDependencies = GetAllImportedCjo(pkgNameForPath, isVisited);
    }
    for (auto &package : allDependencies) {
        auto cjoCache = cjoManager->GetData(package);
        if (!cjoCache) {
            continue;
        }
        importManager->SetPackageCjoCache(
            ark::CompilerCangjieProject::GetInstance()->GetRealPackageName(package), *cjoCache);
    }
}

void LSPCompilerInstance::IndexCjoToManager(
    const std::unique_ptr<ark::CjoManager> &cjoManager, const std::unique_ptr<ark::DependencyGraph> &graph)
{
    (void)cjoManager;
    (void)graph;
    // Import stdlib's cjo, priority is low.
    for (const auto &cjoCache : cjoFileCacheMap) {
        importManager->SetPackageCjoCache(cjoCache.first, cjoCache.second);
    }
    for (const auto &item : usrCjoFileCacheMap) {
        for (const auto &cjoCache : item.second) {
            importManager->SetPackageCjoCache(cjoCache.first, *cjoCache.second);
        }
    }
}

/**
 * @brief The rest of the compilation process is performed, and the astdata data in the cache is updated and the
 * downstream package is marked as stale.
 *
 * @param cjoManager Read cjo cache and update cjo cache and state
 * @param graph
 * @param realPkgName Update target package cjo cache, used in common-specific package
 * @return true
 * @return false
 */
bool LSPCompilerInstance::CompileAfterParse(
    const std::unique_ptr<ark::CjoManager> &cjoManager,
    const std::unique_ptr<ark::DependencyGraph> &graph)
{
    ImportCjoToManager(cjoManager, graph);
    (void)ImportPackage();
    if (!ark::CompilerCangjieProject::GetInstance()->isIdentical) {
        return false;
    }
    ark::ModuleNameConflict conflict;
    if (HasSourceModuleNameConflict(conflict)) {
        Trace::Log("Skip semantic compilation for module with name conflict: ", conflict.moduleName);
        return false;
    }
    if (diag.GetErrorCount() != 0) {
        for (auto package : GetSourcePackages()) {
            for (auto &file : package->files) {
                RecoverIncompleteMacroMembers(*file);
            }
        }
    }
    macroExpandSuccess = MacroExpand();
    (void)Sema();
    (void)ExecuteCompilerApi("DeleteASTLoaders", &ImportManager::DeleteASTLoaders, *this->importManager);
    const auto packages = GetSourcePackages();
    if (packages.empty()) {
        return false;
    }
    if (pkgNameForPath.empty()) {
        return false;
    }
    ark::CjoData cjoData;
    std::vector<uint8_t> data;
    MarkBrokenDecls(*packages[0]);
    (void)ExportAST(false, data, *packages[0]);
    auto oldData = cjoManager->GetData(pkgNameForPath);
    bool changed = cjoManager->CheckChanged(pkgNameForPath, data);
    cjoData.data = data;
    cjoData.status = ark::DataStatus::FRESH;
    cjoManager->SetData(pkgNameForPath, cjoData);
    cjoManager->SetData(ark::CompilerCangjieProject::GetInstance()->GetRealPackageName(pkgNameForPath), cjoData);
    return changed;
}

bool LSPCompilerInstance::HasSourceModuleNameConflict(ark::ModuleNameConflict &conflict)
{
    if (!moduleManger) {
        return false;
    }
    for (const auto &package : GetSourcePackages()) {
        if (!package) {
            continue;
        }
        for (const auto &file : package->files) {
            if (file && moduleManger->GetModuleNameConflict(file->filePath, conflict)) {
                return true;
            }
        }
    }
    return false;
}

// LCOV_EXCL_START
std::vector<std::string> LSPCompilerInstance::GetTopologySort()
{
    auto tempDependentPackageMap = dependentPackageMap;
    std::vector<std::string> result;
    std::queue<std::string> que;
    for (auto &iter : tempDependentPackageMap) {
        if (!iter.second.isInModule) {
            continue;
        }
        if (iter.second.inDegree == 0) {
            que.emplace(iter.first);
        }
    }
    while (!que.empty()) {
        std::string pkgName = que.front();
        result.push_back(pkgName);
        que.pop();
        if (!tempDependentPackageMap.count(pkgName)) {
            continue;
        }
        for (auto &outEdge : tempDependentPackageMap[pkgName].downstreamPkgs) {
            if (tempDependentPackageMap[outEdge].inDegree > 0) {
                tempDependentPackageMap[outEdge].inDegree--;
            }
            if (tempDependentPackageMap[outEdge].inDegree == 0) {
                que.emplace(outEdge);
            }
        }
    }
    return result;
}
// LCOV_EXCL_STOP
void LSPCompilerInstance::SetCjoPathInModules(const std::string &cangjieHome,
                                              const std::string &cangjiePath)
{
    auto invocation = CompilerInvocation();
#ifdef _WIN32
    const std::string separator = ";";
#else
    const std::string separator = ":";
#endif
    if (cangjieHome.empty()) {
        return;
    }
    if (!ark::Options::GetInstance().IsOptionSet("test") && ark::MessageHeaderEndOfLine::GetIsDeveco()) {
        invocation.globalOptions.target.arch = Triple::ArchType::AARCH64;
        invocation.globalOptions.target.os = Triple::OSType::LINUX;
        invocation.globalOptions.target.env = Triple::Environment::OHOS;
    }
    const auto libPathName = invocation.globalOptions.GetCangjieLibTargetPathName();
    if (libPathName.empty()) {
        return;
    }
    auto stdLibraryPath = JoinPath(JoinPath(cangjieHome, "modules"), libPathName);
    cjoPathInModules.emplace_back(stdLibraryPath);

    if (!cangjiePath.empty()) {
        auto tmpVec = SplitString(cangjiePath, separator);
        std::copy(tmpVec.begin(), tmpVec.end(), std::back_inserter(cjoPathInModules));
    }
}

void LSPCompilerInstance::ReadCjoFileOneModule(const std::string &modulePath)
{
    std::string packageName;
    const std::string moduleName = GetDirName(modulePath);
    std::vector<std::string> packages = {};
    for (auto &file : GetAllFilesUnderCurrentPath(modulePath, "cjo")) {
        auto cjoPath = JoinPath(modulePath, file);
        if (!FileExist(cjoPath)) {
            continue;
        }
        std::vector<uint8_t> tmpAST;
        std::string failedReason;
        if (ReadBinaryFileToBuffer(cjoPath, tmpAST, failedReason)) {
            packageName = GetFileNameWithoutExtension(file);
            (void)cjoFileCacheMap.emplace(packageName, tmpAST);
            cjoPathSet.insert(cjoPath);
            packages.emplace_back(packageName);
        }
    }

    cjoLibraryMap[moduleName] = packages;
}

void LSPCompilerInstance::ReadCjoFileOneModuleExternal(const std::string &modulesPath)
{
    std::string packageName;
    for (auto &file : GetAllFilesUnderCurrentPath(modulesPath, "cjo")) {
        auto cjoPath = JoinPath(modulesPath, file);
        if (!FileExist(cjoPath)) {
            continue;
        }
        std::vector<uint8_t> tmpAST;
        std::string failedReason;
        if (ReadBinaryFileToBuffer(cjoPath, tmpAST, failedReason)) {
            packageName = GetFileNameWithoutExtension(file);
            (void)cjoFileCacheMap.emplace(packageName, tmpAST);
            cjoPathSet.insert(cjoPath);
            size_t pos = packageName.find('.');
            std::string moduleName = (pos != std::string::npos) ? packageName.substr(0, pos) : packageName;
            auto it = cjoLibraryMap.find(moduleName);
            if (it != cjoLibraryMap.end()) {
                it->second.push_back(packageName);
            } else {
                cjoLibraryMap[moduleName] = {packageName};
            }
        }
    }
}

void LSPCompilerInstance::InitCacheFileCacheMap()
{
    for (const auto &dirPath : cjoPathInModules) {
        for (auto &modulePath : GetAllDirsUnderCurrentPath(dirPath)) {
            ReadCjoFileOneModule(modulePath);
        }
        ReadCjoFileOneModuleExternal(dirPath);
    }
}

void LSPCompilerInstance::UpdateUsrCjoFileCacheMap(
    std::string &moduleName, std::unordered_map<std::string, std::string> &cjoRequiresMap)
{
    std::string packageName;
    std::string fullPkgName;
    std::string requireCjoPath;
    UsrCjoCacheMap requiresMap = {};
    for (auto &require : cjoRequiresMap) {
        fullPkgName = require.first;
        requireCjoPath = require.second;
        if (!FileExist(requireCjoPath)) {
            continue;
        }
        CjoBytesRef bytesRef;
        auto it = cjoBytesByPath.find(requireCjoPath);
        if (it != cjoBytesByPath.end()) {
            bytesRef = it->second;
        } else {
            std::vector<uint8_t> tmpAST;
            std::string failedReason;
            if (ReadBinaryFileToBuffer(requireCjoPath, tmpAST, failedReason)) {
                bytesRef = std::make_shared<const std::vector<uint8_t>>(std::move(tmpAST));
                cjoBytesByPath.emplace(requireCjoPath, bytesRef);
                cjoPathSet.insert(requireCjoPath);
            } else {
                continue;
            }
        }
        (void)requiresMap.emplace(fullPkgName, bytesRef);
        auto curModuleName = ark::SplitFullPackage(fullPkgName).first;
        packageName = ark::SplitFullPackage(fullPkgName).second;
        cjoLibraryMap[curModuleName].emplace_back(packageName);
    }
    usrCjoFileCacheMap.emplace(moduleName, std::move(requiresMap));
}

void LSPCompilerInstance::MarkBrokenDecls(Package &pkg)
{
    Walker(&pkg, [](Ptr<Node> node) {
        if (In(node->astKind, {ASTKind::PACKAGE, ASTKind::FILE})) {
            return VisitAction::WALK_CHILDREN;
        }
        const auto decl = DynamicCast<Decl *>(node);
        if (!decl) {
            return VisitAction::SKIP_CHILDREN;
        }
        if (ShouldSkipDecl(*decl)) {
            decl->doNotExport = true;
        } else if (decl->IsNominalDecl()) {
            for (auto member : decl->GetMemberDeclPtrs()) {
                if (ShouldSkipDecl(*member)) {
                    member->doNotExport = true;
                }
            }
        }
        return VisitAction::SKIP_CHILDREN;
    }).Walk();
}

bool LSPCompilerInstance::IsBuildScriptContext()
{
    if (!activeFilePath.empty()) {
        return moduleManger && moduleManger->IsBuildScriptFile(activeFilePath);
    }
    const auto packages = GetSourcePackages();
    if (packages.empty() || !packages[0]) {
        return false;
    }
    for (const auto &file : packages[0]->files) {
        if (file && moduleManger && moduleManger->IsBuildScriptFile(file->filePath)) {
            return true;
        }
    }
    return false;
}

std::string LSPCompilerInstance::GetCurrentModuleName()
{
    if (!invocation.globalOptions.moduleName.empty()) {
        return invocation.globalOptions.moduleName;
    }
    if (IsBuildScriptContext()) {
        return moduleManger->GetProjectModuleName();
    }
    return "";
}

std::string LSPCompilerInstance::Denoising(std::string candidate)
{
    return ark::CompilerCangjieProject::GetInstance()->Denoising(candidate);
}

void LSPCompilerInstance::SetBufferCache(const std::unordered_map<std::string, std::string> &buffer)
{
    for (auto& it: buffer) {
        this->bufferCache.insert_or_assign(it.first, it.second);
    }
}

void LSPCompilerInstance::SetBufferCacheForParse(const std::unordered_map<std::string, std::string> &buffer)
{
    std::lock_guard lock(fileStatusLock);
    // mark files which not in buffer as deleted
    for (auto it = fileStatus.begin(); it != fileStatus.end();) {
        if (buffer.find(it->first) == buffer.end()) {
            if (this->bufferCache.find(it->first) != this->bufferCache.end()) {
                this->bufferCache[it->first].state = SrcCodeChangeState::DELETED;
            }
            it = fileStatus.erase(it);
        } else {
            ++it;
        }
    }

    for (auto& it: buffer) {
        if (fileStatus.find(it.first) == fileStatus.end()) {
            fileStatus[it.first] = SrcCodeChangeState::ADDED;
        }

        switch (fileStatus[it.first]) {
            case SrcCodeChangeState::DELETED: {
                // in changeWatchedfiles, buffercache which may update later than fileStatus
                this->bufferCache[it.first].state = SrcCodeChangeState::DELETED;
                fileStatus.erase(it.first);
                break;
            }
            case SrcCodeChangeState::UNCHANGED: {
                this->bufferCache[it.first].state = SrcCodeChangeState::UNCHANGED;
                break;
            }
            case SrcCodeChangeState::ADDED: {
                if (this->bufferCache.find(it.first) != this->bufferCache.end()) {
                    this->bufferCache[it.first] = SrcCodeCacheInfo({SrcCodeChangeState::CHANGED, it.second});
                } else {
                    this->bufferCache[it.first] = SrcCodeCacheInfo({fileStatus[it.first], it.second});
                }
                fileStatus[it.first] = SrcCodeChangeState::UNCHANGED;
                break;
            }
            case SrcCodeChangeState::CHANGED:
            default: {
                this->bufferCache[it.first] = SrcCodeCacheInfo({fileStatus[it.first], it.second});
                fileStatus[it.first] = SrcCodeChangeState::UNCHANGED;
                break;
            }
        }
    }
}

void LSPCompilerInstance::SetActiveFilePath(const std::string &filePath)
{
    activeFilePath = filePath;
}

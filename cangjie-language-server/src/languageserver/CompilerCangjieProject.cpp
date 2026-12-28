// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include "CompilerCangjieProject.h"
#include <algorithm>
#include <atomic>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "CjoManager.h"
#include "capabilities/diagnostic/InternalImportDiag.h"
#include "capabilities/diagnostic/UnusedSymbolDiag.h"
#include "cangjie/Basic/Version.h"
#include "cangjie/Frontend/CompilerInstance.h"
#include "cangjie/Option/Option.h"
#include "cangjie/Utils/FileUtil.h"
#include "common/Utils.h"
#include "common/SyscapCheck.h"
#include "common/multiModule/ModuleManager.h"
#include "index/CjdIndex.h"
#include "index/IndexStorage.h"
#include "logger/Logger.h"
#ifdef __linux__
#include <malloc.h>
#endif
#include <cangjie/Modules/ModulesUtils.h>
#if __APPLE__
#include <malloc/malloc.h>
#endif
using namespace Cangjie;
using namespace Cangjie::AST;
using namespace CONSTANTS;
using namespace std::chrono;
using namespace Cangjie::FileUtil;
using namespace Cangjie::Utils;
using namespace Cangjie::Modules;

namespace {
bool HasSubPackages(const std::string &pkgPath)
{
    for (const auto &dir : GetDirectories(pkgPath)) {
        if (!GetAllFilesUnderCurrentPath(dir.path, CANGJIE_FILE_EXTENSION()).empty()) {
            return true;
        }
    }
    return false;
}

enum class PkgRelation { NONE, CHILD, SAME_MODULE };
PkgRelation GetPkgRelation(const std::string &srcFullPackageName, const std::string &targetFullPackageName)
{
    if (srcFullPackageName.rfind(targetFullPackageName, 0) == 0 ||
        targetFullPackageName.rfind(srcFullPackageName, 0) == 0) {
        return PkgRelation::CHILD;
    }
    auto srcRoot = Utils::SplitQualifiedName(srcFullPackageName).front();
    auto targetRoot = Utils::SplitQualifiedName(targetFullPackageName).front();
    return srcRoot == targetRoot ? PkgRelation::SAME_MODULE : PkgRelation::NONE;
}

void AddModuleCandidate(std::unordered_set<std::string> &modules, const std::string &candidate)
{
    if (candidate.empty()) {
        return;
    }
    auto moduleName = SplitQualifiedName(candidate).front();
    if (!moduleName.empty()) {
        (void)modules.insert(moduleName);
    }
}

std::unordered_set<std::string> GetImportedModules(const ImportSpec &importSpec)
{
    std::unordered_set<std::string> importedModules;
    const auto &importContent = importSpec.content;
    if (!importContent.prefixPaths.empty()) {
        AddModuleCandidate(importedModules, importContent.prefixPaths.front());
    }
    if (importSpec.IsImportMulti()) {
        for (const auto &item : importContent.items) {
            AddModuleCandidate(importedModules, item.identifier);
        }
        return importedModules;
    }
    AddModuleCandidate(importedModules, importContent.identifier.Val());
    return importedModules;
}
} // namespace

namespace ark {
const unsigned int EXTRA_THREAD_COUNT = 3; // main thread and message thread
const unsigned int HARDWARE_CONCURRENCY_COUNT = std::thread::hardware_concurrency();
const unsigned int MAX_THREAD_COUNT = HARDWARE_CONCURRENCY_COUNT > EXTRA_THREAD_COUNT ?
                                      HARDWARE_CONCURRENCY_COUNT - EXTRA_THREAD_COUNT : 1;
const unsigned int PROPER_THREAD_COUNT = MAX_THREAD_COUNT == 1 ? MAX_THREAD_COUNT : (MAX_THREAD_COUNT >> 1);
const int LSP_ERROR_CODE = 503;
const int SCRIPT_DEPENDENCY_IMPORT_ERROR_CODE = 504;
CompilerCangjieProject *CompilerCangjieProject::instance = nullptr;
bool CompilerCangjieProject::useDB = false;
bool CompilerCangjieProject::incrementalOptimize = true;

Modifier GetModifilerByAccessLevel(AccessLevel level)
{
    switch (level) {
        case AccessLevel::PRIVATE: {
            return Modifier::PRIVATE;
        }
        case AccessLevel::INTERNAL: {
            return Modifier::INTERNAL;
        }
        case AccessLevel::PROTECTED: {
            return Modifier::PROTECTED;
        }
        case AccessLevel::PUBLIC: {
            return Modifier::PUBLIC;
        }
        default:
            return Modifier::UNDEFINED;
    }
}

CompilerCangjieProject::CompilerCangjieProject(Callbacks *cb, lsp::IndexDatabase *arkIndexDB) : callback(cb)
{
    if (useDB) {
        auto bgIndexDB = std::make_unique<lsp::BackgroundIndexDB>(*arkIndexDB);
        backgroundIndexDb = std::move(bgIndexDB);
    }
    InitLRU();
}

PkgInfo::PkgInfo(const std::string &pkgPath,
                 const std::string &curModulePath,
                 const std::string &curModuleName,
                 Callbacks *callback,
                 PkgType packageType)
{
    (void)callback;
    std::string moduleSrcPath  = CompilerCangjieProject::GetInstance()->GetModuleSrcPath(curModulePath, pkgPath);
    packagePath = pkgPath;
    if (!curModulePath.empty()) {
        const auto &tempName = GetRealPkgNameFromPath(
            GetPkgNameFromRelativePath(GetRelativePath(moduleSrcPath, pkgPath) | IdenticalFunc));
        modulePath = curModulePath;
        moduleName = curModuleName;
        packageName = tempName == "default" ? moduleName : moduleName + "." + tempName;
    }

    compilerInvocation = std::make_unique<CompilerInvocation>();
    if (compilerInvocation) {
        compilerInvocation->globalOptions.moduleName = moduleName;
        compilerInvocation->globalOptions.compilePackage = true;
        compilerInvocation->globalOptions.packagePaths.push_back(pkgPath);
        compilerInvocation->globalOptions.outputMode = GlobalOptions::OutputMode::STATIC_LIB;
        if (packageType == PkgType::COMMON) {
            compilerInvocation->globalOptions.outputMode = GlobalOptions::OutputMode::CHIR;
        }
        const auto targetPackageName = packageName;
        compilerInvocation->globalOptions.passedWhenKeyValue = CompilerCangjieProject::GetInstance()->
                                                               GetConditionCompile(targetPackageName, moduleName);
        compilerInvocation->globalOptions.passedWhenCfgPaths = CompilerCangjieProject::GetInstance()->
                                                               GetConditionCompilePaths();
        const auto &compatVersion = CompilerCangjieProject::GetInstance()->GetCompatVersion();
        if (!compatVersion.empty()) {
            // --compat-version accepts exactly "major.minor" (see ParseCompatVersion in the compiler).
            const auto compatVersionInfo = ParseVersion(compatVersion, false, false);
            if (compatVersionInfo.isValid) {
                compilerInvocation->globalOptions.SetCompatVersion(compatVersionInfo);
            } else {
                Logger::Instance().LogMessage(MessageType::MSG_WARNING,
                    "Invalid compatVersionOption \"" + compatVersion + "\" from initializationOptions, ignored.");
            }
        }
#ifdef _WIN32
        compilerInvocation->globalOptions.target.os = Cangjie::Triple::OSType::WINDOWS;
#elif __linux__
        compilerInvocation->globalOptions.target.os = Cangjie::Triple::OSType::LINUX;
#elif __APPLE__
        compilerInvocation->globalOptions.target.os = Cangjie::Triple::OSType::DARWIN;
#endif
        compilerInvocation->globalOptions.enableAddCommentToAst = true;
        // 2023/05/22 add macro expand with dynamic link library
        compilerInvocation->globalOptions.enableMacroInLSP = true;
        compilerInvocation->globalOptions.macroLib = CompilerCangjieProject::GetInstance()->GetMacroLibs();
        compilerInvocation->globalOptions.executablePath = CompilerCangjieProject::GetInstance()->GetCjc();
        compilerInvocation->globalOptions.noSubPkg = !HasSubPackages(pkgPath);
        pkgType = packageType;
        if (packageType == PkgType::COMMON) {
            sourceSetName = "common";
        }
        if (packageType == PkgType::SPECIFIC) {
            sourceSetName = CompilerCangjieProject::GetInstance()->GetSourceSetNameByPath(pkgPath);
        }
        // for deveco, default aarch64-linux-ohos
        if (!Options::GetInstance().IsOptionSet("test") && MessageHeaderEndOfLine::GetIsDeveco()) {
            compilerInvocation->globalOptions.target.arch = Triple::ArchType::AARCH64;
            compilerInvocation->globalOptions.target.os = Triple::OSType::LINUX;
            compilerInvocation->globalOptions.target.env = Triple::Environment::OHOS;
        }
    }
}
// LCOV_EXCL_START
void CompilerCangjieProject::ClearCacheForDelete(const std::string &fullPkgName, const std::string &dirPath,
                                                 bool isInModule)
{
    if (isInModule) {
        this->pathToFullPkgName.erase(dirPath);
        this->pkgInfoMap.erase(fullPkgName);
        std::string realPkgName = GetRealPackageName(fullPkgName);
        if (this->realPkgToFullPkgName.find(realPkgName) != this->realPkgToFullPkgName.end()) {
            this->realPkgToFullPkgName[realPkgName].erase(fullPkgName);
            if (this->realPkgToFullPkgName[realPkgName].empty()) {
                this->realPkgToFullPkgName.erase(realPkgName);
            }
        }
        // delete CIMap[pkgName]
        if (pLRUCache->HasCache(fullPkgName)) {
            for (auto &iter : pLRUCache->Get(fullPkgName)->upstreamPkgs) {
                LSPCompilerInstance::dependentPackageMap[iter].downstreamPkgs.erase(fullPkgName);
            }
        }
        this->pLRUCache->EraseCache(fullPkgName);
        this->CIMap.erase(fullPkgName);
    } else {
        this->pkgInfoMapNotInSrc.erase(dirPath);
        // delete CIMapNotInSrc[pkgName]
        if (pLRUCache->HasCache(dirPath)) {
            for (auto &iter : pLRUCache->Get(dirPath)->upstreamPkgs) {
                LSPCompilerInstance::dependentPackageMap[iter].downstreamPkgs.erase(dirPath);
            }
        }
        this->pLRUCache->EraseCache(dirPath);
        this->CIMapNotInSrc.erase(dirPath);
    }
    LSPCompilerInstance::astDataMap.erase(fullPkgName);
    this->packageInstanceCache.erase(dirPath);
}

void CompilerCangjieProject::IncrementForFileDelete(const std::string &fileName)
{
    // fix linux delete file crash
    std::string absName = FileStore::NormalizePath(fileName);
    std::string dirPath = GetDirPath(absName);
    std::string notInSrcCacheKey = GetNotInSrcCacheKey(absName);
    std::string fullPkgName = GetFullPkgName(absName);

    Ptr<Package> package;
    bool isInModule = GetCangjieFileKind(absName).first != CangjieFileKind::IN_PROJECT_NOT_IN_SOURCE;
    if ((isInModule && pkgInfoMap.find(fullPkgName) == pkgInfoMap.end()) ||
        (!isInModule && pkgInfoMapNotInSrc.find(notInSrcCacheKey) == pkgInfoMapNotInSrc.end())) {
        return;
    }
    if (isInModule) {
        pkgInfoMap[fullPkgName]->bufferCache.erase(absName);
        IncrementCompile(absName, "", true);
        fullPkgName = GetFullPkgName(absName);
        if (!pLRUCache->HasCache(fullPkgName)) {
            return;
        }
        package = pLRUCache->Get(fullPkgName)->GetSourcePackages()[0];
    } else {
        pkgInfoMapNotInSrc[notInSrcCacheKey]->bufferCache.erase(absName);
        IncrementCompileForFileNotInSrc(absName, "", true);
        if (!pLRUCache->HasCache(notInSrcCacheKey)) {
            return;
        }
        package = pLRUCache->Get(notInSrcCacheKey)->GetSourcePackages()[0];
    }
    if (package == nullptr) {
        return;
    }
    {
        std::unique_lock<std::recursive_mutex> lock(fileCacheMtx);
        fileCache.erase(fileName);
    }
    if (package->files.empty()) {
        ClearCacheForDelete(fullPkgName, isInModule ? dirPath : notInSrcCacheKey, isInModule);
        if (isInModule) {
            RefreshParentPackageAfterDelete(dirPath);
        }
    }
}

void CompilerCangjieProject::RefreshParentPackageAfterDelete(const std::string &deletedPackagePath)
{
    const auto parentPath = Normalize(GetDirPath(deletedPackagePath));
    const auto parent = pathToFullPkgName.find(parentPath);
    if (parent == pathToFullPkgName.end()) {
        return;
    }
    const auto parentPkgName = parent->second;
    const auto pkg = pkgInfoMap.find(parentPkgName);
    if (pkg == pkgInfoMap.end()) {
        return;
    }
    auto &pkgInfo = *pkg->second;
    const bool noSubPkg = !HasSubPackages(parentPath);
    if (pkgInfo.compilerInvocation->globalOptions.noSubPkg == noSubPkg) {
        return;
    }

    // Keep future compilations consistent without invalidating the parent's semantic/CJO cache.
    pkgInfo.compilerInvocation->globalOptions.noSubPkg = noSubPkg;
    if (!pLRUCache->HasCache(parentPkgName) || cjoManager->GetStatus(parentPkgName) != DataStatus::FRESH) {
        return;
    }
    auto &ci = pLRUCache->Get(parentPkgName);
    if (!ci || !ci->importManager) {
        return;
    }
    const auto packages = ci->GetSourcePackages();
    if (packages.empty() || !packages.front()) {
        return;
    }

    std::vector<std::string> files;
    {
        std::lock_guard<std::mutex> lock(pkgInfo.pkgInfoMutex);
        for (const auto &file : pkgInfo.bufferCache) {
            // Do not publish positions from a stale AST or files removed by a directory deletion.
            if (!FileExist(file.first) || callback->NeedReParser(file.first)) {
                return;
            }
            files.push_back(file.first);
        }
    }
    if (files.empty()) {
        return;
    }

    InternalImportDiag::Refresh(*packages.front(), *ci->importManager, ci->diag, *callback, noSubPkg);
    for (const auto &file : files) {
        EmitDiagsOfFile(file);
    }
}

std::string CompilerCangjieProject::GetFullPkgName(const std::string &filePath) const
{
    std::string normalizePath = Normalize(filePath);
    std::string dirPath = GetDirPath(normalizePath);
    if (pathToFullPkgName.find(dirPath) == pathToFullPkgName.end()) {
        return GetRealPkgNameFromPath(dirPath);
    }
    return pathToFullPkgName.at(dirPath);
}
// LCOV_EXCL_STOP
std::string CompilerCangjieProject::GetFullPkgByDir(const std::string &dirPath) const
{
    std::string normalizePath = Normalize(dirPath);
    if (pathToFullPkgName.find(normalizePath) != pathToFullPkgName.end()) {
        return pathToFullPkgName.at(normalizePath);
    }
    auto IsInModules = [this](const std::string &path) {
        if (!moduleManager) {
            return false;
        }
        for (const auto &moduleInfo : moduleManager->moduleInfoMap) {
            if (path.length() >= moduleInfo.first.length()
                && path.substr(0, moduleInfo.first.length()) == moduleInfo.first) {
                return true;
            }
        }
        return false;
    };
    std::string dirName = FileUtil::GetDirName(dirPath);
    std::string parentPath = Normalize(FileUtil::GetDirPath(dirPath));
    while (IsInModules(parentPath)) {
        if (pathToFullPkgName.find(parentPath) != pathToFullPkgName.end()) {
            std::stringstream ss;
            ss << pathToFullPkgName.at(parentPath) << CONSTANTS::DOT() << dirName;
            return ss.str();
        }
        dirName = FileUtil::GetDirName(parentPath).append(CONSTANTS::DOT()).append(dirName);
        parentPath = Normalize(FileUtil::GetDirPath(parentPath));
    }
    return "";
}

std::string CompilerCangjieProject::GetNotInSrcCacheKey(const std::string &filePath) const
{
    std::string normalizedFilePath = Normalize(filePath);
    if (IsBuildScriptFile(normalizedFilePath)) {
        return normalizedFilePath;
    }
    return Normalize(GetDirPath(normalizedFilePath));
}

std::string CompilerCangjieProject::GetCacheKeyForFile(const std::string &filePath) const
{
    if (!moduleManager) {
        return GetFullPkgName(filePath);
    }
    if (GetCangjieFileKind(filePath).first == CangjieFileKind::IN_PROJECT_NOT_IN_SOURCE) {
        return GetNotInSrcCacheKey(filePath);
    }
    return GetFullPkgName(filePath);
}

PkgInfo *CompilerCangjieProject::EnsureNotInSrcPkgInfo(const std::string &filePath)
{
    std::string cacheKey = GetNotInSrcCacheKey(filePath);
    if (pkgInfoMapNotInSrc.find(cacheKey) == pkgInfoMapNotInSrc.end()) {
        pkgInfoMapNotInSrc[cacheKey] = std::make_unique<PkgInfo>(cacheKey, "", "", callback);
    }
    return pkgInfoMapNotInSrc[cacheKey].get();
}

void CompilerCangjieProject::IncrementCompile(const std::string &filePath, const std::string &contents, bool isDelete)
{
    // Create new compiler instance and set some required options.
    Trace::Log("Start incremental compilation for package: ", filePath);
    auto fullPkgName = GetFullPkgName(filePath);
    // Remove diagnostics for the current package
    ClearDiagnosticsForPkg(*pkgInfoMap[fullPkgName]);
    // Construct a compiler instance for compilation.
    auto &invocation = pkgInfoMap[fullPkgName]->compilerInvocation;
    auto ci = std::make_unique<LSPCompilerInstance>(callback, *invocation, GetDiagnosticEngine(),
        fullPkgName, moduleManager);
    ci->cangjieHome = modulesHome;
    ci->loadSrcFilesFromCache = true;

    HandleUpstreamSourceSet(fullPkgName, ci);
    UpdateBufferCache(fullPkgName, filePath, contents, isDelete);

    if (!UpdateDependencies(fullPkgName, ci)) {
        return;
    }

    auto cycles = graph->FindCycles();
    if (!cycles.second) {
        auto upPackages = graph->FindAllDependencies(fullPkgName);
        auto recompileTasks = cjoManager->CheckStatus(upPackages);
        SubmitTasksToPool(recompileTasks);
    }

    CompileAndCheckDownstream(fullPkgName, ci);
    PostCompileProcess(fullPkgName, filePath, ci, cycles, isDelete);

    auto evictedKey = pLRUCache->Set(fullPkgName, ci);
    EraseOtherCache(evictedKey);
    Trace::Log("Finish incremental compilation for package: ", fullPkgName);
}

void CompilerCangjieProject::HandleUpstreamSourceSet(const std::string &fullPkgName,
                                                     const std::unique_ptr<LSPCompilerInstance> &ci)
{
    ci->upstreamSourceSetName = GetUpStreamSourceSetName(fullPkgName);
    if (!ci->upstreamSourceSetName.empty()) {
        std::string realPkgName = GetRealPackageName(fullPkgName);
        std::string upstreamSourcePkg = ci->upstreamSourceSetName + "-" + realPkgName;
        auto cjoData = cjoManager->GetData(upstreamSourcePkg);
        if (!cjoData) {
            Trace::Log("can not find upstream source-set cache, failed execuate task", fullPkgName);
            ci->invocation.globalOptions.commonPartCjos.clear();
        } else {
            ci->invocation.globalOptions.commonPartCjos.clear();
            ci->invocation.globalOptions.commonPartCjos.push_back(realPkgName);
            ci->importManager->SetPackageCjoCache(realPkgName, *cjoData);
        }
    } else {
        ci->invocation.globalOptions.commonPartCjos.clear();
    }
}

void CompilerCangjieProject::UpdateBufferCache(const std::string &fullPkgName, const std::string &filePath,
                                               const std::string &contents, bool isDelete)
{
    if (!isDelete && !Cangjie::FileUtil::HasExtension(filePath, CANGJIE_MACRO_FILE_EXTENSION())) {
        if (filePath.find(pkgInfoMap[fullPkgName]->modulePath) != std::string::npos) {
            std::lock_guard<std::mutex> lock(pkgInfoMap[fullPkgName]->pkgInfoMutex);
            pkgInfoMap[fullPkgName]->bufferCache[filePath] = contents;
        }
    }
}

void CompilerCangjieProject::ClearDiagnosticsForPkg(const PkgInfo &pkgInfo)
{
    for (const auto &file : pkgInfo.bufferCache) {
        callback->RemoveDiagOfCurFile(file.first);
        if (isSingleFileMode) {
            // Single-file compilation skips BuildIndex, so invalidate unused analysis with its diagnostics.
            (void)unusedSymbolsAnalyzedFileSet.erase(FileStore::NormalizePath(file.first));
        }
    }
    if (FileUtil::GetFileExtension(pkgInfo.packagePath) == CANGJIE_FILE_EXTENSION()) {
        return;
    }
    auto macroFiles = GetAllFilesUnderCurrentPath(
        pkgInfo.packagePath, CANGJIE_MACRO_FILE_EXTENSION(), false);
    for (const auto &file : macroFiles) {
        callback->RemoveDiagOfCurFile(FileStore::NormalizePath(JoinPath(pkgInfo.packagePath, file)));
    }
}

void CompilerCangjieProject::CompileAndCheckDownstream(const std::string &fullPkgName,
                                                       const std::unique_ptr<LSPCompilerInstance> &ci)
{
    bool changed = ci->CompileAfterParse(cjoManager, graph);
    // Updates the status of the downstream package cjo cache.
    if (changed) {
        cjoManager->UpdateDownstreamPackages(fullPkgName, graph);
    }
}

void CompilerCangjieProject::PostCompileProcess(const std::string &fullPkgName, const std::string &filePath,
                                                const std::unique_ptr<LSPCompilerInstance> &ci,
                                                const std::pair<std::vector<std::vector<std::string>>, bool> &cycles,
                                                bool isDelete)
{
    auto ret = InitCache(ci, fullPkgName, true);
    if (!ret) {
        Trace::Elog("InitCache Failed");
    }

    ReportCombinedCycles();
    if (cycles.second) {
        ReportCircularDeps(cycles.first);
    }

    if (!isDelete) {
        ValidateScriptDependencyImports(ci, filePath);
        EmitDiagsOfFile(filePath);
    }

    if (isDelete) {
        callback->RemoveDocByFile(filePath);
    }

    // 4. build symbol index
    if (CompilerCangjieProject::GetInstance() && CompilerCangjieProject::GetInstance()->GetBgIndexDB()) {
        CompilerCangjieProject::GetInstance()->GetBgIndexDB()->DeleteFiles({filePath});
    }
    BuildIndex(ci);
}

void CompilerCangjieProject::RemoveOldRealPkgMapping(const std::string &oldRealPkgName, const std::string &fullPkgName)
{
    if (this->realPkgToFullPkgName.find(oldRealPkgName) != this->realPkgToFullPkgName.end()) {
        this->realPkgToFullPkgName[oldRealPkgName].erase(fullPkgName);
        if (this->realPkgToFullPkgName[oldRealPkgName].empty()) {
            this->realPkgToFullPkgName.erase(oldRealPkgName);
        }
    }
}

void CompilerCangjieProject::UpdatePkgInfoMapping(
    std::string &fullPkgName, const std::string &pkgName,
    const std::unique_ptr<LSPCompilerInstance> &ci, bool &redefined)
{
    if (pkgInfoMap[fullPkgName]->isSourceDir && pkgName != GetRealPackageName(fullPkgName)) {
        std::string newFullPkgName = pkgName;
        if (pkgInfoMap[fullPkgName]->pkgType != PkgType::NORMAL && !pkgInfoMap[fullPkgName]->sourceSetName.empty()) {
            newFullPkgName = pkgInfoMap[fullPkgName]->sourceSetName + "-" + pkgName;
        }
        if (pkgInfoMap.find(newFullPkgName) != pkgInfoMap.end()) {
            redefined = true;
        } else {
            pathToFullPkgName[pkgInfoMap[fullPkgName]->packagePath] = newFullPkgName;
            std::string realPkgName = GetRealPackageName(newFullPkgName);
            realPkgToFullPkgName[realPkgName].insert(newFullPkgName);
            pkgInfoMap[fullPkgName]->packageName = SplitFullPackage(pkgName).second;
            EraseOtherCache(fullPkgName);
            pkgInfoMap[newFullPkgName] = std::move(pkgInfoMap[fullPkgName]);
            pkgInfoMap.erase(fullPkgName);
            std::string oldRealPkgName = GetRealPackageName(fullPkgName);
            RemoveOldRealPkgMapping(oldRealPkgName, fullPkgName);
            pLRUCache->EraseCache(fullPkgName);
            CIMap.erase(fullPkgName);
            LSPCompilerInstance::astDataMap.erase(fullPkgName);
            ci->pkgNameForPath = newFullPkgName;
            fullPkgName = newFullPkgName;
        }
    }
}

bool CompilerCangjieProject::UpdateDependencies(
    std::string &fullPkgName, const std::unique_ptr<LSPCompilerInstance> &ci)
{
    {
        std::lock_guard<std::mutex> lock(pkgInfoMap[fullPkgName]->pkgInfoMutex);
        ci->SetBufferCache(pkgInfoMap[fullPkgName]->bufferCache);
    }
    ci->PreCompileProcess();
    auto packages = ci->GetSourcePackages();
    if (packages.empty() || !packages[0]) {
        return false;
    }
    std::string pkgName;
    // Files is empty when you delete all files in package.
    if (packages[0]->files.empty()) {
        pkgName = GetRealPackageName(fullPkgName);
    } else {
        pkgName = moduleManager->GetExpectedPkgName(*packages[0]->files[0]);
    }
    bool redefined = false;
    {
        std::lock_guard<std::mutex> lock(pkgInfoMap[fullPkgName]->pkgInfoMutex);
        UpdatePkgInfoMapping(fullPkgName, pkgName, ci, redefined);
    }
    ci->UpdateDepGraph(graph, fullPkgName);
    if (!ci->GetSourcePackages()[0]->files.empty()) {
        if (ci->GetSourcePackages()[0]->files[0]->package) {
            auto mod = GetPackageSpecMod(ci->GetSourcePackages()[0]->files[0]->package.get());
            (void)pkgToModMap.insert_or_assign(fullPkgName, mod);
        }
    } else {
        (void)pkgToModMap.insert_or_assign(fullPkgName, ark::Modifier::UNDEFINED);
    }
    if (!redefined) {
        for (const auto &file : packages[0]->files) {
            CheckPackageNameByAbsName(*file, fullPkgName, ci);
        }
    } else {
        for (const auto &file : packages[0]->files) {
            ReportModuleNameConflict(*file);
        }
    }
    return true;
}

void CompilerCangjieProject::SubmitTasksToPool(const std::unordered_set<std::string> &tasks)
{
    if (tasks.empty()) {
        return;
    }
    auto allTasks{tasks};
    std::unordered_set<std::string> outsideTasks{};
    std::unordered_map<std::string, std::unordered_set<uint64_t>> dependencies;
    for (auto &package : tasks) {
        auto allDependencies = graph->FindAllDependencies(package);
        for (const auto &it : cjoManager->CheckStatus(allDependencies)) {
            if (tasks.find(it) == tasks.end()) {
                outsideTasks.insert(it);
            }
            dependencies[package].emplace(GenTaskId(it));
        }
    }
    for (auto &package: outsideTasks) {
        auto allDependencies = graph->FindAllDependencies(package);
        for (const auto &it : cjoManager->CheckStatus(allDependencies)) {
            dependencies[package].emplace(GenTaskId(it));
        }
    }
    allTasks.insert(outsideTasks.begin(), outsideTasks.end());

    auto sortedTasks = graph->PartialTopologicalSort(allTasks, true);
    for (auto &package: sortedTasks) {
        auto taskId = GenTaskId(package);
        auto task = [this, taskId, package]() {
            Trace::Log("start execute task", package);
            if (cjoManager->GetStatus(package) !=  DataStatus::STALE) {
                Trace::Log("Do not need to recompile package", package);
                cjoManager->UpdateStatus({package}, DataStatus::FRESH);
                thrdPool->TaskCompleted(taskId);
                Trace::Log("finish execute task", package);
                return;
            }
            ClearDiagnosticsForPkg(*pkgInfoMap[package]);
            auto &invocation = pkgInfoMap[package]->compilerInvocation;
            auto ci = std::make_unique<LSPCompilerInstance>(callback, *invocation, GetDiagnosticEngine(),
                package, moduleManager);
            ci->cangjieHome = modulesHome;
            ci->loadSrcFilesFromCache = true;
            ci->SetBufferCache(pkgInfoMap[package]->bufferCache);
            ci->upstreamSourceSetName = GetUpStreamSourceSetName(package);
            if (!ci->upstreamSourceSetName.empty()) {
                std::string realPkgName = GetRealPackageName(package);
                std::string upstreamSourcePkg = ci->upstreamSourceSetName + "-" + realPkgName;
                auto cjoData = cjoManager->GetData(upstreamSourcePkg);
                if (!cjoData) {
                    Trace::Log("can not find upstream source-set cache, failed execuate task", package);
                    ci->invocation.globalOptions.commonPartCjos.clear();
                } else {
                    ci->invocation.globalOptions.commonPartCjos.clear();
                    ci->invocation.globalOptions.commonPartCjos.push_back(realPkgName);
                    ci->importManager->SetPackageCjoCache(realPkgName, *cjoData);
                }
            } else {
                ci->invocation.globalOptions.commonPartCjos.clear();
            }
            ci->PreCompileProcess();
            bool changed = ci->CompileAfterParse(cjoManager, graph);
            if (changed) {
                Trace::Log("cjo has changed, need to update down stream packages status", package);
                cjoManager->UpdateDownstreamPackages(package, graph);
            }
            this->BuildIndex(ci);
            if (pLRUCache->HasCache(package)) {
                auto ret = InitCache(ci, package);
                if (!ret) {
                    Trace::Elog("InitCache Failed");
                }
            }
            pLRUCache->SetIfExists(package, ci);
            thrdPool->TaskCompleted(taskId);
            Trace::Log("finish execute task", package);
        };
        thrdPool->AddTask(taskId, dependencies[package], task);
    }
    thrdPool->WaitUntilAllTasksComplete();
}
// LCOV_EXCL_START
void CompilerCangjieProject::IncrementOnePkgCompile(const std::string &filePath, const std::string &contents)
{
    std::string fullPkgName = GetFullPkgName(filePath);
    std::string notInSrcCacheKey = GetNotInSrcCacheKey(filePath);
    if (pkgInfoMap.find(fullPkgName) == pkgInfoMap.end()) {
        if (pkgInfoMapNotInSrc.find(notInSrcCacheKey) == pkgInfoMapNotInSrc.end()) {
            return;
        }
        if (!Cangjie::FileUtil::HasExtension(filePath, CANGJIE_MACRO_FILE_EXTENSION())) {
            std::lock_guard<std::mutex> lock(pkgInfoMapNotInSrc[notInSrcCacheKey]->pkgInfoMutex);
            pkgInfoMapNotInSrc[notInSrcCacheKey]->bufferCache[filePath] = contents;
        }
        IncrementTempPkgCompileNotInSrc(notInSrcCacheKey);
        return;
    }
    if (!Cangjie::FileUtil::HasExtension(filePath, CANGJIE_MACRO_FILE_EXTENSION())) {
        std::lock_guard<std::mutex> lock(pkgInfoMap[fullPkgName]->pkgInfoMutex);
        pkgInfoMap[fullPkgName]->bufferCache[filePath] = contents;
    }
    IncrementCompile(filePath, contents);
}

void CompilerCangjieProject::IncrementTempPkgCompile(const std::string &basicString)
{
    std::string fullPkgName = basicString;
    if (pkgInfoMap.find(basicString) == pkgInfoMap.end()) {
        return;
    }
    ClearDiagnosticsForPkg(*pkgInfoMap[fullPkgName]);
    auto newCI = std::make_unique<LSPCompilerInstance>(callback, *pkgInfoMap[fullPkgName]->compilerInvocation,
        GetDiagnosticEngine(), fullPkgName, moduleManager);
    if (newCI == nullptr) {
        return;
    }
    newCI->cangjieHome = modulesHome;
    // update cache and read code from cache
    newCI->loadSrcFilesFromCache = true;
    newCI->upstreamSourceSetName = GetUpStreamSourceSetName(fullPkgName);
    if (!newCI->upstreamSourceSetName.empty()) {
        std::string realPkgName = GetRealPackageName(fullPkgName);
        std::string upstreamSourcePkg = newCI->upstreamSourceSetName + "-" + realPkgName;
        auto cjoData = cjoManager->GetData(upstreamSourcePkg);
        if (!cjoData) {
            Trace::Log("can not find upstream source-set cache, failed execuate task", fullPkgName);
            newCI->invocation.globalOptions.commonPartCjos.clear();
        } else {
            newCI->invocation.globalOptions.commonPartCjos.clear();
            newCI->invocation.globalOptions.commonPartCjos.push_back(realPkgName);
            newCI->importManager->SetPackageCjoCache(realPkgName, *cjoData);
        }
    } else {
        newCI->invocation.globalOptions.commonPartCjos.clear();
    }
    if (!UpdateDependencies(fullPkgName, newCI)) {
        return;
    }
    newCI->CompileAfterParse(cjoManager, graph);
    BuildIndex(newCI);
    InitCache(newCI, fullPkgName);
    auto evictedKey = pLRUCache->Set(fullPkgName, newCI);
    EraseOtherCache(evictedKey);
}

void CompilerCangjieProject::IncrementTempPkgCompileNotInSrc(const std::string &fullPkgName)
{
    std::string cacheKey = fullPkgName;
    if (pkgInfoMapNotInSrc.find(cacheKey) == pkgInfoMapNotInSrc.end()) {
        return;
    }
    ClearDiagnosticsForPkg(*pkgInfoMapNotInSrc[cacheKey]);
    auto newCI = std::make_unique<LSPCompilerInstance>(callback, *pkgInfoMapNotInSrc[cacheKey]->compilerInvocation,
        GetDiagnosticEngine(), "", moduleManager);
    newCI->cangjieHome = modulesHome;
    newCI->loadSrcFilesFromCache = true;
    newCI->SetActiveFilePath("");

    if (!ParseAndUpdateNotInSrcDep(cacheKey, newCI)) {
        return;
    }
    newCI->CompileAfterParse(cjoManager, graph);
    for (const auto &package : newCI->GetSourcePackages()) {
        if (!package) {
            continue;
        }
        for (const auto &file : package->files) {
            if (file) {
                ValidateScriptDependencyImports(newCI, file->filePath);
            }
        }
    }
    BuildIndex(newCI);
    InitCache(newCI, fullPkgName, false);
    auto evictedKey = pLRUCache->Set(fullPkgName, newCI);
    EraseOtherCache(evictedKey);
}

void CompilerCangjieProject::IncrementCompileForFileNotInSrc(const std::string &filePath, const std::string &contents,
                                                             bool isDelete)
{
    std::string cacheKey = GetNotInSrcCacheKey(filePath);
    if (pkgInfoMapNotInSrc.find(cacheKey) == pkgInfoMapNotInSrc.end()) {
        return;
    }
    ClearDiagnosticsForPkg(*pkgInfoMapNotInSrc[cacheKey]);
    auto newCI = std::make_unique<LSPCompilerInstance>(callback, *pkgInfoMapNotInSrc[cacheKey]->compilerInvocation,
                                                       GetDiagnosticEngine(), "", moduleManager);
    newCI->cangjieHome = modulesHome;
    newCI->SetActiveFilePath(filePath);
    // update cache and read code from cache
    newCI->loadSrcFilesFromCache = true;
    if (!isDelete && !Cangjie::FileUtil::HasExtension(filePath, CANGJIE_MACRO_FILE_EXTENSION())) {
        pkgInfoMapNotInSrc[cacheKey]->bufferCache[filePath] = contents;
    }
    if (!ParseAndUpdateNotInSrcDep(cacheKey, newCI)) {
        return;
    }
    newCI->CompileAfterParse(cjoManager, graph);
    ValidateScriptDependencyImports(newCI, filePath);
    BuildIndex(newCI);
    InitCache(newCI, cacheKey, false);
    auto evictedKey = pLRUCache->Set(cacheKey, newCI);
    EraseOtherCache(evictedKey);
}

bool CompilerCangjieProject::ParseAndUpdateNotInSrcDep(const std::string &dirPath,
                                                       const std::unique_ptr <LSPCompilerInstance> &newCI)
{
    {
        std::lock_guard<std::mutex> lock(pkgInfoMapNotInSrc[dirPath]->pkgInfoMutex);
        newCI->SetBufferCache(pkgInfoMapNotInSrc[dirPath]->bufferCache);
    }
    newCI->PreCompileProcess();
    newCI->UpdateDepGraph(false);
    auto packages = newCI->GetSourcePackages();
    if (packages.empty() || !packages[0]) {
        return false;
    }
    std::string expectedPkgName = packages[0]->fullPackageName;
    for (const auto &file : packages[0]->files) {
        auto userWrittenPackage = file->package == nullptr ? DEFAULT_PACKAGE_NAME : file->curPackage->fullPackageName;
        if (userWrittenPackage != expectedPkgName) {
            auto errPos = getPackageNameErrPos(*file);
            newCI->diag.DiagnoseRefactor(DiagKindRefactor::package_name_not_identical_lsp, errPos,
                expectedPkgName);
        }
    }
    return true;
}

void CompilerCangjieProject::GetIncDegree(const std::string &pkgName,
                                          std::unordered_map<std::string, size_t> &inDegreeMap,
                                          std::unordered_map<std::string, bool> &isVisited)
{
    if (!LSPCompilerInstance::dependentPackageMap.count(pkgName)) {
        return;
    }
    for (auto &dep : LSPCompilerInstance::dependentPackageMap[pkgName].downstreamPkgs) {
        inDegreeMap[dep]++;
        auto iter = isVisited.find(dep);
        if (iter == isVisited.end() || !isVisited[dep]) {
            isVisited[dep] = true;
            GetIncDegree(dep, inDegreeMap, isVisited);
        }
    }
}

std::vector<std::string> CompilerCangjieProject::GetIncTopologySort(const std::string &pkgName)
{
    std::unordered_map<std::string, size_t> inDegreeMap;
    std::unordered_map<std::string, bool> isVisited;
    GetIncDegree(pkgName, inDegreeMap, isVisited);
    std::queue<std::string> que;
    std::vector<std::string> sortResult;
    que.emplace(pkgName);
    while (!que.empty()) {
        std::string tmpName = que.front();
        sortResult.push_back(tmpName);
        que.pop();
        if (!LSPCompilerInstance::dependentPackageMap.count(tmpName)) {
            continue;
        }
        for (auto &outEdge : LSPCompilerInstance::dependentPackageMap[tmpName].downstreamPkgs) {
            inDegreeMap[outEdge]--;
            if (inDegreeMap[outEdge] == 0) {
                que.emplace(outEdge);
            }
        }
    }
    return sortResult;
}
// LCOV_EXCL_STOP
void CompilerCangjieProject::CompilerOneFile(
    const std::string &file, const std::string &contents, Position pos, const std::string &name)
{
    (void)pos;
    (void)name;
    std::string absName = Normalize(file);
    Trace::Log("Start analyzing the file: ", absName);

    std::string dirPath = GetDirPath(absName);
    auto [fileKind, modulePath] = GetCangjieFileKind(absName);

    if (fileKind == CangjieFileKind::IN_PROJECT_NOT_IN_SOURCE) {
        HandleFileNotInSource(absName, contents);
    } else if (fileKind == CangjieFileKind::IN_NEW_PACKAGE) {
        HandleNewPackage(absName, contents, dirPath, modulePath);
    } else {
        // in old package in src
        IncrementCompile(absName, contents);
    }
    Trace::Log("Finish analyzing the file: ", absName);
}

void CompilerCangjieProject::HandleFileNotInSource(const std::string &absName, const std::string &contents)
{
    std::string cacheKey = GetNotInSrcCacheKey(absName);
    auto *pkgInfo = EnsureNotInSrcPkgInfo(absName);
    if (!Cangjie::FileUtil::HasExtension(absName, CANGJIE_MACRO_FILE_EXTENSION())) {
        std::lock_guard<std::mutex> lock(pkgInfo->pkgInfoMutex);
        pkgInfo->bufferCache[absName] = contents;
    }
    IncrementOnePkgCompile(absName, contents);
    if (CIMapNotInSrc.find(cacheKey) == CIMapNotInSrc.end()) {
        CIMapNotInSrc[cacheKey] = nullptr;
    }
}

void CompilerCangjieProject::HandleNewPackage(const std::string &absName, const std::string &contents,
                                              const std::string &dirPath, const std::string &modulePath)
{
    auto [fullPkgName, pkgType, isDefaultPkg] = DeterminePkgNameAndType(modulePath, dirPath, absName);
    auto moduleInfo = moduleManager->moduleInfoMap[modulePath];
    pkgInfoMap[fullPkgName] =
        std::make_unique<PkgInfo>(dirPath, moduleInfo.modulePath, moduleInfo.moduleName, callback, pkgType);

    UpdateRelatedPackageStatus(fullPkgName);
    InitPkgInfoBuffer(fullPkgName, absName, contents, isDefaultPkg);
    UpdatePkgMaps(fullPkgName, dirPath);
    IncrementCompile(absName, contents);
}

CompilerCangjieProject::NewPackageInfo CompilerCangjieProject::DeterminePkgNameAndType(
    const std::string &modulePath, const std::string &dirPath, const std::string &absName)
{
    auto moduleInfo = moduleManager->moduleInfoMap[modulePath];
    std::string moduleName = moduleInfo.moduleName;
    std::string sourcePath = GetModuleSrcPath(moduleInfo.modulePath, dirPath);
    auto relativePath = GetRelativePath(sourcePath, dirPath);
    std::string pkgName = GetRealPkgNameFromPath(GetPkgNameFromRelativePath(relativePath | IdenticalFunc));

    std::string fullPkgName;
    if (pkgName == "default" && (!relativePath.has_value() || relativePath.value().empty())) {
        fullPkgName = moduleName;
    } else {
        fullPkgName = moduleName + "." + pkgName;
    }

    ProcessInvalidPackage(fullPkgName, sourcePath);

    PkgType pkgType = PkgType::NORMAL;
    if (moduleInfo.isCommonSpecificModule) {
        std::string normalizedAbsName = FileStore::NormalizePath(absName);
        std::string sourceSetName = GetSourceSetNameByPath(normalizedAbsName);
        if (!sourceSetName.empty()) {
            fullPkgName = sourceSetName + "-" + fullPkgName;
            pkgType = GetPkgType(moduleInfo.modulePath, normalizedAbsName);
        }
    }
    return {fullPkgName, pkgType, pkgName == DEFAULT_PACKAGE_NAME};
}

void CompilerCangjieProject::UpdateRelatedPackageStatus(const std::string &fullPkgName)
{
    std::string upstreamSourceSet = GetUpStreamSourceSetName(fullPkgName);
    std::string upstreamFullPkgName = upstreamSourceSet + "-" + GetRealPackageName(fullPkgName);
    if (pkgInfoMap.find(upstreamFullPkgName) != pkgInfoMap.end()) {
        pkgInfoMap[upstreamFullPkgName]->compilerInvocation->globalOptions.outputMode =
            Cangjie::GlobalOptions::OutputMode::CHIR;
        cjoManager->UpdateStatus({upstreamFullPkgName}, DataStatus::STALE);
    }

    auto found = fullPkgName.find_last_of(DOT());
    if (found != std::string::npos) {
        auto subPkgName = fullPkgName.substr(0, found);
        if (pkgInfoMap.find(subPkgName) != pkgInfoMap.end() &&
            pkgInfoMap[subPkgName]->compilerInvocation->globalOptions.noSubPkg) {
            pkgInfoMap[subPkgName]->compilerInvocation->globalOptions.noSubPkg = false;
            cjoManager->UpdateStatus({subPkgName}, DataStatus::STALE);
        }
    }
}

void CompilerCangjieProject::InitPkgInfoBuffer(const std::string &fullPkgName, const std::string &absName,
                                               const std::string &contents, bool isDefaultPkg)
{
    if (!Cangjie::FileUtil::HasExtension(absName, CANGJIE_MACRO_FILE_EXTENSION())) {
        pkgInfoMap[fullPkgName]->bufferCache[absName] = contents;
    }
    if (isDefaultPkg) {
        pkgInfoMap[fullPkgName]->isSourceDir = true;
    }
}

void CompilerCangjieProject::UpdatePkgMaps(const std::string &fullPkgName, const std::string &dirPath)
{
    pathToFullPkgName[dirPath] = fullPkgName;
    std::string realPkgName = GetRealPackageName(fullPkgName);
    realPkgToFullPkgName[realPkgName].insert(fullPkgName);
    CIMap.insert_or_assign(fullPkgName, nullptr);
}

void CompilerCangjieProject::ProcessInvalidPackage(const std::string &fullPkgName, const std::string &sourcePath)
{
    bool invalid = pkgInfoMap.find(fullPkgName) != pkgInfoMap.end() && pkgInfoMap[fullPkgName]->isSourceDir &&
                   pLRUCache->HasCache(fullPkgName) && pLRUCache->Get(fullPkgName) != nullptr;
    if (!invalid) {
        return;
    }

    std::string defaultPkgName = DEFAULT_PACKAGE_NAME;
    std::string newFullPkgName = defaultPkgName;
    if (pkgInfoMap[fullPkgName]->pkgType != PkgType::NORMAL &&
        !pkgInfoMap[fullPkgName]->sourceSetName.empty()) {
        newFullPkgName = pkgInfoMap[fullPkgName]->sourceSetName + "-" + defaultPkgName;
    }
    pkgInfoMap[newFullPkgName] = std::move(pkgInfoMap[fullPkgName]);
    pkgInfoMap.erase(fullPkgName);
    std::string oldRealPkgName = GetRealPackageName(fullPkgName);
    if (this->realPkgToFullPkgName.find(oldRealPkgName) != this->realPkgToFullPkgName.end()) {
        this->realPkgToFullPkgName[oldRealPkgName].erase(fullPkgName);
        if (this->realPkgToFullPkgName[oldRealPkgName].empty()) {
            this->realPkgToFullPkgName.erase(oldRealPkgName);
        }
    }
    auto setRes = pLRUCache->Set(newFullPkgName, pLRUCache->Get(fullPkgName));
    EraseOtherCache(setRes);
    pLRUCache->EraseCache(fullPkgName);
    CIMap.erase(fullPkgName);
    pathToFullPkgName[sourcePath] = newFullPkgName;
    realPkgToFullPkgName[GetRealPackageName(newFullPkgName)].insert(newFullPkgName);
}

void CompilerCangjieProject::ParseOneFile(
    const std::string &file, const std::string &contents, Position pos, const std::string &taskName)
{
    std::string filePath = Normalize(file);
    Trace::Log("Start analyzing the file: ", filePath);

    auto [fileKind, modulePath] = GetCangjieFileKind(filePath);
    (void)modulePath;
    // for normalComplete
    if (taskName == "Completion") {
        if (fileKind == CangjieFileKind::IN_PROJECT_NOT_IN_SOURCE) {
            IncrementCompileForCompleteNotInSrc(taskName, filePath, pos, contents);
        } else {
            IncrementCompileForComplete(taskName, filePath, pos, contents);
        }
    } else if (taskName == "SignatureHelp") {
        if (fileKind == CangjieFileKind::IN_PROJECT_NOT_IN_SOURCE) {
            IncrementCompileForSignatureHelpNotInSrc(filePath, contents);
        } else {
            IncrementCompileForSignatureHelp(filePath, contents);
        }
    }
}

void CompilerCangjieProject::IncrementCompileForComplete(
    const std::string &name, const std::string &filePath, Position pos, const std::string &contents)
{
    std::string fullPkgName = GetFullPkgName(filePath);
    if (incrementalOptimize && CIForComplete && CIForComplete->pkgNameForPath == fullPkgName) {
        UpdateCIForParse(CIForComplete, fullPkgName, filePath, contents);
        CIForComplete->CompilePassForComplete(cjoManager, graph, pos, name);
        InitParseCacheForComplete(CIForComplete, fullPkgName);
    } else {
        // delete and add new CI
        auto newCI = std::make_unique<LSPCompilerInstance>(
            callback, *pkgInfoMap[fullPkgName]->compilerInvocation, GetDiagnosticEngine(),
            fullPkgName, moduleManager);
        if (newCI == nullptr) {
            return;
        }
        newCI->cangjieHome = modulesHome;
        // update cache and read code from cache
        newCI->loadSrcFilesFromCache = true;

        UpdateCIForParse(newCI, fullPkgName, filePath, contents);
        newCI->CompilePassForComplete(cjoManager, graph, pos, name);
        CIForComplete = std::move(newCI);
        InitParseCacheForComplete(CIForComplete, fullPkgName);
    }
}

void CompilerCangjieProject::IncrementCompileForSignatureHelp(const std::string &filePath, const std::string &contents)
{
    std::string fullPkgName = GetFullPkgName(filePath);
    if (incrementalOptimize && CIForSignatureHelp && CIForSignatureHelp->pkgNameForPath == fullPkgName) {
        UpdateCIForParse(CIForSignatureHelp, fullPkgName, filePath, contents);
        CIForSignatureHelp->PreCompileProcess();
        InitParseCacheForSignatureHelp(CIForSignatureHelp, fullPkgName);
    } else {
        auto newCI = std::make_unique<LSPCompilerInstance>(
            callback, *pkgInfoMap[fullPkgName]->compilerInvocation, GetDiagnosticEngine(),
            fullPkgName, moduleManager);
        if (newCI == nullptr) {
            return;
        }
        UpdateCIForParse(newCI, fullPkgName, filePath, contents);
        newCI->PreCompileProcess();
        CIForSignatureHelp = std::move(newCI);
        InitParseCacheForSignatureHelp(CIForSignatureHelp, fullPkgName);
    }
}

void CompilerCangjieProject::UpdateCIForParse(const std::unique_ptr<LSPCompilerInstance> &ci,
                                              const std::string &fullPkgName,
                                              const std::string &filePath,
                                              const std::string &contents)
{
    ci->SetActiveFilePath(filePath);
    if (pkgInfoMap[fullPkgName]->bufferCache.count(filePath) &&
        !Cangjie::FileUtil::HasExtension(filePath, CANGJIE_MACRO_FILE_EXTENSION())) {
        {
            std::lock_guard<std::mutex> lock(pkgInfoMap[fullPkgName]->pkgInfoMutex);
            pkgInfoMap[fullPkgName]->bufferCache[filePath] = contents;
        }
        std::lock_guard lock(ci->fileStatusLock);
        if (ci->fileStatus.find(filePath) != ci->fileStatus.end()) {
            ci->fileStatus[filePath] = CompilerInstance::SrcCodeChangeState::CHANGED;
        }
    }
    ci->SetBufferCacheForParse(pkgInfoMap[fullPkgName]->bufferCache);
    HandleUpstreamSourceSet(fullPkgName, ci);
}

// LCOV_EXCL_START
std::unique_ptr<LSPCompilerInstance> CompilerCangjieProject::GetCIForDotComplete(
    const std::string &filePath, Position pos, std::string &contents)
{
    if (!DeleteCharForPosition(contents, pos.line, pos.column - 1)) {
        return nullptr;
    }
    if (GetCangjieFileKind(filePath).first == CangjieFileKind::IN_PROJECT_NOT_IN_SOURCE) {
        std::string cacheKey = GetNotInSrcCacheKey(filePath);
        if (pkgInfoMapNotInSrc.find(cacheKey) == pkgInfoMapNotInSrc.end()) {
            return nullptr;
        }
        auto &pkgInfo = pkgInfoMapNotInSrc[cacheKey];
        auto newCI = std::make_unique<LSPCompilerInstance>(
            callback, *pkgInfo->compilerInvocation, GetDiagnosticEngine(), "", moduleManager);
        if (!newCI) {
            return nullptr;
        }
        newCI->cangjieHome = modulesHome;
        newCI->loadSrcFilesFromCache = true;
        newCI->SetActiveFilePath(filePath);
        newCI->SetBufferCache(pkgInfo->bufferCache);
        if (newCI->bufferCache.count(filePath) &&
            !Cangjie::FileUtil::HasExtension(filePath, CANGJIE_MACRO_FILE_EXTENSION())) {
            newCI->bufferCache[filePath] = contents;
        }
        newCI->CompilePassForComplete(cjoManager, graph, pos);
        return newCI;
    }

    std::string fullPkgName = GetFullPkgName(filePath);
    auto newCI = std::make_unique<LSPCompilerInstance>(callback, *pkgInfoMap[fullPkgName]->compilerInvocation,
        GetDiagnosticEngine(), fullPkgName, moduleManager);
    if (!newCI) {
        return nullptr;
    }
    newCI->cangjieHome = modulesHome;
    newCI->loadSrcFilesFromCache = true;
    // Get the file content before enter "."
    newCI->SetBufferCache(pkgInfoMap[fullPkgName]->bufferCache);
    if (newCI->bufferCache.count(filePath) &&
        !Cangjie::FileUtil::HasExtension(filePath, CANGJIE_MACRO_FILE_EXTENSION())) {
        newCI->bufferCache[filePath] = contents;
    }
    newCI->CompilePassForComplete(cjoManager, graph, pos);
    return newCI;
}

std::unique_ptr<LSPCompilerInstance> CompilerCangjieProject::GetCIForFileRefactor(const std::string &filePath)
{
    Logger::Instance().LogMessage(MessageType::MSG_LOG, "FileRefactor: Start compilation for package: " + filePath);
    std::string fullPkgName = GetFullPkgName(filePath);
    if (pkgInfoMap.find(fullPkgName) == pkgInfoMap.end()) {
        return nullptr;
    }
    auto &invocation = pkgInfoMap[fullPkgName]->compilerInvocation;
    // auto &diag = pkgInfoMap[package]->diag;
    auto ci = std::make_unique<LSPCompilerInstance>(callback, *invocation, GetDiagnosticEngine(),
        fullPkgName, moduleManager);
    ci->cangjieHome = modulesHome;
    ci->loadSrcFilesFromCache = true;
    ci->SetBufferCache(pkgInfoMap[fullPkgName]->bufferCache);
    ci->upstreamSourceSetName = GetUpStreamSourceSetName(fullPkgName);
    if (!ci->upstreamSourceSetName.empty()) {
        std::string realPkgName = GetRealPackageName(fullPkgName);
        std::string upstreamSourcePkg = ci->upstreamSourceSetName + "-" + realPkgName;
        auto cjoData = cjoManager->GetData(upstreamSourcePkg);
        if (!cjoData) {
            ci->invocation.globalOptions.commonPartCjos.clear();
        } else {
            ci->invocation.globalOptions.commonPartCjos.clear();
            ci->invocation.globalOptions.commonPartCjos.push_back(realPkgName);
            ci->importManager->SetPackageCjoCache(realPkgName, *cjoData);
        }
    } else {
        ci->invocation.globalOptions.commonPartCjos.clear();
    }
    ci->PreCompileProcess();

    return ci;
}

void CompilerCangjieProject::IncrementCompileForCompleteNotInSrc(
    const std::string &name, const std::string &filePath, Position pos, const std::string &contents)
{
    auto *pkgInfo = EnsureNotInSrcPkgInfo(filePath);
    if (!Cangjie::FileUtil::HasExtension(filePath, CANGJIE_MACRO_FILE_EXTENSION())) {
        std::lock_guard<std::mutex> lock(pkgInfo->pkgInfoMutex);
        pkgInfo->bufferCache[filePath] = contents;
    }

    auto newCI = std::make_unique<LSPCompilerInstance>(
        callback, *pkgInfo->compilerInvocation,
        GetDiagnosticEngine(), "", moduleManager);
    if (newCI == nullptr) {
        return;
    }
    newCI->cangjieHome = modulesHome;
    newCI->SetActiveFilePath(filePath);
    // update cache and read code from cache
    newCI->loadSrcFilesFromCache = true;
    newCI->SetBufferCacheForParse(pkgInfo->bufferCache);

    newCI->CompilePassForComplete(cjoManager, graph, pos, name);
    CIForComplete = std::move(newCI);
    InitParseCacheForComplete(CIForComplete, "");
}

void CompilerCangjieProject::IncrementCompileForSignatureHelpNotInSrc(const std::string &filePath,
    const std::string &contents)
{
    std::string cacheKey = GetNotInSrcCacheKey(filePath);
    if (pkgInfoMapNotInSrc.find(cacheKey) == pkgInfoMapNotInSrc.end()) {
        return;
    }

    auto newCI = std::make_unique<LSPCompilerInstance>(
        callback, *pkgInfoMapNotInSrc[cacheKey]->compilerInvocation,
        GetDiagnosticEngine(), "", moduleManager);
    if (newCI == nullptr) {
        return;
    }
    newCI->cangjieHome = modulesHome;
    newCI->SetActiveFilePath(filePath);
    // update cache and read code from cache
    newCI->loadSrcFilesFromCache = true;
    if (pkgInfoMapNotInSrc[cacheKey]->bufferCache.count(filePath)) {
        pkgInfoMapNotInSrc[cacheKey]->bufferCache[filePath] = contents;
    }
    newCI->SetBufferCache(pkgInfoMapNotInSrc[cacheKey]->bufferCache);

    newCI->PreCompileProcess();
    CIForSignatureHelp = std::move(newCI);
    InitParseCacheForSignatureHelp(CIForSignatureHelp, "");
}

void CompilerCangjieProject::InitParseCacheForComplete(const std::unique_ptr<LSPCompilerInstance> &lspCI,
    const std::string &pkgForPath)
{
    for (auto pkg : lspCI->GetSourcePackages()) {
        auto pkgInstance = std::make_unique<PackageInstance>(lspCI->diag, *lspCI->importManager);
        pkgInstance->package = pkg;
        pkgInstance->ctx = nullptr;
        this->packageInstanceCacheForComplete = std::move(pkgInstance);
        for (auto &file : pkg->files) {
            std::string contents;
            if (!pkgForPath.empty()) {
                if (pkgInfoMap.find(pkgForPath) == pkgInfoMap.end()) {
                    continue;
                }
                if (!IsUnderPath(pkgInfoMap[pkgForPath]->packagePath, file->filePath)) {
                    continue;
                }
                std::lock_guard<std::mutex> lock(pkgInfoMap[pkgForPath]->pkgInfoMutex);
                contents = pkgInfoMap[pkgForPath]->bufferCache[file->filePath];
            } else {
                std::string cacheKey = GetNotInSrcCacheKey(file->filePath);
                if (pkgInfoMapNotInSrc.find(cacheKey) == pkgInfoMapNotInSrc.end()) {
                    continue;
                }
                std::lock_guard<std::mutex> lock(pkgInfoMapNotInSrc[cacheKey]->pkgInfoMutex);
                contents = pkgInfoMapNotInSrc[cacheKey]->bufferCache[file->filePath];
            }
            std::pair<std::string, std::string> paths = { file->filePath, contents };
            auto arkAST = std::make_unique<ArkAST>(paths, file.get(), lspCI->diag,
                                                   this->packageInstanceCacheForComplete.get(),
                                                   &lspCI->GetSourceManager());
            std::string absName = FileStore::NormalizePath(file->filePath);
            auto fileId = lspCI->GetSourceManager().TryGetFileID(absName);
            if (fileId) {
                arkAST->fileID = fileId.value_or(0);
            }
            this->fileCacheForComplete[absName] = std::move(arkAST);
        }
    }
}

void CompilerCangjieProject::InitParseCacheForSignatureHelp(const std::unique_ptr<LSPCompilerInstance> &lspCI,
    const std::string &pkgForPath)
{
    for (auto pkg : lspCI->GetSourcePackages()) {
        auto pkgInstance = std::make_unique<PackageInstance>(lspCI->diag, *lspCI->importManager);
        pkgInstance->package = pkg;
        pkgInstance->ctx = nullptr;
        this->packageInstanceCacheForSignatureHelp = std::move(pkgInstance);
        for (auto &file : pkg->files) {
            std::string contents;
            if (!pkgForPath.empty()) {
                if (pkgInfoMap.find(pkgForPath) == pkgInfoMap.end()) {
                    continue;
                }
                if (!IsUnderPath(pkgInfoMap[pkgForPath]->packagePath, file->filePath)) {
                    continue;
                }
                std::lock_guard<std::mutex> lock(pkgInfoMap[pkgForPath]->pkgInfoMutex);
                contents = pkgInfoMap[pkgForPath]->bufferCache[file->filePath];
            } else {
                std::string cacheKey = GetNotInSrcCacheKey(file->filePath);
                if (pkgInfoMapNotInSrc.find(cacheKey) == pkgInfoMapNotInSrc.end()) {
                    continue;
                }
                std::lock_guard<std::mutex> lock(pkgInfoMapNotInSrc[cacheKey]->pkgInfoMutex);
                contents = pkgInfoMapNotInSrc[cacheKey]->bufferCache[file->filePath];
            }
            std::pair<std::string, std::string> paths = { file->filePath, contents };
            auto arkAST = std::make_unique<ArkAST>(paths, file.get(), lspCI->diag,
                                                this->packageInstanceCacheForSignatureHelp.get(),
                                                &lspCI->GetSourceManager());
            std::string absName = FileStore::NormalizePath(file->filePath);
            int fileId = lspCI->GetSourceManager().GetFileID(absName);
            if (fileId >= 0) {
                arkAST->fileID = static_cast<unsigned int>(fileId);
            }
            this->fileCacheForSignatureHelp[absName] = std::move(arkAST);
        }
    }
}

std::pair<CangjieFileKind, std::string> CompilerCangjieProject::GetCangjieFileKind(const std::string &filePath, bool isPkg) const
{
    if (isSingleFileMode && !singleFilePath.empty() && !isPkg) {
        std::string normalizeInput = Normalize(filePath);
        std::string normalizeSingleDir = GetDirPath(Normalize(singleFilePath));
        std::string inputDir = GetDirPath(normalizeInput);
        if (normalizeInput == Normalize(singleFilePath) || inputDir == normalizeSingleDir) {
            return {CangjieFileKind::IN_PROJECT_NOT_IN_SOURCE, normalizeSingleDir};
        }
    }

    std::string normalizeFilePath = Normalize(filePath);
    std::string dirPath = isPkg ? normalizeFilePath : GetDirPath(normalizeFilePath);
    const auto pathEntry = pathToFullPkgName.find(dirPath);
    if (pathEntry != pathToFullPkgName.end()) {
        const auto pkg = pkgInfoMap.find(pathEntry->second);
        if (pkg != pkgInfoMap.end() && pkg->second) {
            return {CangjieFileKind::IN_OLD_PACKAGE, pkg->second->modulePath};
        }
    }
    if (!moduleManager) {
        return {CangjieFileKind::MISSING, ""};
    }
    normalizeFilePath = normalizeFilePath.empty() ? "" : JoinPath(normalizeFilePath, "");
    std::string normalizedSourcePath;
    for (const auto &item : moduleManager->moduleInfoMap) {
        normalizedSourcePath = item.first.empty() ? "" : GetInstance()->GetModuleSrcPath(item.first, filePath);
        if (IsUnderPath(normalizedSourcePath, normalizeFilePath)) {
            return {CangjieFileKind::IN_NEW_PACKAGE, item.first};
        }
    }

    if (dirPath.find(stdLibPath) != std::string::npos) {
        return {CangjieFileKind::IN_PROJECT_NOT_IN_SOURCE, dirPath};
    }

    if (dirPath == moduleManager->projectRootPath) {
        return {CangjieFileKind::IN_PROJECT_NOT_IN_SOURCE, dirPath};
    }

    if (MessageHeaderEndOfLine::GetIsDeveco()) {
        for (const auto &item : moduleManager->moduleInfoMap) {
            if (dirPath == item.first) {
                return {CangjieFileKind::IN_PROJECT_NOT_IN_SOURCE, dirPath};
            }
        }
    }

    return {CangjieFileKind::MISSING, ""};
}

bool CompilerCangjieProject::InitCache(const std::unique_ptr<LSPCompilerInstance> &lspCI, const std::string &pkgForPath,
                                       bool isInModule)
{
    for (auto pkg : lspCI->GetSourcePackages()) {
        auto pkgInstance = std::make_unique<PackageInstance>(lspCI->diag, *lspCI->importManager);
        pkgInstance->package = pkg;
        auto ctx = lspCI->GetASTContextByPackage(pkg);
        if (ctx == nullptr) {
            Logger::Instance().LogMessage(MessageType::MSG_ERROR, "invoke kernel GetASTContextByPackage fail!");
            return false;
        }
        pkgInstance->ctx = ctx;
        if (pkg->files.empty()) {
            return true;
        }

        // if pkg->files[0]->filePath is a dir file we need dirPath is pkgForPath
        std::string cacheKey = isInModule ? Normalize(GetDirPath(pkg->files[0]->filePath))
                                          : GetNotInSrcCacheKey(pkg->files[0]->filePath);
        if (GetFileExtension(pkg->files[0]->filePath) != "cj") {
            cacheKey = isInModule ? Normalize(pkg->files[0]->filePath) : pkgForPath;
        }

        for (auto &file : pkg->files) {
            auto filePath = file->filePath;
            // filePath maybe a dir not a file
            if (GetFileExtension(filePath) != "cj") { continue; }
            LowFileName(filePath);
            std::string contents;
            if (isInModule) {
                if (pkgInfoMap.find(pkgForPath) == pkgInfoMap.end()) {
                    continue;
                }
                if (!IsUnderPath(pkgInfoMap[pkgForPath]->packagePath, filePath)) {
                    continue;
                }
                {
                    std::lock_guard<std::mutex> lock(pkgInfoMap[pkgForPath]->pkgInfoMutex);
                    contents = pkgInfoMap[pkgForPath]->bufferCache[filePath];
                }
            } else {
                if (pkgInfoMapNotInSrc.find(cacheKey) == pkgInfoMapNotInSrc.end()) {
                    continue;
                }
                {
                    std::lock_guard<std::mutex> lock(pkgInfoMapNotInSrc[cacheKey]->pkgInfoMutex);
                    contents = pkgInfoMapNotInSrc[cacheKey]->bufferCache[filePath];
                }
            }
            std::pair<std::string, std::string> paths = {filePath, contents};
            auto arkAST = std::make_unique<ArkAST>(paths, file.get(), lspCI->diag, pkgInstance.get(),
                                                   &lspCI->GetSourceManager());
            std::string absName = FileStore::NormalizePath(filePath);
            auto fileId = lspCI->GetSourceManager().TryGetFileID(absName);
            if (fileId) {
                arkAST->fileID = fileId.value_or(0);
            }
            {
                std::unique_lock<std::recursive_mutex> lock(fileCacheMtx);
                this->fileCache[absName] = std::move(arkAST);
            }
        }
        {
            std::unique_lock lock(fileCacheMtx);
            this->packageInstanceCache[cacheKey] = std::move(pkgInstance);
        }
    }
    return true;
}

bool CompilerCangjieProject::InitPackage(const std::string &packagePath, const std::string &fullPackageName,
                                         const ModuleInfo &moduleInfo, PkgType pkgType)
{
    pkgInfoMap[fullPackageName] = std::make_unique<PkgInfo>(packagePath, moduleInfo.modulePath,
                                                            moduleInfo.moduleName, callback, pkgType);
    auto allFiles = GetAllFilesUnderCurrentPath(packagePath, CANGJIE_FILE_EXTENSION(), false);
    if (allFiles.empty()) {
        (void)pkgInfoMap.erase(fullPackageName);
        return false;
    }

    if (pkgType == PkgType::SPECIFIC) {
        std::string upstreamSourceSet = GetUpStreamSourceSetName(fullPackageName);
        std::string upstreamFullPkgName = upstreamSourceSet + "-" + GetRealPackageName(fullPackageName);
        if (pkgInfoMap.find(upstreamFullPkgName) != pkgInfoMap.end()) {
            pkgInfoMap[upstreamFullPkgName]->compilerInvocation->globalOptions.outputMode =
                Cangjie::GlobalOptions::OutputMode::CHIR;
        }
    }

    this->pathToFullPkgName[packagePath] = fullPackageName;
    std::string realPkgName = GetRealPackageName(fullPackageName);
    realPkgToFullPkgName[realPkgName].insert(fullPackageName);
    for (auto &file : allFiles) {
        auto filePath = NormalizePath(JoinPath(packagePath, file));
        LowFileName(filePath);
        (void)pkgInfoMap[fullPackageName]->bufferCache.emplace(filePath, GetFileContents(filePath));
    }
    return true;
}

void CompilerCangjieProject::InitSubPackages(const std::string &sourcePath, const std::string &rootPackageName,
                                             const ModuleInfo &moduleInfo, PkgType pkgType)
{
    for (auto &packagePath: GetAllDirsUnderCurrentPath(sourcePath)) {
        packagePath = Normalize(packagePath);
        std::string pkgName = GetRealPkgNameFromPath(
            GetPkgNameFromRelativePath(GetRelativePath(sourcePath, packagePath) |IdenticalFunc));
        std::string fullPackageName = rootPackageName + "." + pkgName;
        (void)InitPackage(packagePath, fullPackageName, moduleInfo, pkgType);
    }
}

void CompilerCangjieProject::InitOneModule(const ModuleInfo &moduleInfo)
{
    // source path is common package path in common-specific module
    std::string sourcePath = Normalize(GetModuleSrcPath(moduleInfo.modulePath));
    if (!FileExist(sourcePath)) {
        return;
    }
    std::string rootPackageName = moduleInfo.moduleName;
    PkgType pkgType = PkgType::NORMAL;
    if (moduleInfo.isCommonSpecificModule) {
        rootPackageName = "common-" + moduleInfo.moduleName;
        pkgType = PkgType::COMMON;
    }

    if (InitPackage(sourcePath, rootPackageName, moduleInfo, pkgType)) {
        pkgInfoMap[rootPackageName]->isSourceDir = true;
    }

    // init child path packages
    InitSubPackages(sourcePath, rootPackageName, moduleInfo, pkgType);

    // init specific path
    if (!moduleInfo.isCommonSpecificModule) {
        return;
    }
    for (const auto &path : moduleInfo.commonSpecificPaths.second) {
        if (pkgInfoMap.find(rootPackageName) == pkgInfoMap.end()) {
            // can not find common root package, skip
            continue;
        }
        // init specific root path package
        const auto &specificRootPath = FileStore::NormalizePath(path);
        const auto sourceSetName = moduleInfo.sourceSetNameByPath.find(specificRootPath);
        if (sourceSetName == moduleInfo.sourceSetNameByPath.end()) {
            Trace::Elog("can not find source-set name for path " + specificRootPath);
            continue;
        }
        std::string rootSpecificPkgName = sourceSetName->second + "-" + moduleInfo.moduleName;
        (void)InitPackage(specificRootPath, rootSpecificPkgName, moduleInfo, PkgType::SPECIFIC);

        // init specific child path package
        InitSubPackages(specificRootPath, rootSpecificPkgName, moduleInfo, PkgType::SPECIFIC);
    }
}

void CompilerCangjieProject::InitNotInModule()
{
    LSPCompilerInstance::SetCjoPathInModules(modulesHome, cangjiePath);
    LSPCompilerInstance::InitCacheFileCacheMap();

    // set nosrc buffer cache
    std::vector<std::string> notInSrcDirs;
    if (MessageHeaderEndOfLine::GetIsDeveco()) {
        for (const auto &item : moduleManager->moduleInfoMap) {
            if (!item.first.empty()) {
                notInSrcDirs.emplace_back(item.first);
            }
        }
    } else {
        notInSrcDirs.emplace_back(moduleManager->projectRootPath);
    }

    auto addNotInSrcFile = [this](std::string filePath) {
        filePath = NormalizePath(filePath);
        LowFileName(filePath);
        auto *pkgInfo = EnsureNotInSrcPkgInfo(filePath);
        std::lock_guard<std::mutex> lock(pkgInfo->pkgInfoMutex);
        pkgInfo->bufferCache.emplace(filePath, GetFileContents(filePath));
    };

    for (const auto& nosrc : notInSrcDirs) {
        auto allFiles = GetAllFilesUnderCurrentPath(nosrc, CANGJIE_FILE_EXTENSION(), false);
        for (const auto &file : allFiles) {
            addNotInSrcFile(JoinPath(nosrc, file));
        }
    }
    std::string buildScriptPath = JoinPath(moduleManager->projectRootPath, BUILD_SCRIPT_FILE_NAME());
    if (FileExist(buildScriptPath)) {
        addNotInSrcFile(buildScriptPath);
    }

    // set stdlib buffer cache
    auto cjLibDirs = GetAllDirsUnderCurrentPath(stdLibPath);

    for (const auto &cjLib : cjLibDirs) {
        auto allFiles = GetAllFilesUnderCurrentPath(cjLib, CANGJIE_FILE_EXTENSION());
        pkgInfoMapNotInSrc[cjLib] = std::make_unique<PkgInfo>(cjLib, "", "", callback);
        std::vector<std::string> nativeFiles;
        CategorizeFiles(allFiles, nativeFiles);
        for (const auto &file : nativeFiles) {
            std::string filePath = NormalizePath(JoinPath(cjLib, file));
            LowFileName(filePath);
            pkgInfoMapNotInSrc[cjLib]->bufferCache.emplace(filePath, GetFileContents(filePath));
        }
    }
}

void CompilerCangjieProject::UpdateDownstreamPackages()
{
    for (auto &dep : LSPCompilerInstance::dependentPackageMap) {
        std::vector<std::string> willDeleteKey;
        for (auto &item : dep.second.importPackages) {
            if (!LSPCompilerInstance::dependentPackageMap.count(item) &&
                LSPCompilerInstance::dependentPackageMap[dep.first].importPackages.count(item)) {
                willDeleteKey.push_back(item);
                continue;
                }
            LSPCompilerInstance::dependentPackageMap[item].downstreamPkgs.insert(dep.first);
        }
        for (auto &item : willDeleteKey) {
            dep.second.importPackages.erase(item);
        }
        dep.second.inDegree = dep.second.importPackages.size();
    }
}

void CompilerCangjieProject::InitPkgInfoAndParseInModule()
{
    for (auto &item : pkgInfoMap) {
        auto pkgCompiler = std::make_unique<LSPCompilerInstance>(
            callback, *item.second->compilerInvocation, GetDiagnosticEngine(), item.first, moduleManager);
        if (pkgCompiler == nullptr) {
            return;
        }
        for (auto &file : item.second->bufferCache) {
            auto fileName = file.first;
            this->callback->AddDocWhenInitCompile(FileStore::NormalizePath(fileName));
        }
        pkgCompiler->upstreamSourceSetName = GetUpStreamSourceSetName(item.first);
        pkgCompiler->cangjieHome = modulesHome;
        pkgCompiler->loadSrcFilesFromCache = true;
        pkgCompiler->SetBufferCache(item.second->bufferCache);
        pkgCompiler->PreCompileProcess();
        CjoData cjoData;
        cjoData.data = {};
        cjoData.status = DataStatus::STALE;
        cjoManager->SetData(item.first, cjoData);
        auto packages = pkgCompiler->GetSourcePackages();
        if (packages.empty() || !packages[0]) {
            return;
        }
        std::string realPackageName = GetRealPackageName(item.first);
        pkgCompiler->UpdateDepGraph(graph, item.first);
        if (!pkgCompiler->GetSourcePackages()[0]->files.empty()) {
            if (pkgCompiler->GetSourcePackages()[0]->files[0]->package) {
                auto mod = GetPackageSpecMod(pkgCompiler->GetSourcePackages()[0]->files[0]->package.get());
                (void)pkgToModMap.emplace(realPackageName, mod);
            }
        }
        CIMap[item.first] = std::move(pkgCompiler);
    }
    for (auto &item : CIMap) {
        for (const auto &file : item.second->GetSourcePackages()[0]->files) {
            CheckPackageNameByAbsName(*file, item.first, item.second);
        }
    }
}

void CompilerCangjieProject::InitPkgInfoAndParseNotInModule()
{
    for (const auto &item : pkgInfoMapNotInSrc) {
        auto parser = [this, &item]() {
            auto pkgCompiler = std::make_unique<LSPCompilerInstance>(
                callback, *item.second->compilerInvocation, GetDiagnosticEngine(), "", moduleManager);
            if (pkgCompiler == nullptr) {
                return;
            }
            pkgCompiler->cangjieHome = modulesHome;
            pkgCompiler->loadSrcFilesFromCache = true;
            pkgCompiler->SetBufferCache(item.second->bufferCache);
            pkgCompiler->PreCompileProcess();
            pkgCompiler->UpdateDepGraph(false);
            auto packages = pkgCompiler->GetSourcePackages();
            if (packages.empty() || !packages[0]) {
                return;
            }
            std::string expectedPkgName = packages[0]->fullPackageName;
            for (const auto &file : packages[0]->files) {
                auto userWrittenPackage =
                    file->package == nullptr ? DEFAULT_PACKAGE_NAME : file->package->packageName;
                if (userWrittenPackage != expectedPkgName) {
                    auto errPos = getPackageNameErrPos(*file);
                    (void)pkgCompiler->diag.DiagnoseRefactor(
                        DiagKindRefactor::package_name_not_identical_lsp, errPos, expectedPkgName);
                }
            }
            CIMapNotInSrc[item.first] = std::move(pkgCompiler);
        };
        parser();
    }
}

void CompilerCangjieProject::InitPkgInfoAndParse()
{
    LSPCompilerInstance::SetCjoPathInModules(modulesHome, cangjiePath);
    LSPCompilerInstance::InitCacheFileCacheMap();

    for (auto &item : moduleManager->moduleInfoMap) {
        InitOneModule(item.second);
        LSPCompilerInstance::UpdateUsrCjoFileCacheMap(item.second.moduleName, item.second.cjoRequiresMap);
    }
    InitNotInModule();

    InitPkgInfoAndParseInModule();
    InitPkgInfoAndParseNotInModule();
    UpdateDownstreamPackages();
}
// LCOV_EXCL_START
void CompilerCangjieProject::EraseOtherCache(const std::string &fullPkgName)
{
    if (fullPkgName.empty() || pkgInfoMap.find(fullPkgName) == pkgInfoMap.end() ||
        !(IsFromCIMap(fullPkgName) || PkgIsFromCIMapNotInSrc(fullPkgName))) {
        return;
    }
    if (IsFromCIMap(fullPkgName)) {
        auto dirPath = pkgInfoMap[fullPkgName]->packagePath;
        // erase fileCache and packageInstanceCache
        for (const auto &file : pkgInfoMap[fullPkgName]->bufferCache) {
            auto absPath = FileStore::NormalizePath(file.first);
            if (fileCache.find(absPath) == fileCache.end()) { continue; }
            {
                std::unique_lock<std::recursive_mutex> lock(fileCacheMtx);
                fileCache[absPath] = nullptr;
                fileCache.erase(absPath);
            }
        }
        packageInstanceCache.erase(dirPath);
#ifdef __linux__
        (void) malloc_trim(0);
#elif __APPLE__
        (void) malloc_zone_pressure_relief(malloc_default_zone(), 0);
#endif
        return;
    }
    //  PkgIsFromCIMapNotInSrc
    const auto dirPath = pkgInfoMapNotInSrc[fullPkgName]->packagePath;
    for (const auto &file : pkgInfoMapNotInSrc[fullPkgName]->bufferCache) {
        auto absPath = FileStore::NormalizePath(file.first);
        if (fileCache.find(absPath) == fileCache.end()) { continue; }
        {
            std::unique_lock<std::recursive_mutex> lock(fileCacheMtx);
            fileCache.erase(absPath);
        }
    }
    packageInstanceCache.erase(dirPath);
#ifdef __linux__
    (void) malloc_trim(0);
#elif __APPLE__
    (void) malloc_zone_pressure_relief(malloc_default_zone(), 0);
#endif
}
// LCOV_EXCL_STOP
void CompilerCangjieProject::FullCompilation()
{
    if (MessageHeaderEndOfLine::GetIsDeveco() && lsp::CjdIndexer::GetInstance() != nullptr) {
        lsp::CjdIndexer::GetInstance()->Build();
    }
    // Construct a dummy instance to load the CJO.
    auto buildCjoTaskId = GenTaskId("buildCjo");
    auto buildCjoTask = [this, buildCjoTaskId]() {
        BuildIndexFromCjo();
        thrdPool->TaskCompleted(buildCjoTaskId);
    };
    thrdPool->AddTask(buildCjoTaskId, {}, buildCjoTask);
    auto sortResult = graph->TopologicalSort(true);

#ifndef TEST_FLAG
    // try to load cache and package status
    for (auto &package : sortResult) {
        if (LoadASTCache(package)) {
            if (!useDB) {
                BuildIndexFromCache(package);
            }
            continue;
        }
    }
#endif
    auto token = callback->CreateProgressToken();
    callback->SendWorkDoneProgressCreate({token});

    std::atomic_int workDoneCnt = 0;
    auto totalWorkCnt = sortResult.size();
    auto progressMsg = [totalWorkCnt, &workDoneCnt]() {
        std::stringstream ss;
        ss << workDoneCnt << "/" << totalWorkCnt << " packages indexed";
        return ss.str();
    };
    auto progressPct = [totalWorkCnt, &workDoneCnt]() {
        return (double)workDoneCnt / totalWorkCnt * 100;
    };
    auto sendReport = [this, token, &workDoneCnt, &progressMsg, &progressPct]() {
        workDoneCnt++;
                WorkDoneProgressReport report = {
                    .cancellable = false,
                    .message = progressMsg(),
                    .percentage = progressPct()
                };
                callback->SendWorkDoneProgressReport(token, report);
    };
    WorkDoneProgressBegin begin = {
        .title = "Cangjie indexing...",
        .cancellable = false,
        .message = progressMsg(),
        .percentage = 0
    };
    callback->SendWorkDoneProgressBegin(token, begin);
    // submit all package to taskpool, fresh all packagea status
    for (auto& fullPkg: sortResult) {
        auto taskId = GenTaskId(fullPkg);
        std::unordered_set<uint64_t> dependencies;
        auto allDependencies = graph->FindAllDependencies(fullPkg);
        for (auto &iter: allDependencies) {
            dependencies.emplace(GenTaskId(iter));
        }
        auto task = [this, fullPkg, taskId, token, &sendReport]() {
            Trace::Log("start execute task ", fullPkg);
            if (CIMap.find(fullPkg) == CIMap.end()) {
                sendReport();
                thrdPool->TaskCompleted(taskId);
                Trace::Log("package empty, finish execute task ", fullPkg);
                return;
            }

            if (cjoManager->GetStatus(fullPkg) !=  DataStatus::STALE) {
                cjoManager->UpdateStatus({fullPkg}, DataStatus::FRESH);
                sendReport();
                thrdPool->TaskCompleted(taskId);
                Trace::Log("finsh execuate task", fullPkg);
                return;
            }
            auto &ci = CIMap[fullPkg];
            // all package do parse in funll compilation, so need reparse to input common cjo path
            if (!ci->upstreamSourceSetName.empty()) {
                const auto upstreamSourceSetName = std::move(ci->upstreamSourceSetName);
                const auto bufferCache = std::move(ci->bufferCache);
                std::string realPackageName = GetRealPackageName(fullPkg);
                std::string upstreamSourcePkg = upstreamSourceSetName + "-" + realPackageName;
                auto cjoData = cjoManager->GetData(upstreamSourcePkg);
                if (!cjoData) {
                    Trace::Log("can not find upstream source-set cache, failed execuate task", fullPkg);
                    sendReport();
                    thrdPool->TaskCompleted(taskId);
                    return;
                }
                ClearDiagnosticsForPkg(*pkgInfoMap[fullPkg]);
                ci = std::make_unique<LSPCompilerInstance>(
                    callback, ci->invocation, GetDiagnosticEngine(), fullPkg, moduleManager);
                ci->cangjieHome = modulesHome;
                ci->loadSrcFilesFromCache = true;
                ci->upstreamSourceSetName = upstreamSourceSetName;
                ci->bufferCache = bufferCache;
                ci->invocation.globalOptions.commonPartCjos.clear();
                ci->invocation.globalOptions.commonPartCjos.push_back(realPackageName);
                ci->importManager->SetPackageCjoCache(realPackageName, *cjoData);
                CIMap[fullPkg] = std::move(ci);
                CIMap[fullPkg]->PreCompileProcess();
            }
            bool changed = CIMap[fullPkg]->CompileAfterParse(cjoManager, graph);
            if (changed) {
                Trace::Log("cjo has changed, need to update down stream packages status", fullPkg);
                auto downPackages = graph->FindAllDependents(fullPkg);
                auto directDownPackages = graph->FindMayDependents(fullPkg);
                cjoManager->UpdateStatus(directDownPackages, DataStatus::STALE);
                cjoManager->UpdateStatus(downPackages, DataStatus::WEAKSTALE);
            }
            BuildIndex(CIMap[fullPkg], true);
            pLRUCache->SetForFullCompiler(fullPkg, CIMap[fullPkg]);
            sendReport();
            thrdPool->TaskCompleted(taskId);
            Trace::Log("finish execute task ", fullPkg);
        };
        thrdPool->AddTask(taskId, dependencies, task);
    }
    thrdPool->WaitUntilAllTasksComplete();
    WorkDoneProgressEnd end = {.message = "all packages indexed"};
    callback->SendWorkDoneProgressEnd(token, end);
    Trace::Log("All tasks are completed in full compilation");
}
// LCOV_EXCL_START
bool CompilerCangjieProject::LoadASTCache(const std::string &package)
{
    if (!cacheManager->IsStale(package, Digest(GetPathFromPkg(package)))) {
        auto I = cacheManager->Load(package);
        CjoData cjoData;
        if (I.has_value()) {
            auto *fileIn = dynamic_cast<lsp::AstFileIn *>(I.value().get());
            cjoData.data = fileIn->data;
            cjoData.status = DataStatus::FRESH;
        } else {
            cjoData.data = {};
            cjoData.status = DataStatus::STALE;
        }
        cjoManager->SetData(package, cjoData);
        return true;
    }

    return false;
}
// LCOV_EXCL_STOP
bool CompilerCangjieProject::Compiler(const std::string &moduleUri,
                                      const nlohmann::json &initializationOptions,
                                      const Environment &environment)
{
    Logger::Instance().LogMessage(MessageType::MSG_INFO, "LD_LIBRARY_PATH is : " + environment.runtimePath);

    // init threadpool
    if (Options::GetInstance().IsOptionSet("test")) {
        thrdPool = std::make_unique<ThrdPool>(1);
    } else {
        thrdPool = std::make_unique<ThrdPool>(PROPER_THREAD_COUNT);
    }

    workspace = FileStore::NormalizePath(URI::Resolve(moduleUri));

    // Detect single-file mode from initializationOptions
    if (initializationOptions.contains(SINGLE_FILE_PATH_OPTION())) {
        std::string sfPath = initializationOptions.value(SINGLE_FILE_PATH_OPTION(), "");
        if (!sfPath.empty()) {
            isSingleFileMode = true;
#ifdef _WIN32
            sfPath = NormalizeStringToGBK(sfPath);
#endif
            singleFilePath = FileStore::NormalizePath(sfPath);
        }
    }

    std::string modulesHomeOption;
    if (initializationOptions.contains(MODULES_HOME_OPTION())) {
        modulesHomeOption = initializationOptions.value(MODULES_HOME_OPTION(), "");
#ifdef _WIN32
        modulesHomeOption = NormalizeStringToGBK(modulesHomeOption);
#endif
        modulesHomeOption = FileStore::NormalizePath(modulesHomeOption);
    }
    std::string stdLibPathOption;
    if (initializationOptions.contains(STD_LIB_PATH_OPTION())) {
        stdLibPathOption = initializationOptions.value(STD_LIB_PATH_OPTION(), "");
#ifdef _WIN32
        stdLibPathOption = NormalizeStringToGBK(stdLibPathOption);
#endif
        stdLibPathOption = FileStore::NormalizePath(stdLibPathOption);
    }
    modulesHome = ::ark::GetModulesHome(modulesHomeOption, environment.cangjieHome);
    stdLibPath = stdLibPathOption;
    cangjiePath = environment.cangjiePath;
    // get compat version from initializationOptions, empty means the compiler default behavior
    const auto compat = initializationOptions.find(COMPAT_VERSION_OPTION());
    compatVersion = compat != initializationOptions.end() && compat->is_string()
        ? compat->get<std::string>() : std::string{};

    // init moduleManger
    nlohmann::json multiModuleOption = nullptr;
    if (initializationOptions.contains(MULTI_MODULE_OPTION())) {
        multiModuleOption = initializationOptions[MULTI_MODULE_OPTION()];
    }
    moduleManager = std::make_unique<ModuleManager>(workspace, multiModuleOption);
    moduleManager->WorkspaceModeParser(moduleUri);
    moduleManager->SetRequireAllPackages();

    // In DevEco, cache path will be pass to create cache manager
    std::string cachePath = workspace;
    if (MessageHeaderEndOfLine::GetIsDeveco() && initializationOptions.contains(CACHE_PATH())) {
        cachePath = initializationOptions.value(CACHE_PATH(), "");
    }
    this->cacheManager = std::make_unique<lsp::CacheManager>(cachePath);
#ifndef TEST_FLAG
    cacheManager->InitDir();
#endif

    // get condition compile from initializationOptions
    ark::GetConditionCompile(initializationOptions, passedWhenKeyValue);
    ark::GetModuleConditionCompile(initializationOptions, passedWhenKeyValue, moduleCondition);
    ark::GetSingleConditionCompile(initializationOptions, passedWhenKeyValue, moduleCondition, singlePackageCondition);
    ark::GetConditionCompilePaths(initializationOptions, passedWhenCfgPaths);
    cjcPath = GetCjcPath(environment.runtimePath);
    // get syscap set from condition compile
    SyscapCheck::ParseCondition(GetConditionCompile());
    std::string targetLib = workspace;
    if (initializationOptions.contains(TARGET_LIB())) {
        targetLib = initializationOptions.value(TARGET_LIB(), "");
    }
    GetMacroLibPath(targetLib, moduleManager->moduleInfoMap, macroLibs);

    InitPkgInfoAndParse();
    std::string stdCjdPathOption;
    if (MessageHeaderEndOfLine::GetIsDeveco() && initializationOptions.contains(STD_CJD_PATH_OPTION())) {
        stdCjdPathOption = initializationOptions.value(STD_CJD_PATH_OPTION(), "");
#ifdef _WIN32
        stdCjdPathOption = NormalizeStringToGBK(stdCjdPathOption);
#endif
        stdCjdPathOption = FileStore::NormalizePath(stdCjdPathOption);
    }
    std::string ohosCjdPathOption;
    if (MessageHeaderEndOfLine::GetIsDeveco() && initializationOptions.contains(OHOS_CJD_PATH_OPTION())) {
        ohosCjdPathOption = initializationOptions.value(OHOS_CJD_PATH_OPTION(), "");
#ifdef _WIN32
        ohosCjdPathOption = NormalizeStringToGBK(ohosCjdPathOption);
#endif
        ohosCjdPathOption = FileStore::NormalizePath(ohosCjdPathOption);
    }
    std::string cjdCachePathOption;
    if (MessageHeaderEndOfLine::GetIsDeveco() && initializationOptions.contains(CJD_CACHE_PATH_OPTION())) {
        cjdCachePathOption = initializationOptions.value(CJD_CACHE_PATH_OPTION(), "");
#ifdef _WIN32
        cjdCachePathOption = NormalizeStringToGBK(cjdCachePathOption);
#endif
        cjdCachePathOption = FileStore::NormalizePath(cjdCachePathOption);
    }
    if (MessageHeaderEndOfLine::GetIsDeveco()) {
        lsp::CjdIndexer::InitInstance(callback, stdCjdPathOption, ohosCjdPathOption, cjdCachePathOption);
    }
    FullCompilation();
    ReleaseMemoryAsync();
    // init fileCache packageInstance
    for (const auto &item : pLRUCache->GetMpKey()) {
        if (!InitCache(pLRUCache->Get(item), item)) {
            return false;
        }
    }
    ReportCombinedCycles();
    auto cycles = graph->FindCycles();
    if (cycles.second) {
        ReportCircularDeps(cycles.first);
    }
    return true;
}

void CompilerCangjieProject::ReleaseMemoryAsync() {
    auto taskId = GenTaskId("delete_cjd_indexer");
    auto deleteTask = [this, taskId]() {
        thrdPool->TaskCompleted(taskId);
        lsp::CjdIndexer::DeleteInstance();
        lsp::IndexDatabase::ReleaseMemory();
        for (auto& pkgCI: CIMap) {
            pkgCI.second.reset();
        }
        for (auto& pkgNotInSrcCI: CIMapNotInSrc) {
            pkgNotInSrcCI.second.reset();
        }
#ifdef __linux__
        (void) malloc_trim(0);
#elif __APPLE__
        (void) malloc_zone_pressure_relief(malloc_default_zone(), 0);
#endif
    };
    thrdPool->AddTask(taskId, {}, deleteTask);
}

CompilerCangjieProject *CompilerCangjieProject::GetInstance()
{
    return instance;
}

void CompilerCangjieProject::InitInstance(Callbacks *cb, lsp::IndexDatabase *arkIndexDB)
{
    if (instance == nullptr) {
        instance = new(std::nothrow) CompilerCangjieProject(cb, arkIndexDB);
        if (instance == nullptr) {
            Logger::Instance().LogMessage(MessageType::MSG_WARNING, "CompilerCangjieProject::InitInstance fail.");
        }
    }
}

Ptr<Package> CompilerCangjieProject::GetSourcePackagesByPkg(const std::string &fullPkgName)
{
    if (!instance->pLRUCache->Get(fullPkgName) ||
        instance->pLRUCache->Get(fullPkgName)->GetSourcePackages().empty()) {
        return nullptr;
    }
    return instance->pLRUCache->Get(fullPkgName)->GetSourcePackages()[0];
}

std::string CompilerCangjieProject::GetModuleSrcPath(const std::string &modulePath, const std::string &targetPath)
{
    if (moduleManager->moduleInfoMap.find(modulePath) == moduleManager->moduleInfoMap.end()) {
        return FileStore::NormalizePath(JoinPath(modulePath, SOURCE_CODE_DIR()));
    }
    if (moduleManager->moduleInfoMap[modulePath].isCommonSpecificModule) {
        std::vector<std::string> commonSpecificPaths = GetCommonSpecificModuleSrcPaths(modulePath);
        if (targetPath.empty()) {
            // not found by target path, common-specific module default source path is common package root path
            const std::string &srcPath = commonSpecificPaths.empty() ?
                FileStore::NormalizePath(JoinPath(modulePath, SOURCE_CODE_DIR())) :
                FileStore::NormalizePath(commonSpecificPaths.front());
            return srcPath;
        }
        for (const auto &path : commonSpecificPaths) {
            if (IsUnderPath(path, targetPath, true)) {
                return FileStore::NormalizePath(path);
            }
        }
        // not found by target path, common-specific module default source path is common package root path
        if (!commonSpecificPaths.empty() && !commonSpecificPaths.front().empty()) {
            return FileStore::NormalizePath(commonSpecificPaths.front());
        }
        return FileStore::NormalizePath(JoinPath(modulePath, SOURCE_CODE_DIR()));
    }
    if (moduleManager->moduleInfoMap[modulePath].srcPath.empty()) {
        return FileStore::NormalizePath(JoinPath(modulePath, SOURCE_CODE_DIR()));
    }
    return FileStore::NormalizePath(moduleManager->moduleInfoMap[modulePath].srcPath);
}

std::vector<std::string> CompilerCangjieProject::GetCommonSpecificModuleSrcPaths(const std::string &modulePath)
{
    std::vector<std::string> commonSpecificPaths;
    if (moduleManager->moduleInfoMap.find(modulePath) == moduleManager->moduleInfoMap.end() ||
        moduleManager->moduleInfoMap[modulePath].commonSpecificPaths.first.empty()) {
        return commonSpecificPaths;
    }
    // common package path is first
    commonSpecificPaths.push_back(moduleManager->moduleInfoMap[modulePath].commonSpecificPaths.first);
    // specific package path
    commonSpecificPaths.insert(commonSpecificPaths.end(),
        moduleManager->moduleInfoMap[modulePath].commonSpecificPaths.second.begin(),
        moduleManager->moduleInfoMap[modulePath].commonSpecificPaths.second.end());
    return commonSpecificPaths;
}

void CompilerCangjieProject::UpdateBuffCache(const std::string &file, bool isContentChange)
{
    auto fullPkgName = GetFullPkgName(file);
    auto notInSrcCacheKey = GetNotInSrcCacheKey(file);
    auto statusKey = GetCacheKeyForFile(file);
    if (statusKey.empty()) {
        statusKey = fullPkgName;
    }
    if (pkgInfoMap.find(fullPkgName) != pkgInfoMap.end() &&
        !Cangjie::FileUtil::HasExtension(file, CANGJIE_MACRO_FILE_EXTENSION())) {
        {
            std::lock_guard<std::mutex> lock(pkgInfoMap[fullPkgName]->pkgInfoMutex);
            pkgInfoMap[fullPkgName]->bufferCache[file] = callback->GetContentsByFile(file);
        }
    }
    if (pkgInfoMapNotInSrc.find(notInSrcCacheKey) != pkgInfoMapNotInSrc.end() &&
        !Cangjie::FileUtil::HasExtension(file, CANGJIE_MACRO_FILE_EXTENSION())) {
        {
            std::lock_guard<std::mutex> lock(pkgInfoMapNotInSrc[notInSrcCacheKey]->pkgInfoMutex);
            pkgInfoMapNotInSrc[notInSrcCacheKey]->bufferCache[file] = callback->GetContentsByFile(file);
        }
    }
    if (isContentChange) {
        cjoManager->UpdateStatus({statusKey}, DataStatus::STALE, isContentChange);
    } else {
        cjoManager->UpdateStatus({statusKey}, DataStatus::STALE);
    }
    auto downStreamPkgs = graph->FindAllDependents(statusKey);
    cjoManager->UpdateStatus(downStreamPkgs, DataStatus::WEAKSTALE);
    UpdateFileStatusInCI(statusKey, file, CompilerInstance::SrcCodeChangeState::CHANGED);
}

// LCOV_EXCL_START
std::vector<std::vector<std::string>> CompilerCangjieProject::ResolveDependence()
{
    std::vector<std::vector<std::string>> res;
    std::unordered_map<std::string, size_t> dfn, low;
    std::unordered_map<std::string, bool> inSt;
    struct SCCParam param(dfn, low, inSt);
    std::stack<std::string> st;
    size_t index = 0;
    while (param.dfn.size() < CIMap.size()) {
        if (param.dfn.empty()) {
            TarjanForSCC(param, st, index, CIMap.begin()->first, res);
            continue;
        }
        for (auto& i : CIMap) {
            if (!param.dfn[i.first]) {
                TarjanForSCC(param, st, index, i.first, res);
            }
        }
    }
    return res;
}
// LCOV_EXCL_STOP
void CompilerCangjieProject::ReportCircularDeps(const std::vector<std::vector<std::string>> &cycles)
{
    for (const auto &it : cycles) {
        std::string circlePkgName;
        std::set<std::string> sortedPackages(it.begin(), it.end());
        for (const auto &pkg : sortedPackages) {
            circlePkgName += pkg + " ";
        }
        for (const auto &pkg: it) {
            if (pkgInfoMap.find(pkg) == pkgInfoMap.end()) {
                continue;
            }
            const auto &dirPath = pkgInfoMap[pkg]->packagePath;
            std::vector<std::string> files = GetAllFilesUnderCurrentPath(dirPath, CANGJIE_FILE_EXTENSION(), false);
            if (files.empty()) {
                continue;
            }
            ClearDiagnosticsForPkg(*pkgInfoMap[pkg]);
            for (const auto &file: files) {
                const auto &filePath = FileStore::NormalizePath(JoinPath(dirPath, file));
                DiagnosticToken dt;
                dt.category = LSP_ERROR_CODE;
                dt.code = LSP_ERROR_CODE;
                dt.message = "packages " + circlePkgName + "are in circular dependencies.";
                dt.range = {{0, 0, 0}, {0, 0, 1}};
                dt.severity = 1;
                dt.source = "Cangjie";
                callback->UpdateDiagnostic(filePath, dt);
            }
        }
    }
}

void CompilerCangjieProject::ReportCombinedCycles()
{
    auto pkgs = GetKeys(pkgInfoMap);
    for (auto pkg : pkgs) {
        std::string curModule = SplitFullPackage(pkg).first;
        if (curModule == pkg || !GetModuleCombined(curModule)) {
            continue;
        }
        auto dependencies = graph->GetDependencies(pkg);
        if (dependencies.find(curModule) == dependencies.end()) {
            continue;
        }
        std::string combinedCirclePkgName = curModule.append(" ").append(pkg);
        const auto &dirPath = pkgInfoMap[pkg]->packagePath;
        std::vector<std::string> files = GetAllFilesUnderCurrentPath(dirPath, CANGJIE_FILE_EXTENSION(), false);
        if (files.empty()) {
            continue;
        }
        ClearDiagnosticsForPkg(*pkgInfoMap[pkg]);
        std::ostringstream diagMessage;
        diagMessage << "packages " << combinedCirclePkgName
                    << " are in circular dependencies (because of combined module '"
                    << curModule << "').";
        for (const auto &file: files) {
            const auto &filePath = FileStore::NormalizePath(JoinPath(dirPath, file));
            DiagnosticToken dt;
            dt.category = LSP_ERROR_CODE;
            dt.code = LSP_ERROR_CODE;
            dt.message = diagMessage.str();
            dt.range = {{0, 0, 0}, {0, 0, 1}};
            dt.severity = 1;
            dt.source = "Cangjie";
            callback->UpdateDiagnostic(filePath, dt);
        }
    }
}

void CompilerCangjieProject::EmitDiagsOfFile(const std::string &filePath)
{
    std::vector<DiagnosticToken> diagnostics = callback->GetDiagsOfCurFile(filePath);
    callback->ReadyForDiagnostics(filePath, callback->GetVersionByFile(filePath), diagnostics);
}
// LCOV_EXCL_START
void CompilerCangjieProject::TarjanForSCC(SCCParam &sccParam, std::stack<std::string> &st, size_t &index,
                                          const std::string &pkgName, std::vector<std::vector<std::string>> &cycles)
{
    auto& dfn = sccParam.dfn;
    auto& low = sccParam.low;
    auto& inSt = sccParam.inSt;
    dfn[pkgName] = low[pkgName] = ++index;
    st.push(pkgName);
    inSt[pkgName] = true;

    if (!LSPCompilerInstance::dependentPackageMap.count(pkgName)) {
        return;
    }
    for (const auto& outEdge : LSPCompilerInstance::dependentPackageMap[pkgName].downstreamPkgs) {
        if (!dfn[outEdge]) {
            TarjanForSCC(sccParam, st, index, outEdge, cycles);
            low[pkgName] = low[pkgName] < low[outEdge] ? low[pkgName] : low[outEdge];
        } else if (inSt[outEdge]) {
            low[pkgName] = low[pkgName] < low[outEdge] ? low[pkgName] : low[outEdge];
        }
    }
    std::string tmp;
    if (low[pkgName] == dfn[pkgName]) {
        std::vector<std::string> infos;
        do {
            tmp = st.top();
            infos.push_back(tmp);
            st.pop();
            inSt[tmp] = false;
        } while (tmp != pkgName);
        if (infos.size() > 1) {
            cycles.push_back(infos);
        }
    }
}
// LCOV_EXCL_STOP
void CompilerCangjieProject::GetRealPath(std::string &path)
{
    if (!IsRelativePathByImported(path)) {
        return;
    }
    path = Normalize(path);
    std::string dirPath = PathWindowsToLinux(Normalize(GetDirPath(path)));
    if (pkgInfoMap.find(dirPath) != pkgInfoMap.end()) {
        std::string fileName = GetFileName(path);
        path = JoinPath(pkgInfoMap[dirPath]->packagePath, fileName);
    }
}

std::string CompilerCangjieProject::GetFilePathByID(const std::string &curFilePath, unsigned int fileID)
{
    std::string path = GetPathBySource(curFilePath, fileID);
    GetRealPath(path);
    return path;
}

std::string CompilerCangjieProject::GetFilePathByID(const Node &node, unsigned int fileID)
{
    std::string path = GetPathBySource(node, fileID);
    GetRealPath(path);
    return path;
}

void CompilerCangjieProject::CheckPackageNameByAbsName(const File &needCheckedFile, const std::string &fullPackageName,
    const std::unique_ptr<LSPCompilerInstance> &ci)
{
    ReportModuleNameConflict(needCheckedFile);
    std::string realPkgName = GetRealPackageName(fullPackageName);
    (void)CheckPackageModifier(needCheckedFile, realPkgName);

    // check whether the package name is reasonable.
    std::string expectedPkgName = moduleManager->GetExpectedPkgName(needCheckedFile);
    if (needCheckedFile.package == nullptr) {
        if (!expectedPkgName.empty() && expectedPkgName != DEFAULT_PACKAGE_NAME) {
            if (!pkgInfoMap.count(fullPackageName)) {
                return;
            }
            auto errPos = getPackageNameErrPos(needCheckedFile);
            ci->diag.DiagnoseRefactor(DiagKindRefactor::package_name_not_identical_lsp,
                errPos, expectedPkgName);
        }
        return;
    }

    std::string actualPkgName;
    for (auto const &prefix : needCheckedFile.package->prefixPaths) {
        actualPkgName += prefix + CONSTANTS::DOT();
    }
    actualPkgName += needCheckedFile.package->packageName;
    if (needCheckedFile.package->hasDoubleColon) {
        actualPkgName = needCheckedFile.package->GetPackageName();
    }
    if (actualPkgName != expectedPkgName) {
        auto errPos = getPackageNameErrPos(needCheckedFile);
        ci->diag.DiagnoseRefactor(DiagKindRefactor::package_name_not_identical_lsp,
            errPos, expectedPkgName);
    }
}

void CompilerCangjieProject::ReportModuleNameConflict(const File &file) const
{
    if (!moduleManager || !file.package || !FileUtil::FileExist(file.filePath)) {
        return;
    }
    ModuleNameConflict conflict;
    if (!moduleManager->GetModuleNameConflict(file.filePath, conflict)) {
        return;
    }

    DiagnosticToken diagnostic;
    diagnostic.category = LSP_ERROR_CODE;
    diagnostic.code = LSP_ERROR_CODE;
    diagnostic.message = "modules with name '" + conflict.moduleName +
        "' in dependency tree are conflicted. If existing dependency was updated in cjpm.toml then do `cjpm update`";
    diagnostic.range = {
        {file.package->begin.fileID, file.package->begin.line - 1, file.package->begin.column - 1},
        {file.package->end.fileID, file.package->end.line - 1, file.package->end.column - 1}
    };
    diagnostic.severity = 1;
    diagnostic.source = "Cangjie";
    callback->UpdateDiagnostic(file.filePath, diagnostic);
}

bool CompilerCangjieProject::CheckPackageModifier(const File &needCheckedFile, const std::string &fullPackageName)
{
    if (auto found = fullPackageName.rfind('.'); found != std::string::npos) {
        auto parentPkg = fullPackageName.substr(0, found);
        if (pkgToModMap.count(parentPkg) > 0) {
            auto parentMod = pkgToModMap.at(parentPkg);
            auto curMod = GetPackageSpecMod(needCheckedFile.package.get());
            if (curMod != Modifier::UNDEFINED && parentMod != Modifier::UNDEFINED &&
                static_cast<int>(parentMod) < static_cast<int>(curMod)) {
                DiagnosticToken dt;
                dt.category = LSP_ERROR_CODE;
                dt.code = LSP_ERROR_CODE;
                dt.message = "the access level of child package can't be higher than that of parent package";
                Position begin = {needCheckedFile.package->begin.fileID, needCheckedFile.package->begin.line - 1,
                                  needCheckedFile.package->begin.column - 1};
                Position end = {needCheckedFile.package->end.fileID, needCheckedFile.package->end.line - 1,
                                needCheckedFile.package->end.column - 1};
                dt.range = {begin, end};
                dt.severity = 1;
                dt.source = "Cangjie";
                callback->UpdateDiagnostic(needCheckedFile.filePath, dt);
                return false;
            }
        }
    }
    return true;
}

void CompilerCangjieProject::ValidateScriptDependencyImports(
    const std::unique_ptr<LSPCompilerInstance> &ci,
    const std::string &filePath)
{
    if (!ci || filePath.empty()) {
        return;
    }

    ClearScriptDependencyImportDiags(filePath);
    if (IsBuildScriptFile(filePath)) {
        return;
    }

    auto packages = ci->GetSourcePackages();
    if (packages.empty() || !packages[0]) {
        return;
    }

    for (const auto &package : packages) {
        if (!package) {
            continue;
        }
        if (ValidateScriptDependencyImportsInPackage(*package, filePath)) {
            return;
        }
    }
}

void CompilerCangjieProject::ClearScriptDependencyImportDiags(const std::string &filePath)
{
    for (const auto &diag : callback->GetDiagsOfCurFile(filePath)) {
        if (diag.code == SCRIPT_DEPENDENCY_IMPORT_ERROR_CODE) {
            callback->RemoveDiagnostic(filePath, diag);
        }
    }
}

bool CompilerCangjieProject::ValidateScriptDependencyImportsInPackage(
    const Package &package,
    const std::string &filePath)
{
    for (const auto &file : package.files) {
        if (!file || file->filePath != filePath || !file->curPackage) {
            continue;
        }
        ValidateScriptDependencyImportsInFile(*file, filePath);
        return true;
    }
    return false;
}

void CompilerCangjieProject::ValidateScriptDependencyImportsInFile(const File &file, const std::string &filePath)
{
    if (!file.curPackage) {
        return;
    }
    const auto curModule = GetModuleNameByFile(filePath, file.curPackage->fullPackageName);
    if (curModule.empty()) {
        return;
    }

    const auto normalDeps = GetOneModuleDeps(curModule, false);
    const auto buildDeps = GetOneModuleDeps(curModule, true);
    if (buildDeps.empty()) {
        return;
    }

    for (const auto &importSpec : file.imports) {
        if (importSpec && !importSpec->end.IsZero()) {
            ValidateScriptDependencyImportSpec(*importSpec, filePath, curModule, normalDeps, buildDeps);
        }
    }
}

void CompilerCangjieProject::ValidateScriptDependencyImportSpec(const ImportSpec &importSpec,
    const std::string &filePath, const std::string &curModule,
    const std::unordered_set<std::string> &normalDeps,
    const std::unordered_set<std::string> &buildDeps)
{
    for (const auto &importedModule : GetImportedModules(importSpec)) {
        if (importedModule.empty() || importedModule == curModule) {
            continue;
        }
        if (!buildDeps.count(importedModule) || normalDeps.count(importedModule)) {
            continue;
        }
        ReportScriptDependencyImport(filePath, importSpec, importedModule);
        break;
    }
}

void CompilerCangjieProject::ReportScriptDependencyImport(const std::string &filePath,
    const ImportSpec &importSpec, const std::string &importedModule)
{
    DiagnosticToken dt;
    dt.category = SCRIPT_DEPENDENCY_IMPORT_ERROR_CODE;
    dt.code = SCRIPT_DEPENDENCY_IMPORT_ERROR_CODE;
    dt.message = "module '" + importedModule
        + "' is declared in script-dependencies and can only be imported in build.cj";
    dt.range = {
        {importSpec.begin.fileID, importSpec.begin.line - 1, importSpec.begin.column - 1},
        {importSpec.end.fileID, importSpec.end.line - 1, importSpec.end.column - 1}
    };
    dt.severity = 1;
    dt.source = "Cangjie";
    callback->UpdateDiagnostic(filePath, dt);
}

std::optional<unsigned int> CompilerCangjieProject::GetFileID(const std::string &fileName)
{
    std::vector<std::string> cacheKeys = { GetCacheKeyForFile(fileName), GetFullPkgName(fileName),
        GetNotInSrcCacheKey(fileName) };
    for (size_t i = 0; i < cacheKeys.size(); ++i) {
        const auto &cacheKey = cacheKeys[i];
        if (cacheKey.empty() ||
            std::find(cacheKeys.begin(), cacheKeys.begin() + i, cacheKey) != cacheKeys.begin() + i ||
            !pLRUCache->HasCache(cacheKey) || !pLRUCache->Get(cacheKey)) {
            continue;
        }
        auto fileID = pLRUCache->Get(cacheKey)->GetSourceManager().TryGetFileID(fileName);
        if (fileID) {
            return fileID;
        }
        std::string absName = FileStore::NormalizePath(fileName);
        if (absName != fileName) {
            fileID = pLRUCache->Get(cacheKey)->GetSourceManager().TryGetFileID(absName);
            if (fileID) {
                return fileID;
            }
        }
    }
    return 0;
}

int CompilerCangjieProject::GetFileIDForCompete(const std::string &fileName)
{
    ArkAST *ast = GetArkAST(fileName);
    if (ast) {
        return ast->fileID;
    }
    return 0;
}

Callbacks* CompilerCangjieProject::GetCallback()
{
    return callback;
}

bool CompilerCangjieProject::FileHasSemaCache(const std::string &fileName)
{
    std::string cacheKey = GetCacheKeyForFile(fileName);
    if (cacheKey.empty() || !pLRUCache->HasCache(cacheKey) || !pLRUCache->Get(cacheKey)) {
        return false;
    }
    auto fileID = pLRUCache->Get(cacheKey)->GetSourceManager().TryGetFileID(fileName);
    if (fileID) {
        return true;
    }
    std::string absName = FileStore::NormalizePath(fileName);
    return absName != fileName && pLRUCache->Get(cacheKey)->GetSourceManager().TryGetFileID(absName).has_value();
}

bool CompilerCangjieProject::CheckNeedCompiler(const std::string &fileName)
{
    std::string cacheKey = GetCacheKeyForFile(fileName);
    if (cacheKey.empty()) {
        return false;
    }
    if (!cjoManager->CheckStatus({cacheKey}).empty()) {
        return true;
    }
    if (pkgInfoMap.find(cacheKey) != pkgInfoMap.end()) {
        return pkgInfoMap[cacheKey]->needReCompile;
    }
    if (pkgInfoMapNotInSrc.find(cacheKey) != pkgInfoMapNotInSrc.end()) {
        return pkgInfoMapNotInSrc[cacheKey]->needReCompile;
    }
    return false;
}

bool CompilerCangjieProject::PkgHasSemaCache(const std::string &pkgName)
{
    return pLRUCache->HasCache(pkgName);
}

std::string CompilerCangjieProject::GetPathBySource(const std::string& fileName, unsigned int id)
{
    std::vector<std::string> cacheKeys = { GetCacheKeyForFile(fileName), GetFullPkgName(fileName),
        GetNotInSrcCacheKey(fileName) };
    for (size_t i = 0; i < cacheKeys.size(); ++i) {
        const auto &cacheKey = cacheKeys[i];
        if (cacheKey.empty() ||
            std::find(cacheKeys.begin(), cacheKeys.begin() + i, cacheKey) != cacheKeys.begin() + i ||
            !pLRUCache->HasCache(cacheKey) || !pLRUCache->Get(cacheKey)) {
            continue;
        }
        std::string path = pLRUCache->Get(cacheKey)->GetSourceManager().GetSource(id).path;
        GetRealPath(path);
        return path;
    }
    return "";
}

std::string CompilerCangjieProject::GetPathBySource(const Node &node, unsigned int id)
{
    auto fileNode = dynamic_cast<const File*>(&node);
    if (fileNode == nullptr && node.curFile == nullptr) {
        return "";
    }
    std::string path = fileNode == nullptr ? node.curFile->filePath : fileNode->filePath;
    std::vector<std::string> cacheKeys = { GetCacheKeyForFile(path), GetPkgNameFromNode(&node),
        GetNotInSrcCacheKey(path) };
    for (size_t i = 0; i < cacheKeys.size(); ++i) {
        const auto &cacheKey = cacheKeys[i];
        if (cacheKey.empty() ||
            std::find(cacheKeys.begin(), cacheKeys.begin() + i, cacheKey) != cacheKeys.begin() + i ||
            !pLRUCache->HasCache(cacheKey) || !pLRUCache->Get(cacheKey)) {
            continue;
        }
        path = pLRUCache->Get(cacheKey)->GetSourceManager().GetSource(id).path;
        GetRealPath(path);
        return path;
    }
    return "";
}

void CompilerCangjieProject::ClearParseCache(const std::string &actionName)
{
    if (actionName == "Completion") {
        packageInstanceCacheForComplete.reset();
        fileCacheForComplete.clear();
    } else if (actionName == "SignatureHelp") {
        packageInstanceCacheForSignatureHelp.reset();
        fileCacheForSignatureHelp.clear();
    }
}

std::vector<std::string> CompilerCangjieProject::GetMacroLibs() const
{
    return macroLibs;
}

std::string CompilerCangjieProject::GetCjc() const
{
    return cjcPath;
}

std::string CompilerCangjieProject::GetCompatVersion() const
{
    return compatVersion;
}

std::unordered_map<std::string, std::string> CompilerCangjieProject::GetConditionCompile(
    const std::string &packageName, const std::string &moduleName) const
{
    if (singlePackageCondition.find(packageName) != singlePackageCondition.end()) {
        return singlePackageCondition.at(packageName);
    }
    if (moduleCondition.find(moduleName) != moduleCondition.end()) {
        return moduleCondition.at(moduleName);
    }
    return passedWhenKeyValue;
}

std::unordered_map<std::string, std::string> CompilerCangjieProject::GetConditionCompile() const
{
    return passedWhenKeyValue;
}

std::vector<std::string> CompilerCangjieProject::GetConditionCompilePaths() const
{
    return passedWhenCfgPaths;
}

void CompilerCangjieProject::GetDiagCurEditFile(const std::string &file)
{
    std::vector<DiagnosticToken> diagnostics = callback->GetDiagsOfCurFile(file);
    int64_t version = callback->GetVersionByFile(file);
    callback->ReadyForDiagnostics(file, version, diagnostics);
}

void CompilerCangjieProject::StoreAllPackagesCache()
{
    for (const auto &pkgInfo : pkgInfoMap) {
        StorePackageCache(pkgInfo.first);
    }
}
// LCOV_EXCL_START
void CompilerCangjieProject::StorePackageCache(const std::string& pkgName)
{
    if (!useDB) {
        std::string sourceCodePath = GetPathFromPkg(pkgName);
        if (sourceCodePath.empty()) {
            sourceCodePath = pkgName;
        }
        auto shardIdentifier = Digest(sourceCodePath);
        auto shard = lsp::IndexFileOut();
        shard.symbols = &memIndex->pkgSymsMap[pkgName];
        shard.refs = &memIndex->pkgRefsMap[pkgName];
        shard.relations = &memIndex->pkgRelationsMap[pkgName];
        shard.extends = &memIndex->pkgExtendsMap[pkgName];
        shard.crossSymbols = &memIndex->pkgCrossSymsMap[pkgName];
        shard.reExportSymbols = &memIndex->pkgReExportSymsMap[pkgName];
        cacheManager->StoreIndexShard(pkgName, shardIdentifier, shard);
    }
    auto cjoData = cjoManager->GetData(pkgName);
    if (cjoData != nullptr) {
        cacheManager->Store(pkgName, Digest(GetPathFromPkg(pkgName)), *cjoData);
    }
}
// LCOV_EXCL_STOP
void CompilerCangjieProject::BuildIndex(const std::unique_ptr<LSPCompilerInstance> &ci, bool isFullCompilation)
{
    (void)isFullCompilation;
    auto packages = ci->GetSourcePackages();
    if (!packages[0] || !ci->typeManager) {
        return;
    }
    std::string curPkgName = ci->pkgNameForPath;
    if (pkgInfoMap.find(curPkgName) == pkgInfoMap.end()) {
        return;
    }
    std::string pkgPath = pkgInfoMap[curPkgName]->packagePath;
    std::map<std::string, std::unique_ptr<ArkAST>> astMap;
    std::map<int, std::vector<std::string>> fileMap;
    for (auto pkg : ci->GetSourcePackages()) {
        if (pkg->files.empty()) {
            continue;
        }
        // if pkg->files[0]->filePath is a dir file we need dirPath is pkgForPath
        std::string dirPath = Normalize(GetDirPath(pkg->files[0]->filePath));
        if (GetFileExtension(pkg->files[0]->filePath) != "cj") {
            dirPath = Normalize(pkg->files[0]->filePath);
        }

        for (auto &file : pkg->files) {
            if (!file || !file->curPackage) {
                continue;
            }
            auto filePath = file->filePath;
            if (!IsUnderPath(pkgPath, filePath)) {
                continue;
            }
            // filePath maybe a dir not a file
            if (GetFileExtension(filePath) != "cj") { continue; }
            LowFileName(filePath);
            std::string contents;

            {
                std::lock_guard<std::mutex> lock(pkgInfoMap[curPkgName]->pkgInfoMutex);
                contents = pkgInfoMap[curPkgName]->bufferCache[filePath];
            }

            std::pair<std::string, std::string> paths = {filePath, contents};
            auto arkAST = std::make_unique<ArkAST>(paths, file.get(), ci->diag, packageInstanceCache[dirPath].get(),
                                                   &ci->GetSourceManager());
            std::string absName = FileStore::NormalizePath(filePath);
            std::string moduleName = SplitFullPackage(curPkgName).first;
            auto id = GetFileIdForDB(absName);
            std::vector<std::string> fileInfo;
            fileInfo.emplace_back(absName);
            fileInfo.emplace_back(curPkgName);
            fileInfo.emplace_back(moduleName);
            auto digest = Digest(absName);
            fileInfo.emplace_back(digest);
            fileMap.insert(std::make_pair(id, fileInfo));
            auto fileId = ci->GetSourceManager().TryGetFileID(absName);
            if (fileId) {
                arkAST->fileID = fileId.value_or(0);
            }
            {
                std::unique_lock<std::recursive_mutex> lock(fileCacheMtx);
                astMap[absName] = std::move(arkAST);
            }
        }
    }

    // Need to rebuild index
    lsp::SymbolCollector sc = lsp::SymbolCollector(*ci->typeManager, *ci->importManager, false);
    sc.SetArkAstMap(std::move(astMap));
    sc.Build(*packages[0], pkgPath);
    if (useDB) {
        auto shard = lsp::IndexFileOut();
        shard.symbols = sc.GetSymbolMap();
        shard.refs = sc.GetReferenceMap();
        shard.relations = sc.GetRelations();
        shard.extends = sc.GetSymbolExtendMap();
        shard.crossSymbols = sc.GetCrossSymbolMap();
        shard.reExportSymbols = sc.GetReExportSymbolMap();
        backgroundIndexDb->UpdateFile(fileMap);
        backgroundIndexDb->Update(curPkgName, shard);
    } else {
        // Merge index to memory
        std::unique_lock<std::mutex> indexLock(indexMtx);
        (void) memIndex->pkgSymsMap.insert_or_assign(curPkgName, *sc.GetSymbolMap());
        (void) memIndex->pkgRefsMap.insert_or_assign(curPkgName, *sc.GetReferenceMap());
        (void) memIndex->pkgRelationsMap.insert_or_assign(curPkgName, *sc.GetRelations());
        (void) memIndex->pkgExtendsMap.insert_or_assign(curPkgName, *sc.GetSymbolExtendMap());
        (void) memIndex->pkgCrossSymsMap.insert_or_assign(curPkgName, *sc.GetCrossSymbolMap());
        (void) memIndex->pkgReExportSymsMap.insert_or_assign(curPkgName, *sc.GetReExportSymbolMap());
        indexLock.unlock();
    }

    unusedSymbolsAnalyzedFileSet.clear();

#ifndef TEST_FLAG
    // Store the indexs and astdata
    if (isFullCompilation) {
        auto needStoreCache = MessageHeaderEndOfLine::GetIsDeveco()
                                  ? ci->diag.GetErrorCount() == 0
                                  : (ci->diag.GetErrorCount() == 0 && ci->macroExpandSuccess);
        if (needStoreCache) {
            StorePackageCache(curPkgName);
        }
        Trace::Log(curPkgName, "error count: ", ci->diag.GetErrorCount());
    }
#endif
}

void CompilerCangjieProject::UpdateOnDisk(const std::string &path)
{
    auto found = pathToFullPkgName.find(FileUtil::GetDirPath(path));
    if (found == pathToFullPkgName.end()) {
        return;
    }
    std::string pkgName = found->second;
    cacheManager->Store(pkgName, Digest(GetPathFromPkg(pkgName)), LSPCompilerInstance::astDataMap[pkgName].first);
}

Position CompilerCangjieProject::getPackageNameErrPos(const File &file) const
{
    // packagePos not exist return file.begin
    if (!file.package || file.package->packagePos.IsZero()) {
        return file.begin;
    }
    // packageNamePos not exist return packagePos
    return file.package->packageName.Begin().IsZero() ? file.package->packagePos : file.package->packageName.Begin();
}

std::string CompilerCangjieProject::Denoising(std::string candidate)
{
    return realPkgToFullPkgName.count(candidate) ? candidate : "";
}

ark::Modifier CompilerCangjieProject::GetPackageSpecMod(Node *node)
{
    if (!node) {
        return ark::Modifier::UNDEFINED;
    }
    if (node->TestAttr(Attribute::PUBLIC)) {
        return ark::Modifier::PUBLIC;
    } else if (node->TestAttr(Attribute::PROTECTED)) {
        return ark::Modifier::PROTECTED;
    } else if (node->TestAttr(Attribute::INTERNAL)) {
        return ark::Modifier::INTERNAL;
    } else if (node->TestAttr(Attribute::PRIVATE)) {
        return ark::Modifier::PRIVATE;
    }
    return ark::Modifier::UNDEFINED;
}

bool CompilerCangjieProject::IsVisibleForPackage(const std::string &curPkgName, const std::string &importPkgName)
{
    std::string realPkgName = GetRealPackageName(importPkgName);
    auto found = pkgToModMap.find(realPkgName);
    if (found == pkgToModMap.end()) {
        return false;
    }
    auto importModifer = pkgToModMap[realPkgName];
    auto relation = ::GetPkgRelation(curPkgName, realPkgName);
    return importModifer == Modifier::PUBLIC ||
           (importModifer == Modifier::PROTECTED && relation != PkgRelation::NONE) ||
           (importModifer == Modifier::INTERNAL && relation == PkgRelation::CHILD);
}

bool CompilerCangjieProject::IsCurModuleCjoDep(const std::string &curModule, const std::string &fullPkgName)
{
    for (auto &allCjoDeps : LSPCompilerInstance::usrCjoFileCacheMap) {
        if (curModule != allCjoDeps.first) {
            continue;
        }
        for (auto &cjoDep : allCjoDeps.second) {
            if (cjoDep.first == fullPkgName) {
                return true;
            }
        }
    }
    return false;
}

void CompilerCangjieProject::BuildIndexFromCjo()
{
    auto pi = std::make_unique<PkgInfo>("", "", "", callback);
    auto ci =
        std::make_unique<LSPCompilerInstance>(callback, *pi->compilerInvocation, GetDiagnosticEngine(),
            "dummy", moduleManager);
    // Align with cjc ImportPackages: UpdateSearchPath so deps like flatbuffers.cjo under
    // $CANGJIE_HOME/third_party/flatbuffers/modules can be resolved when loading std.ast.
    const auto libPathName = ci->invocation.globalOptions.GetCangjieLibTargetPathName();
    if (!modulesHome.empty() && !libPathName.empty()) {
        auto cangjieModules = JoinPath(JoinPath(modulesHome, "modules"), libPathName);
        ci->importManager->UpdateSearchPath(cangjieModules);
    }
    ci->IndexCjoToManager(cjoManager, graph);
    std::map<int, std::vector<std::string>> fileMap;
    for (const auto &cjoPath : ci->cjoPathSet) {
        std::string cjoName = FileUtil::GetFileNameWithoutExtension(cjoPath);
        auto cjoPkg = ci->importManager->LoadPackageFromCjo(cjoName, cjoPath);
        if (!cjoPkg) {
            continue;
        }
        auto cjoPkgName = cjoPkg->fullPackageName;
        pkgToModMap.insert_or_assign(cjoPkgName, GetModifilerByAccessLevel(cjoPkg->accessible));
        bool toUpdateDB = true;
        std::string digest;
        if (useDB) {
            auto cjoID = GetFileIdForDB(cjoPath);
            digest = DigestForCjo(cjoPath);
            std::string old_digest = backgroundIndexDb->GetFileDigest(cjoID);
            if (digest != old_digest) {
                std::vector<std::string> cjoInfo;
                std::string emptyStr;
                cjoInfo.emplace_back(cjoPkgName);
                cjoInfo.emplace_back(emptyStr);
                cjoInfo.emplace_back(emptyStr);
                cjoInfo.emplace_back(digest);
                fileMap.insert(std::make_pair(cjoID, cjoInfo));
            } else {
                toUpdateDB = false;
          }
        }
        lsp::SymbolCollector sc = lsp::SymbolCollector(*ci->typeManager, *ci->importManager, true);
        if (!useDB || (useDB && toUpdateDB)) {
            Trace::Log("build for cjo:", cjoPkgName);
            sc.Build(*cjoPkg);
        }
        if (useDB && toUpdateDB) {
            for (auto sym: *sc.GetSymbolMap()) {
                auto id = GetFileIdForDB(sym.location.fileUri);
                if (fileMap.find(id) == fileMap.end()) {
                    std::vector<std::string> fileInfo;
                    fileInfo.emplace_back(sym.location.fileUri);
                    fileInfo.emplace_back(cjoPkgName);
                    fileInfo.emplace_back(sym.curModule);
                    fileInfo.emplace_back(digest);
                    fileMap.insert(std::make_pair(id, fileInfo));
                }
            }
            (void) memIndex->pkgSymsMap.insert_or_assign(cjoPkgName, *sc.GetSymbolMap());
            (void) memIndex->pkgRefsMap.insert_or_assign(cjoPkgName, *sc.GetReferenceMap());
            (void) memIndex->pkgRelationsMap.insert_or_assign(cjoPkgName, *sc.GetRelations());
            (void) memIndex->pkgExtendsMap.insert_or_assign(cjoPkgName, *sc.GetSymbolExtendMap());
            (void) memIndex->pkgCrossSymsMap.insert_or_assign(cjoPkgName, *sc.GetCrossSymbolMap());
            (void) memIndex->pkgReExportSymsMap.insert_or_assign(cjoPkgName, *sc.GetReExportSymbolMap());
        } else if (!useDB) {
            // Merge index to memory
            (void) memIndex->pkgSymsMap.insert_or_assign(cjoPkgName, *sc.GetSymbolMap());
            (void) memIndex->pkgRefsMap.insert_or_assign(cjoPkgName, *sc.GetReferenceMap());
            (void) memIndex->pkgRelationsMap.insert_or_assign(cjoPkgName, *sc.GetRelations());
            (void) memIndex->pkgExtendsMap.insert_or_assign(cjoPkgName, *sc.GetSymbolExtendMap());
            (void) memIndex->pkgCrossSymsMap.insert_or_assign(cjoPkgName, *sc.GetCrossSymbolMap());
            (void) memIndex->pkgReExportSymsMap.insert_or_assign(cjoPkgName, *sc.GetReExportSymbolMap());
        }
    }
    if (useDB) {
        Trace::Log("UpdateAll Start");
        backgroundIndexDb->UpdateAll(fileMap, std::move(memIndex));
        Trace::Log("UpdateAll End");
    }
}
// LCOV_EXCL_START
void CompilerCangjieProject::BuildIndexFromCache(const std::string &package) {
        std::string sourceCodePath = GetPathFromPkg(package);
        if (sourceCodePath.empty()) {
            sourceCodePath = package;
        }
        std::string shardIdentifier = Digest(sourceCodePath);
        auto indexCache = cacheManager->LoadIndexShard(package, shardIdentifier);
        if (!indexCache.has_value()) {
            return;
        }
        {
            std::unique_lock<std::mutex> indexLock(mtx);
            (void) memIndex->pkgSymsMap.insert_or_assign(package, indexCache->get()->symbols);
            (void) memIndex->pkgRefsMap.insert_or_assign(package, indexCache->get()->refs);
            (void) memIndex->pkgRelationsMap.insert_or_assign(package, indexCache->get()->relations);
            (void) memIndex->pkgExtendsMap.insert_or_assign(package, indexCache->get()->extends);
            (void) memIndex->pkgCrossSymsMap.insert_or_assign(package, indexCache->get()->crossSymbols);
            (void) memIndex->pkgReExportSymsMap.insert_or_assign(package, indexCache->get()->reExportSymbols);
        }
}
// LCOV_EXCL_STOP
std::unordered_set<std::string> CompilerCangjieProject::GetOneModuleDeps(
    const std::string &curModule,
    bool includeScriptRequire)
{
    std::unordered_set<std::string> res;
    auto &requireMap = includeScriptRequire
        ? moduleManager->requireAllPackagesInBuild : moduleManager->requireAllPackages;
    auto found = requireMap.find(curModule);
    if (found != requireMap.end()) {
        return found->second;
    }
    return res;
}

std::unordered_set<std::string> CompilerCangjieProject::GetOneModuleDirectDeps(
    const std::string &curModule,
    bool includeScriptRequire)
{
    std::unordered_set<std::string> res;
    if (!includeScriptRequire) {
        auto found = moduleManager->requirePackages.find(curModule);
        if (found != moduleManager->requirePackages.end()) {
            return found->second;
        }
        return res;
    }
    if (!curModule.empty()) {
        (void)res.insert(curModule);
    }
    auto scriptFound = moduleManager->scriptRequirePackages.find(curModule);
    if (scriptFound != moduleManager->scriptRequirePackages.end()) {
        res.insert(scriptFound->second.begin(), scriptFound->second.end());
    }
    return res;
}

std::string CompilerCangjieProject::GetModuleNameByFile(const std::string &filePath, const std::string &pkgName)
{
    if (moduleManager && moduleManager->IsBuildScriptFile(filePath)) {
        return moduleManager->GetProjectModuleName();
    }
    if (moduleManager && !filePath.empty()) {
        // Use the configured module when package declarations disagree.
        auto [fileKind, modulePath] = GetCangjieFileKind(filePath);
        if (fileKind == CangjieFileKind::IN_OLD_PACKAGE || fileKind == CangjieFileKind::IN_NEW_PACKAGE) {
            auto module = moduleManager->moduleInfoMap.find(modulePath);
            if (module != moduleManager->moduleInfoMap.end() && !module->second.moduleName.empty()) {
                return module->second.moduleName;
            }
        }
    }
    std::string fullPkgName = pkgName.empty() ? GetFullPkgName(filePath) : pkgName;
    fullPkgName = GetRealPackageName(fullPkgName);
    if (fullPkgName.empty()) {
        return "";
    }
    return SplitFullPackage(fullPkgName).first;
}

bool CompilerCangjieProject::IsBuildScriptFile(const std::string &filePath) const
{
    return moduleManager && moduleManager->IsBuildScriptFile(filePath);
}

bool CompilerCangjieProject::GetModuleCombined(const std::string &curModule)
{
    auto found = moduleManager->combinedMap.find(curModule);
    if (found != moduleManager->combinedMap.end()) {
        return found->second;
    }
    return false;
}

bool CompilerCangjieProject::IsCombinedSym(const std::string &curModule, const std::string &curPkg,
    const std::string &symPkg)
{
    bool isCombinedModule = GetModuleCombined(curModule);
    bool isRootPkg = curModule == curPkg;
    return isCombinedModule && symPkg == curModule && !isRootPkg;
}


void CompilerCangjieProject::UpdateFileStatusInCI(const std::string& pkgName, const std::string& file,
    CompilerInstance::SrcCodeChangeState state)
{
    // Update file status in CI for parse
    // Currently, only CHANGED state is updated in CI
    if (CIForComplete && CIForComplete->pkgNameForPath == pkgName) {
        std::lock_guard lock(CIForComplete->fileStatusLock);
        CIForComplete->fileStatus[file] = state;
    }

    if (CIForSignatureHelp && CIForSignatureHelp->pkgNameForPath == pkgName) {
        std::lock_guard lock(CIForSignatureHelp->fileStatusLock);
        CIForSignatureHelp->fileStatus[file] = state;
    }
}

std::unique_ptr<DiagnosticEngine> CompilerCangjieProject::GetDiagnosticEngine()
{
    auto diag = std::make_unique<DiagnosticEngine>();
    std::unique_ptr<LSPDiagObserver> diagObserver = std::make_unique<LSPDiagObserver>(callback, *diag);
    diag->RegisterHandler(std::move(diagObserver));
    return diag;
}

bool CompilerCangjieProject::IsCommonSpecificPkg(const std::string &realPkgName)
{
    if (realPkgToFullPkgName.find(realPkgName) == realPkgToFullPkgName.end()) {
        return false;
    }
    std::string fullPackageName = *realPkgToFullPkgName[realPkgName].begin();
    if (pkgInfoMap.find(fullPackageName) == pkgInfoMap.end()) {
        return false;
    }
    std::string modulePath = pkgInfoMap[fullPackageName]->modulePath;
    if (moduleManager->moduleInfoMap.find(modulePath) == moduleManager->moduleInfoMap.end()) {
        return false;
    }
    return moduleManager->moduleInfoMap[modulePath].isCommonSpecificModule;
}

std::vector<std::string> CompilerCangjieProject::GetCommonSpecificSourceSetGraph(const std::string &pkgName)
{
    std::vector<std::string> graph;
    std::string realPkgName = GetRealPackageName(pkgName);
    if (realPkgToFullPkgName.find(realPkgName) == realPkgToFullPkgName.end()) {
        return graph;
    }
    std::string fullPackageName = *realPkgToFullPkgName[realPkgName].begin();
    if (pkgInfoMap.find(fullPackageName) == pkgInfoMap.end()) {
        return graph;
    }
    std::string modulePath = pkgInfoMap[fullPackageName]->modulePath;
    if (moduleManager->moduleInfoMap.find(modulePath) == moduleManager->moduleInfoMap.end()) {
        return graph;
    }
    const auto &moduleInfo = moduleManager->moduleInfoMap[modulePath];
    for (const auto &sourceSetName : moduleInfo.sourceSetNames) {
        std::string fullName = sourceSetName + "-" + pkgName;
        if (pkgInfoMap.find(fullName) == pkgInfoMap.end()) {
            continue;
        }
        graph.push_back(sourceSetName);
    }
    return graph;
}

PkgType CompilerCangjieProject::GetPkgType(const std::string &modulePath, const std::string &path)
{
    if (moduleManager->moduleInfoMap.find(modulePath) == moduleManager->moduleInfoMap.end()) {
        return PkgType::NORMAL;
    }
    const auto &moduleInfo = moduleManager->moduleInfoMap[modulePath];
    if (!moduleInfo.isCommonSpecificModule) {
        return PkgType::NORMAL;
    }
    const std::string &commonPkgSourcePath = GetModuleSrcPath(moduleInfo.modulePath);
    const std::string &targetPkgSourcePath = GetModuleSrcPath(moduleInfo.modulePath, path);
    if (commonPkgSourcePath == targetPkgSourcePath) {
        return PkgType::COMMON;
    }
    return PkgType::SPECIFIC;
}

std::string CompilerCangjieProject::GetSourceSetNameByPath(const std::string &path)
{
    std::string realPath = FileStore::NormalizePath(path);
    if (!moduleManager) {
        return "";
    }
    for (const auto &item : moduleManager->moduleInfoMap) {
        for (const auto &[sourceSetPath, sourceSetName] : item.second.sourceSetNameByPath) {
            if (!sourceSetPath.empty() && IsUnderPath(sourceSetPath, realPath, true)) {
                return sourceSetName;
            }
        }
    }
    return "";
}

std::string CompilerCangjieProject::GetUpStreamSourceSetName(const std::string &fullPackageName)
{
    if (pkgInfoMap.find(fullPackageName) == pkgInfoMap.end()) {
        return "";
    }
    std::string curSourceSetName = GetCurSourceSetName(fullPackageName);
    if (curSourceSetName.empty()) {
        return "";
    }
    std::string realPackageName = GetRealPackageName(fullPackageName);
    std::vector<std::string> sourceSetNames = GetCommonSpecificSourceSetGraph(realPackageName);
    if (sourceSetNames.empty()) {
        return "";
    }
    for (size_t i = sourceSetNames.size() - 1; i > 0; i--) {
        if (sourceSetNames[i] == curSourceSetName && i > 0) {
            return sourceSetNames[i - 1];
        }
    }
    return "";
}

std::string CompilerCangjieProject::GetFinalDownStreamFullPkgName(const std::string &pkgName)
{
    if (pkgInfoMap.find(pkgName) != pkgInfoMap.end() && pkgInfoMap[pkgName]->pkgType == PkgType::NORMAL) {
        return pkgName;
    }
    std::string realPkgName = GetRealPackageName(pkgName);
    if (realPkgToFullPkgName.find(realPkgName) == realPkgToFullPkgName.end()) {
        return pkgName;
    }
    std::vector<std::string> sourceSetGraph = GetCommonSpecificSourceSetGraph(realPkgName);
    for (int i = static_cast<int>(sourceSetGraph.size()) - 1; i >= 0; i--) {
        std::string sourceSetName = sourceSetGraph[i];
        std::string finalDownStreamFullPkgName = sourceSetName + "-" + realPkgName;
        if (pkgInfoMap.find(finalDownStreamFullPkgName) != pkgInfoMap.end()) {
            return finalDownStreamFullPkgName;
        }
    }
    return pkgName;
}

std::string CompilerCangjieProject::GetCurSourceSetName(const std::string& fullPackageName) {
    size_t dashPos = fullPackageName.find('-');
    if (dashPos == std::string::npos) {
        return "";
    }
    return fullPackageName.substr(0, dashPos);
}

std::string CompilerCangjieProject::GetRealPackageName(const std::string& fullPackageName) {
    size_t dashPos = fullPackageName.find('-');
    if (dashPos == std::string::npos) {
        return fullPackageName;
    }
    return fullPackageName.substr(dashPos + 1);
}

void CompilerCangjieProject::AnalyzeUnusedSymbolsForFile(
    const std::string& filePath,
    const Cangjie::AST::File& astFile,
    const Cangjie::AST::Package& package)
{
    if (unusedSymbolsAnalyzedFileSet.count(filePath) != 0) {
        return;
    }

    callback->RemoveUnusedDiagsOfCurFile(filePath);

    auto* index = GetIndex();
    if (index) {
        std::string pkgName = GetFullPkgName(filePath);
        auto unusedDiags = UnusedSymbolDiag::Analyze(*index, pkgName, filePath, &package);
        for (auto& diag : unusedDiags) {
            callback->UpdateDiagnostic(filePath, diag);
        }
    }

    auto localDiags = UnusedSymbolDiag::AnalyzeLocalSymbols(
        astFile, const_cast<Cangjie::AST::Package&>(package), index);
    for (auto& diag : localDiags) {
        callback->UpdateDiagnostic(filePath, diag);
    }

    (void)unusedSymbolsAnalyzedFileSet.insert(filePath);
}

std::vector<std::string> CompilerCangjieProject::GetFilesInPkgByPkgInfo(const std::string &pkgPath) const
{
    std::vector<std::string> ret;
    if (pathToFullPkgName.find(pkgPath) == pathToFullPkgName.end()) {
        return ret;
    }
    std::string pkgName = pathToFullPkgName.at(pkgPath);
    auto it = pkgInfoMap.find(pkgName);
    if (it == pkgInfoMap.end()) {
        return ret;
    }
    auto& pkgInfo = it->second;
    if (!pkgInfo) {
        return ret;
    }
    std::lock_guard<std::mutex> lock(pkgInfo->pkgInfoMutex);
    for (auto& item: pkgInfo->bufferCache) {
        ret.push_back(item.first);
    }
    return ret;
}

std::vector<std::string> CompilerCangjieProject::GetAllFilesUnderPathRecursive(const std::string &path,
    bool isDelete) const
{
    std::vector<std::string> allFiles;
    if (!CheckIsDirectory(path, isDelete)) {
        return allFiles;
    }
    for (auto& item: pathToFullPkgName) {
        if (item.first.rfind(path, 0) == 0) {
            auto files = GetFilesInPkgByPkgInfo(item.first);
            allFiles.insert(allFiles.end(),
                std::make_move_iterator(files.begin()), std::make_move_iterator(files.end()));
        }
    }
    return allFiles;
}
} // namespace ark

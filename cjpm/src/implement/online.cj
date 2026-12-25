// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

package cjpm.implement

import std.fs.*
import cjpm.config.*

func freshGitPathDep(depInfo: DepInfo, globalConfig: GlobalConfig): Unit {
    if (depInfo.isPathDep()) {
        let (url, commitId) = globalConfig.gitStack.top() ?? ("", "")
        if (!url.isEmpty() && url != "repository") {
            depInfo.path = Option.None
            depInfo.git = url
            depInfo.commitId = commitId
            depInfo.pathDepInGit = true
        }
    }
    return
}

func getDepPath(name: String, depInfo: DepInfo, prePath: String, globalConfig: GlobalConfig): (Bool, Bool, String) {
    var depPath: String = ""
    var isOnlineDep: Bool = false
    if (depInfo.isCenterRepoDep()) {
        let (loadFlag, sourcePath) = processRepoDependencyModule(name, depInfo.version.getOrThrow(), prePath)
        if (!loadFlag) {
            return (false, false, "")
        }
        depPath = sourcePath
        isOnlineDep = true
        globalConfig.gitStack.push(("repository", ""))
    } else {
        depPath = depInfo.path ?? if (let Some((path, commit, _)) <- downloadGitDep(name, depInfo)) {
            depInfo.commitId = commit
            isOnlineDep = true
            globalConfig.gitStack.push((depInfo.git.getOrDefault({=> ""}), commit))
            path
        } else {
            eprintln("Error: failed to retrieve git dependency ${name}")
            return (false, false, "")
        }
    }
    return (true, isOnlineDep, depPath)
}

func checkGitWorkspace(url: String, dependencyPath: String, targetCommit: String, gitStoragePath: Path):
    ?(String, String, Bool) {
    let tomlInfo: TomlInfo = loadModuleFile(dependencyPath) ?? return (dependencyPath, targetCommit, false)
    if (tomlInfo.isWorkSpaceConfig) {
        let workspaceGitPath = prepareGitCachePath(gitStoragePath, "workspace-${url.hashCode()}", targetCommit, url) ??
            return None
        if (!directoryExists(workspaceGitPath)) {
            try {
                Directory.create(workspaceGitPath, recursive: true)
                rename(dependencyPath, to: workspaceGitPath, overwrite: true)
            } catch (e: Exception) {
                eprintln(e.message)
                eprintln("Error: failed to move workspace from git '${url}")
                return Option.None
            }
        }
        deleteDirectory(dependencyPath)
        clearGitInstallTemp(Path(dependencyPath).parent)
        return (workspaceGitPath, targetCommit, true)
    }
    return (dependencyPath, targetCommit, false)
}

// Other installations may still be using this directory. Only remove it when empty.
func clearGitInstallTemp(dir: Path): Unit {
    if (dir.fileName == ".git-install-temp") {
        try {
            remove(dir, recursive: false)
        } catch (_: FSException) {
            // A non-empty temporary directory must be preserved.
        }
    }
}

func gitInstallPath(url: String, commit: String): ?String {
    let parts = url.replace("\\", "/").split("/", removeEmpty: true)
    let last = if (parts.isEmpty()) { "" } else { parts[parts.size - 1] }
    // The scp-style Git address may have no slash between the host and repository.
    let file = if (last.startsWith("git@") && last.contains(":")) { last.split(":")[1] } else { last }
    let name = file.split(".")[0]
    if (name.isEmpty() || name.trimAscii() != name || name.contains(":")) {
        eprintln("Error: invalid repository name for Git installation")
        return None
    }
    return prepareGitCachePath(getGitStoragePath(), name, commit, url)
}

func setGitRoot(installConfig: InstallConfig): Bool {
    if (installConfig.verbose) {
        println("cjpm install: installing module from '${installConfig.gitConfig.url}'")
    }
    var gitModule: DepInfo = DepInfo()
    gitModule.git = installConfig.gitConfig.url
    if (!installConfig.gitConfig.branch.isEmpty()) {
        gitModule.branch = installConfig.gitConfig.branch
    }
    if (!installConfig.gitConfig.tag.isEmpty()) {
        gitModule.tag = installConfig.gitConfig.tag
    }
    if (!installConfig.gitConfig.commitId.isEmpty()) {
        gitModule.commitId = installConfig.gitConfig.commitId
    }
    if (let Some((path, _, isWorkspace)) <- downloadGitDep(".git-install-temp", gitModule)) {
        if (isWorkspace) {
            installConfig.globalConfig.rootPath = getCanonicalPath(path)
            installConfig.globalConfig.targetDir = getPath(installConfig.globalConfig.rootPath, TARGET)
            return true
        }
        let newPath = gitInstallPath(installConfig.gitConfig.url, Path(path).fileName) ?? return false
        if (!deleteDirectory(newPath) || !createDirectory(newPath)) {
            return false
        }
        try {
            rename(path, to: newPath, overwrite: true)
        } catch (e: Exception) {
            eprintln(e.message)
            eprintln("Error: failed to move ${path}")
            return false
        }
        clearGitInstallTemp(Path(path).parent)
        installConfig.globalConfig.rootPath = getCanonicalPath(newPath)
        if (!fileExists(getPath(installConfig.globalConfig.rootPath, CONFIG_FILE_NAME))) {
            eprintln("Error: there is no valid cjpm config in --git ${installConfig.gitConfig.url}")
            return false
        }
        installConfig.globalConfig.targetDir = getPath(installConfig.globalConfig.rootPath, TARGET)

        return true
    }
    return false
}

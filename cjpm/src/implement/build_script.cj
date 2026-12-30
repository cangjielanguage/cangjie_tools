// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

package cjpm.implement

import std.collection.*
import std.fs.*
import std.env.*
import std.regex.Regex
import cjpm.config.*
import cjpm.util.Result

public func runScript(scriptConfig: ScriptConfig, step: BuildScriptStep, command: String): Bool {
    if (scriptConfig.isEmpty()) {
        return true
    }

    if (step == Pre && !scriptConfig.isRelocated && !buildScriptExe(scriptConfig)) {
        return false
    }

    let commandArg = "${step}-${command}"

    return runScriptExe(scriptConfig, commandArg)
}

public func makeScriptConfigByToml(rootPath: String, modulePath: String, tomlInfo: TomlInfo, debug: Bool,
    verbose: Bool, cross: Bool): Option<ScriptConfig> {
    var scriptConfig: ScriptConfig = ScriptConfig()
    if (!fileExists(Path(modulePath).join(BUILD_SCRIPT_NAME))) {
        if (fileExists(Path(modulePath).join(BUILD_SCRIPT_NAME).toString() + ".bak")) {
            scriptConfig.isRelocated = true
        } else {
            return scriptConfig
        }
    }

    let (flag, errlog) = tomlInfo.isCompatible()
    if (!flag) {
        eprintln("Error: ${errlog} at ${Path(modulePath).join(CONFIG_FILE_NAME).toString()}")
        return Option.None
    }
    var moduleName: String = WORKSPACE_NAME
    if (!tomlInfo.pkg.organization.isEmpty() && !tomlInfo.pkg.name.contains("::")) {
        tomlInfo.pkg.name = tomlInfo.pkg.organization + "::" + tomlInfo.pkg.name
    }

    if (tomlInfo.isPkgConfig) {
        if (tomlInfo.pkg.name.contains("::")) {
            if (!organizationCheck(tomlInfo.pkg.organization, Path(modulePath).join(CONFIG_FILE_NAME).toString()) &&
                !nameCheck(tomlInfo.pkg.name.removePrefix(tomlInfo.pkg.organization + "::"),
                    Path(modulePath).join(CONFIG_FILE_NAME).toString())) {
                return Option.None
            }
            moduleName = tomlInfo.pkg.name.split("::")[1]
        } else {
            if (!nameCheck(tomlInfo.pkg.name, Path(modulePath).join(CONFIG_FILE_NAME).toString())) {
                return Option.None
            }
            moduleName = tomlInfo.pkg.name
        }
    }

    // targetDirectory is prepared here
    scriptConfig.isVerbose = verbose
    scriptConfig.moduleName = moduleName
    scriptConfig.modulePath = getCanonicalPath(modulePath)
    var srcDir = tomlInfo.pkg.srcDir.value
    scriptConfig.moduleSrcPath = getPath(scriptConfig.modulePath, replaceEnvVars(srcDir))
    scriptConfig.scriptPath = Path(scriptConfig.modulePath).join(BUILD_SCRIPT_NAME).toString()

    var targetPath: Path = Path(getCanonicalPath(rootPath)).join(BUILD_SCRIPT_DIR)
    var targetName: String = targetConfigName
    if (cross) {
        targetPath = targetPath.join(crossCompileTarget)
        targetName = crossCompileTarget
        scriptConfig.isCrossCompile = true
    }
    if (debug) {
        targetPath = targetPath.join("debug")
        scriptConfig.isDebug = true
    } else {
        targetPath = targetPath.join("release")
    }
    scriptConfig.scriptDep = tomlInfo.getBuildDependencies(modulePath, targetName, debug) ?? return Option.None
    if (!tomlInfo.isPkgConfig) {
        scriptConfig.scriptTargetDir = targetPath.join(moduleName).toString()
    } else {
        scriptConfig.scriptTargetDir = targetPath.join(swapOrgName(tomlInfo.pkg.name)).toString()
    }

    scriptConfig.scriptExe = Path(scriptConfig.scriptTargetDir).join("bin").join(BUILD_SCRIPT_OUTPUT).toString()
    scriptConfig.scriptHash = Path(scriptConfig.scriptTargetDir).join("bin").join(BUILD_SCRIPT_CACHE).toString()
    scriptConfig.scriptLog = Path(scriptConfig.scriptTargetDir).join("bin").join(BUILD_SCRIPT_LOG).toString()

    return scriptConfig
}

public func makeScriptConfig(modulePath: String, debug: Bool, verbose: Bool, cross: Bool): Option<ScriptConfig> {
    let absoluteModulePath: String = getCanonicalPath(modulePath)
    if (!safeCheck(absoluteModulePath, modulePath)) {
        return Option.None
    }

    if (!fileExists(Path(modulePath).join(BUILD_SCRIPT_NAME)) &&
        !fileExists(Path(modulePath).join(BUILD_SCRIPT_NAME).toString() + ".bak")) {
        return ScriptConfig()
    }

    let tomlInfo: TomlInfo = loadModuleFile(modulePath) ?? return Option.None
    let configScriptFileDir = getScriptDirValue(tomlInfo)
    var scriptPath: String = getScriptDirectory(DIR_CURRENT, modulePath, configScriptFileDir, true) ??
        return ScriptConfig()

    return makeScriptConfigByToml(scriptPath, modulePath, tomlInfo, debug, verbose, cross)
}

func runScriptExe(scriptConfig: ScriptConfig, commandArg: String): Bool {
    var cmd = ""
    var exePath = ""
    let envBuilder: EnvironmentBuilder
    if (RUN_SCRIPT_CMD_MAP.contains(scriptConfig.moduleName)) {
        (cmd, exePath, envBuilder) = RUN_SCRIPT_CMD_MAP[scriptConfig.moduleName]
        if (scriptConfig.isVerbose) {
            println("${cmd} ${commandArg}")
        }
    } else {
        exePath = scriptConfig.scriptExe
        envBuilder = getEnvBuilder(scriptConfig.scriptLdPath)
        let originalEnv = getVariables()
        if (scriptConfig.isVerbose) {
            cmd = "Run build script: ${getCmdStr(envBuilder.asCliStrings(originalEnv), exePath, ArrayList<String>())}"
            println("${cmd} ${commandArg}")
        }
        RUN_SCRIPT_CMD_MAP.add(scriptConfig.moduleName, (cmd, exePath, envBuilder))
    }
    let (flag, outInfo, errInfo) = execWithOutput(exePath, ArrayList<String>([commandArg]), envBuilder: envBuilder,
        workingDirectory: Path(scriptConfig.modulePath), spawnForScript: true)
    let output: String = errInfo + outInfo
    try {
        File.appendTo(scriptConfig.scriptLog, output.toArray())
    } catch (_: Exception) {
        eprintln("Error: failed to generate log file ${scriptConfig.scriptLog}")
        return false
    }
    if (!flag) {
        eprintln(errInfo)
        eprintln("Error: failed to run build script in path ${scriptConfig.modulePath} by operation " +
            "'${commandArg}', output is redirected into ${scriptConfig.scriptLog}")
        return false
    }

    return true
}

public func runMultiScriptPost(globalConfig: GlobalConfig): Bool {
    globalConfig.scriptList.reverse()
    for (scriptConfig in globalConfig.scriptList) {
        if (!runScript(scriptConfig, Post, globalConfig.resolveType)) {
            return false
        }
    }
    return true
}

// Script resolution runs before normal resolution; merge its metadata at the existing lock write.
let resolvedScriptDeps = HashMap<String, HashMap<String, DepInfo>>()

func getDepPath(modulePath: String, depName: String, depInfo: DepInfo): Option<String> {
    if (let Some(depPath) <- depInfo.path) {
        return getPath(modulePath, depPath)
    }
    if (depInfo.isCenterRepoDep() && let Some(version) <- depInfo.version) {
        return "${modulePath}${SCRIPT_DEPENDENCIES_MARK}${depName}-${version}"
    }
    if (let Some((path, commit, _)) <- downloadGitDep(depName, depInfo)) {
        depInfo.commitId = commit
        return resolveScriptModulePath(depName, path)
    }
    eprintln("Error: failed to retrieve git dependency ${depName}")
    return None
}

private func resolveScriptModulePath(depName: String, path: String): Option<String> {
    let manifest = loadModuleFile(path) ?? return None
    if (!manifest.isWorkSpaceConfig) {
        return getCanonicalPath(path)
    }
    let member = searchModuleFromWorkspace(manifest, depName, path)
    if (member.isEmpty()) {
        eprintln("Error: the member module '${depName}' does not exist in the workspace of '${path}'")
        return None
    }
    return member
}

// Keep the declaration as the source of truth. The lock may only supply a compatible pin.
private func applyScriptPin(name: String, declared: DepInfo, locked: DepInfo): Unit {
    if (declared.isGitDep() && locked.isGitDep() && !locked.isPathDep()) {
        let (_, error) = locked.isAlternative(declared)
        if (error.isEmpty()) {
            declared.commitId = declared.commitId ?? locked.commitId
            return
        }
    } else if (declared.isCenterRepoDep() && locked.isCenterRepoDep() &&
        let Some(requirement) <- declared.version && let Some(version) <- locked.version) {
        try {
            if (Regex(REGEXP_VERSION).matches(version) && RequireVersion(name, requirement).isMatchWith(version)) {
                declared.version = version
                return
            }
        } catch (_: Exception) {
            eprintln("Warning: ignoring invalid locked version for script dependency '${name}'")
            return
        }
    } else if (declared.isPathDep() && declared.path == locked.path) {
        return
    }
    eprintln("Warning: ignoring incompatible lock entry for script dependency '${name}'")
}

func getScriptDeps(scriptConfig: ScriptConfig): HashMap<String, DepInfo> {
    let deps = scriptConfig.scriptDep
    if (deps.isEmpty()) {
        return deps
    }
    let (loadFlag, lockFile) = loadLockFile(scriptConfig.modulePath)
    if (loadFlag) {
        for ((name, declared) in deps) {
            if (let Some(locked) <- lockFile.scripts.get(name)) {
                applyScriptPin(name, declared, locked)
            }
        }
    }
    return deps
}

func writeScriptLock(rootPath: String, scriptDeps: HashMap<String, DepInfo>): Bool {
    if (scriptDeps.isEmpty()) {
        resolvedScriptDeps[getCanonicalPath(rootPath)] = HashMap<String, DepInfo>()
        return true
    }

    let deps = resolvedScriptDeps[getCanonicalPath(rootPath)]
    for ((name, dep) in scriptDeps) {
        if (dep.isGitDep()) {
            let resolved = deps[name]
            dep.version = resolved.version
            dep.dependencies = resolved.dependencies
            dep.source = gitLockSource(dep)
            deps[name] = dep
        }
    }
    deps.removeIf {_, v => v.path.isSome()}

    return true
}

func buildScriptExe(scriptConfig: ScriptConfig): Bool {
    let crossCompileBackup: String = crossCompileTarget
    crossCompileTarget = ""

    /*
     * The compatibility target version applies to the main build only: neither the build.cj body
     * nor its script-dependencies are compiled with '--compat-version' (design doc 3.3.1).
     * Neutralize the value while the script scenario builds, so that dependency compilation
     * (appendCommandOptions) and dependency scanning (scanDependency / scanCjoInfo /
     * getScriptDepLink) run without the option, consistently with the body of build.cj.
     */
    let compatVersionBackup: String = compatVersion
    compatVersion = ""

    let buildConfig = BuildConfig()
    let scriptDeps = getScriptDeps(scriptConfig)
    if (!scriptDeps.isEmpty()) {
        var depPathList: ArrayList<String> = ArrayList<String>()
        for ((depName, depInfo) in scriptDeps) {
            let depPath: String = getDepPath(scriptConfig.modulePath, depName, depInfo) ?? return false
            depPathList.add(depPath)
        }

        buildConfig.isVerbose = scriptConfig.isVerbose
        buildConfig.isIncremental = true
        buildConfig.isDebug = scriptConfig.isDebug
        buildConfig.targetDir = Path(scriptConfig.scriptTargetDir).join("libs").toString()

        buildConfig.globalConfig.isVerbose = buildConfig.isVerbose
        buildConfig.globalConfig.isIncremental = true
        buildConfig.globalConfig.rootPath = scriptConfig.modulePath
        buildConfig.globalConfig.resolveType = RESOLVE_BUILD

        let tomlInfo: TomlInfo = TomlInfo()
        tomlInfo.isWorkSpaceConfig = true
        tomlInfo.isPkgConfig = false
        tomlInfo.workspace.members.add(all: depPathList)

        let commonInfoCache: CommonInfo = COMMON_INFO
        COMMON_INFO = CommonInfo()
        if (!doBuild(tomlInfo, buildConfig, isScriptDep: true)) {
            return false
        }
        COMMON_INFO = commonInfoCache
        scriptConfig.scriptLdPath.add(all: buildConfig.globalConfig.ldPath)
    }

    crossCompileTarget = crossCompileBackup

    if (!makeScriptExe(scriptConfig, buildConfig)) {
        return false
    }

    // change name of build.cj
    if (checkParentDir(scriptConfig.moduleSrcPath, scriptConfig.scriptPath) && !relocateScript(scriptConfig)) {
        return false
    }

    compatVersion = compatVersionBackup

    return writeScriptLock(scriptConfig.modulePath, scriptDeps)
}

func relocateScript(scriptConfig: ScriptConfig): Bool {
    try {
        rename(scriptConfig.scriptPath, to: scriptConfig.scriptPath.removeSuffix("build.cj") + "build.cj.bak",
            overwrite: true)
        RELOCATED_SCRIPT_MAP.add(scriptConfig.scriptPath)
        scriptConfig.isRelocated = true
    } catch (e: Exception) {
        eprintln(e.message)
        eprintln("Error: failed to backup build.cj")
        return false
    }

    return true
}

func getScriptDepLink(modulePath: String, buildConfig: BuildConfig): Option<ArrayList<String>> {
    let res = scanDependency(Path(modulePath))
        .inspectErr { e => eprintln(e) }
        .ok ?? return None

    var allPackageSet: HashSet<String> = HashSet<String>(buildConfig.packageList.all)
    var requires: HashSet<String> = HashSet<String>()
    for (fullName in res.dependencies where !fullName.isStdlibPackage) {
        for (importInfo in fullName.importsList) {
            if (!importInfo.fileImported.endsWith(PATH_SPLIT_CHAR + BUILD_SCRIPT_NAME)) {
                continue
            }
            if (allPackageSet.contains(fullName.orPkgName)) {
                requires.add(fullName.orPkgName)
            } else if (allPackageSet.contains(fullName.packageName)) {
                requires.add(fullName.packageName)
            } else {
                eprintln("Error: dependency ${fullName.packageName} is not compiled")
                return Option.None
            }
        }
    }

    let target = if (buildConfig.isCrossCompile) { targetConfigName } else { crossCompileTarget }
    let compileTask: CompileTask = CompileTask(
        id: TaskId.BuildScriptCompile,
        fullName: "build-script",
        targetDir: buildConfig.globalConfig.targetDir,
        isCrossCompile: buildConfig.isCrossCompile,
        target: target,
        outputType: Exe,
        isDebug: buildConfig.isDebug,
        isCov: buildConfig.isCov,
        mockSupported: buildConfig.mockSupported,
    )
    buildConfig.requiresMap.add(compileTask.fullName, requires)
    return getDepLinkCommand(compileTask, buildConfig)
}

func getEnvBuilder(ldPath: HashSet<String>): EnvironmentBuilder {
    let envBuilder = EnvironmentBuilder()
    envBuilder.prepend(LD_PATH, ldPath)
    envBuilder.prepend(LD_PATH, getExtraRuntimePaths())
    return envBuilder
}

func getCompileArgs(scriptConfig: ScriptConfig, buildConfig: BuildConfig): Option<(EnvironmentBuilder, ArrayList<String>)> {
    var cmd: String = "\"${scriptConfig.scriptPath}\""
    for (p in buildConfig.globalConfig.cjPathList) {
        if (directoryExists(p)) {
            cmd += " --import-path=${p}"
        }
    }
    cmd += " -o ${scriptConfig.scriptExe}"
    if (scriptConfig.isCrossCompile) {
        cmd += " --cfg=\"target=${crossCompileTarget}\""
    } else {
        cmd += " --cfg=\"target=${targetConfigName}\""
    }
    var depLinkList: ArrayList<String> = getScriptDepLink(scriptConfig.modulePath, buildConfig) ?? return Option.None
    if (!depLinkList.isEmpty()) {
        cmd += " ${String.join(depLinkList.toArray(), delimiter: " ")} "
    }
    let envBuilder = getEnvBuilder(scriptConfig.scriptLdPath)
    let originalEnv = getVariables()
 	let cmdArgs = extractOptionByString(cmd)
    if (scriptConfig.isVerbose) {
        println("Compiling build script of `${scriptConfig.moduleName}`: ${getCmdStr(envBuilder.asCliStrings(originalEnv), COMPILE_TOOL, cmdArgs)}")
    }

    return (envBuilder, cmdArgs)
}

func getScriptIncremental(scriptConfig: ScriptConfig): String {
    var res: String = ""
    if (!directoryExists(scriptConfig.scriptTargetDir) || !fileExists(scriptConfig.scriptExe)) {
        return ""
    }
    try {
        if (fileExists(scriptConfig.scriptPath)) {
            res += String.fromUtf8(File.readFrom(scriptConfig.scriptPath))
        } else if (fileExists(scriptConfig.scriptPath + ".bak")) {
            res += String.fromUtf8(File.readFrom(scriptConfig.scriptPath + ".bak"))
        }
        res += FileInfo(scriptConfig.scriptExe).lastModificationTime.toUnixTimeStamp().toSeconds().toString()
    } catch (e: Exception) {
        eprintln(e.message)
        eprintln("Warning: file error in ${scriptConfig.scriptTargetDir}, cannot generate hash code, rebuild build.cj")
        return ""
    }
    return res.hashCode().toString()
}

func isRebuild(scriptConfig: ScriptConfig, buildConfig: BuildConfig): Bool {
    if (buildConfig.isRebuild) {
        return true
    }

    if (!fileExists(scriptConfig.scriptHash)) {
        return true
    }

    let preHash = String.fromUtf8(File.readFrom(scriptConfig.scriptHash))
    let curHash: String = getScriptIncremental(scriptConfig)

    return preHash != curHash
}

func makeScriptExe(scriptConfig: ScriptConfig, buildConfig: BuildConfig): Bool {
    if (!isRebuild(scriptConfig, buildConfig)) {
        return true
    }

    if (!createDirectory(Path(scriptConfig.scriptTargetDir).join("bin").toString())) {
        return false
    }

    let (envBuilder, args) = getCompileArgs(scriptConfig, buildConfig) ?? return false
    let (flag, outInfo, errInfo) = execWithOutput(COMPILE_TOOL, args,
        envBuilder: envBuilder, spawnForScript: true)

    if (!outInfo.isEmpty()) {
        println(outInfo)
    }
    if (!flag) {
        eprintln(errInfo)
        eprintln("Error: failed to build script ${scriptConfig.scriptPath}")
        return false
    }

    try {
        File.writeTo(scriptConfig.scriptHash, getScriptIncremental(scriptConfig).toArray())
    } catch (e: Exception) {
        eprintln(e.message)
        eprintln("Error: failed to generate ${BUILD_SCRIPT_CACHE}")
        return false
    }

    return true
}

// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

package cjpm.implement

import std.collection.*
import std.time.*
import std.convert.*
import std.env.*
import std.fs.*

import stdx.encoding.json.*
import stdx.serialization.serialization.*

import cjpm.config.*
import cjpm.util.*

public let FIXED_SUBPACKAGE = HashSet<String>()
let MAX_CJC_JOBS: Int64 = 999999999

// Command build implement.
public func doBuild(tomlInfo: TomlInfo, buildConfig: BuildConfig, isScriptDep!: Bool = false,
    rootTomlDocument!: ?ModuleTomlDocument = None): Bool {
    // check top-level build-related configuration
    if (!checkBuildConfiguration(tomlInfo, buildConfig)) {
        return false
    }

    let curResolveData: ModuleResolve = generateResolveData(buildConfig, tomlInfo, isScriptDep,
        rootTomlDocument: rootTomlDocument) ?? return false

    // record '.cjpm-history' file at originTargetPath
    let resolveString = curResolveData.serialize().toJson().toJsonString()
    let historyFile = Path(buildConfig.originTargetPath).join(HISTORY_FILE_NAME).toString()
    if (!createAndWriteFile(historyFile, resolveString)) {
        return false
    }

    (buildConfig.globalConfig.targetDir, buildConfig.globalConfig.nativeDir) = setFinalTargetDirectory(
        buildConfig.globalConfig, buildConfig.isCrossCompile, buildConfig.isDebug, buildConfig.mockSupported)
    prepareBuild(buildConfig, curResolveData)
    keepPkgVisibilityPkgCheck(buildConfig)
    appendNativeData(buildConfig, curResolveData)

    if (buildConfig.globalConfig.isAnalysisCompilePerformance) {
        let performanceDir = Path(buildConfig.globalConfig.targetDir).join(COMPILE_PERFORMANCE_DIR).toString()
        deleteDirectory(performanceDir)
        if (!createDirectory(performanceDir)) {
            return false
        }
        // A non-empty path indicates that the performance directory was successfully initialized.
        buildConfig.globalConfig.compilePerformanceTargetDir = performanceDir
    }

    let (ldPath, cLibLinkMap, crossCLibLinkMap, cjPathList) = configureModuleResolveData(
        buildConfig.globalConfig.targetDir, buildConfig.globalConfig.nativeDir, curResolveData,
        macroDep: buildConfig.pkgRequireByMacro)
    buildConfig.globalConfig.cLibLinkMap = cLibLinkMap.clone()
    buildConfig.globalConfig.crossCLibLinkMap = crossCLibLinkMap.clone()
    buildConfig.globalConfig.ldPath.add(all: ldPath)
    buildConfig.globalConfig.cjPathList.add(all: cjPathList)

    // Create the bin directory.
    let binDirectory = Path(buildConfig.globalConfig.targetDir).join(BIN).toString()
    if (!createDirectory(binDirectory)) {
        return false
    }

    if (!hasRealOption(buildConfig.customizedOption, curResolveData.resolves)) {
        return false
    }

    if (!startBuild(buildConfig, curResolveData)) {
        return false
    }

    if (!buildConfig.globalConfig.isTest && buildConfig.globalConfig.isVerbose && buildConfig.packageList.exe.size > 0) {
        println("   Finished `build` profile compilation")
        println("   Executable files at `${Path(buildConfig.globalConfig.targetDir).join(BIN)}`")
    }

    if (buildConfig.globalConfig.isSkipScript) {
        return true
    }

    if (!runMultiScriptPost(buildConfig.globalConfig)) {
        return false
    }

    return isScriptDep || runScript(buildConfig.scriptConfig, Post, "build")
}

// Check top-level build-related configuration
func checkBuildConfiguration(tomlInfo: TomlInfo, buildConfig: BuildConfig): Bool {
    // check cjc-jobs
    if (let Some(cjcJobs) <- tomlInfo.profile.build.cjcJobs) {
        if (tomlInfo.profile.build.heuristic) {
            eprintln("Error: cannot configure both 'profile.build.cjc-jobs' and " +
                "'profile.build.enable-heuristic-parallelism' at the same time " +
                "in '${Path(buildConfig.globalConfig.modulePath).join(CONFIG_FILE_NAME).toString()}'")
            return false
        }
        if ((cjcJobs <= 0) || (cjcJobs > MAX_CJC_JOBS)) {
            eprintln("Error: field 'profile.build.cjc-jobs' requires a positive integer argument in (0, ${MAX_CJC_JOBS}] " +
                "in '${Path(buildConfig.globalConfig.modulePath).join(CONFIG_FILE_NAME).toString()}'")
            return false
        }
        buildConfig.cjcJobs = CjcParallelConfig.Specific(cjcJobs)
    } else if (tomlInfo.profile.build.heuristic) {
        buildConfig.cjcJobs = CjcParallelConfig.Heuristic
    }

    return true
}

func recordCjpmBuildStartTime(tomlInfo: TomlInfo) {
    if (tomlInfo.profile.build.analysisCompilePerformance) {
        let cjpmCommand: String = String.join(getCommandLine(), delimiter:" ")
        COMMAND_CACHE.add(CommandInfo("cjpm", cjpmCommand))
        SHOW_CACHE.add(PkgInfo("cjpm", "B", DateTime.now().toUnixTimeStamp().toMilliseconds()))
        memProcess = addMemoryProcess()
    }
}

func recordCjpmBuildEndTime(tomlInfo: TomlInfo, path: String) {
    if (tomlInfo.profile.build.analysisCompilePerformance) {
        // Sampling starts before build validation, so stop it even if the build failed early.
        memProcess.cancel()
        memProcess.get()
        // Early failure may leave the output path empty; skip writing statistics in that case.
        if (path.isEmpty()) {
            return
        }
        var cjpmEndTime = DateTime.now().toUnixTimeStamp().toMilliseconds()
        SHOW_CACHE.add(PkgInfo("cjpm", "E", cjpmEndTime))
        CJPM_COMPILE_INFO.add(cjpmEndTime.toString(),getCoreCompilerMemInfo())
        addCompileCost(path)
    }
}

// Command build implement.
public func doBuild(buildConfig: BuildConfig): Bool {
    let tomlInfo: TomlInfo = loadModuleFile(buildConfig.globalConfig.rootPath) ?? return false
    recordCjpmBuildStartTime(tomlInfo)
    let buildRes = doBuild(tomlInfo, buildConfig, isScriptDep: false)
    recordCjpmBuildEndTime(tomlInfo, buildConfig.globalConfig.compilePerformanceTargetDir)
    return buildRes
}

// Build command entry point. Parse once; dependency resolution creates its own mutable config from the document.
public func doTopLevelBuild(buildConfig: BuildConfig): Bool {
    let document = loadModuleDocument(buildConfig.globalConfig.rootPath) ?? return false
    let tomlInfo = document.toTomlInfo() ?? return false
    state.setExperimental(tomlInfo.profile.isExperimental)
    recordCjpmBuildStartTime(tomlInfo)
    let buildRes = doBuild(tomlInfo, buildConfig, isScriptDep: false, rootTomlDocument: document)
    recordCjpmBuildEndTime(tomlInfo, buildConfig.globalConfig.compilePerformanceTargetDir)
    return buildRes
}

public func getGlobalFolderPath(): Path {
    let path = GLOBAL_CJPM_CONFIG_DIR

    if (!directoryExists(path.toString())) {
        try {
            Directory.create(path)
        } catch (e: Exception) {
            eprintln("Error: can't create global cjpm config folder(${path}).")
        }
    }
    canonicalize(path)
}

func hasRealOption(cmdOption: HashSet<String>, resolves: ArrayList<ResolveItem>): Bool {
    if (cmdOption.size == 0) {
        return true
    }

    let optionSet = HashSet<String>()
    for (res in resolves) {
        optionSet.add(all: res.customizedOption.keys())
    }

    for (v in cmdOption) {
        if (!optionSet.contains(v)) {
            eprintln("Error: can not find the customized key '${v}' in all cjpm.toml")
            return false
        }
    }
    return true
}

func prepareBuildTargetDir(buildConfig: BuildConfig, tomlInfo: TomlInfo): Bool {
    if (!replaceEnvforTargetDir(tomlInfo, Path(buildConfig.globalConfig.rootPath).join(CONFIG_FILE_NAME).toString())) {
        return false
    }
    var configFileDir: String
    if (tomlInfo.isPkgConfig) {
        configFileDir = tomlInfo.pkg.targetDir
        buildConfig.curModuleName = tomlInfo.pkg.name
    } else {
        configFileDir = tomlInfo.workspace.targetDir
    }

    buildConfig.globalConfig.targetDir = getOriginTargetDirectory(buildConfig.globalConfig.targetDir,
        buildConfig.globalConfig.rootPath, buildConfig.targetDir, configFileDir, true) ??
        return false
    buildConfig.globalConfig.originDir = buildConfig.globalConfig.targetDir
    buildConfig.originTargetPath = buildConfig.globalConfig.targetDir
    return true
}

// Resolve dependencies and generate .cjpm-history file.
func generateResolveData(buildConfig: BuildConfig, tomlInfo: TomlInfo, isScriptDep: Bool,
    rootTomlDocument!: ?ModuleTomlDocument = None): Option<ModuleResolve> {
    if (!prepareBuildTargetDir(buildConfig, tomlInfo)) {
        return Option<ModuleResolve>.None
    }
    if (!replaceEnvforScriptDir(tomlInfo, Path(buildConfig.globalConfig.rootPath))) {
        return Option<ModuleResolve>.None
    }

    if (!buildConfig.globalConfig.isSkipScript && !isScriptDep) {
        let configScriptFileDir = getScriptDirValue(tomlInfo)
        buildConfig.globalConfig.scriptDir = getScriptDirectory(buildConfig.globalConfig.scriptDir,
            buildConfig.globalConfig.rootPath, configScriptFileDir, true) ??
            return Option<ModuleResolve>.None
        let scriptConfig: ScriptConfig = makeScriptConfigByToml(buildConfig.globalConfig.scriptDir,
            buildConfig.globalConfig.rootPath, tomlInfo, buildConfig.isDebug, buildConfig.isVerbose,
            buildConfig.isCrossCompile) ?? return Option.None
        if (buildConfig.globalConfig.isInstall) {
            if (!runScript(scriptConfig, Pre, "install")) {
                return Option<ModuleResolve>.None
            }
        }
        if (!runScript(scriptConfig, Pre, "build")) {
            return Option<ModuleResolve>.None
        }
        buildConfig.scriptConfig = scriptConfig
    }

    if (!checkForWorkspace(buildConfig.globalConfig.rootPath, tomlInfo, buildConfig.memberModule,
        options: WorkspaceCheckOptions(isDebug: buildConfig.isDebug, isTest: buildConfig.globalConfig.isTest,
            checkWorkspaceDir: !isScriptDep))) {
        return Option<ModuleResolve>.None
    }
    if (buildConfig.isInstall && !COMMON_INFO.inWorkspace && tomlInfo.pkg.outputType != Exe) {
        eprintln("Error: output-type in " +
            "${Path(buildConfig.globalConfig.rootPath).join(CONFIG_FILE_NAME).toString()} " +
            "must be '${Exe}' for cjpm install")
        return Option<ModuleResolve>.None
    }

    return getResolveData(buildConfig, tomlInfo, isScriptDep, rootTomlDocument: rootTomlDocument)
}

func handleCompilePipelineParallel(buildConfig: BuildConfig, tomlInfo: TomlInfo): Bool {
    if (tomlInfo.profile.build.compilePipelineParallel) {
        if (!supportCompilePipelineParallel()) {
            eprintln("Error: field 'compile-pipeline-parallel' is only supported on Linux/macOS/Windows")
            return false
        }
        if (resolveLtoCombineBuildMode(buildConfig).usesLto) {
            warnLtoDisablesCompilePipelineParallel()
        } else if (!state.isExperimental) {
            eprintln("Warning: cjpm won't apply pipeline optimization to the build process when field 'profile.experimental' is not true")
        } else {
            buildConfig.isCompilePipelineParallel = true
        }
    }
    true
}

func getResolveData(buildConfig: BuildConfig, tomlInfo: TomlInfo, isScriptDep: Bool,
    rootTomlDocument!: ?ModuleTomlDocument = None): Option<ModuleResolve> {
    buildConfig.globalConfig.customizedOption = buildConfig.customizedOption
    buildConfig.globalConfig.isForScript = isScriptDep
    // Use the same build-root LTO setting for dependency validation and compiler configuration.
    let (dm, flag, _) = resolve(buildConfig.globalConfig, isScriptDep: isScriptDep,
        rootTomlDocument: rootTomlDocument, buildRootHasLto: isLtoConfiguredInToml(tomlInfo))
    if (!flag) {
        return Option<ModuleResolve>.None
    }
    buildConfig.jsonInformation = dm.jsonMap
    buildConfig.globalConfig.scriptList = dm.globalConfig.scriptList
    buildConfig.globalConfig.overrideCompileOption = dm.globalConfig.overrideCompileOption
    buildConfig.globalConfig.nativeOverrideOption = dm.globalConfig.nativeOverrideOption

    if (!configureLtoAndCombineBuild(buildConfig, tomlInfo)) {
        return Option<ModuleResolve>.None
    }

    if (tomlInfo.profile.build.analysisCompilePerformance) {
        buildConfig.globalConfig.isAnalysisCompilePerformance = true
    }

    if (tomlInfo.profile.build.incremental) {
        buildConfig.isIncremental = true
    }

    if (!handleCompilePipelineParallel(buildConfig, tomlInfo)) {
        return Option<ModuleResolve>.None
    }

    let ltoCombineMode = resolveLtoCombineBuildMode(buildConfig)
    // Resolve the entry root's output type once before assigning types to the project packages.
    let projectOutputType = resolveProjectCombineOutputType(buildConfig, tomlInfo) ?? return None
    let resolves = ArrayList<ResolveItem>()
    let superPkgList = ArrayList<SuperPackageConfig>()
    for (k in dm.readyPkgs) {
        var pkg = dm.packageDepMap[k]
        if (let Some(v) <- pkg.superPkgCfg) {
            superPkgList.add(v)
        }
        if (ltoCombineMode.usesProjectCombine) {
            // Project lto-combine: root must not be imported; output types set in lto_combine_state.cj.
            if (!validateProjectCombineRootDependency(buildConfig, k, pkg.requires)) {
                return Option<ModuleResolve>.None
            }
            applyProjectCombinePackageOutputType(buildConfig, k, pkg, projectOutputType)
        }
        resolves.add(dm.packageDepMap[k])
    }
    buildConfig.binDepMap = dm.binDepMap
    buildConfig.crossBinDepMap = dm.crossBinDepMap
    buildConfig.targetMacroMods = dm.targetMacroMods
    buildConfig.targetMacroPkgs = dm.targetMacroPkgs
    buildConfig.superPkgMap = dm.superPkgMap
    buildConfig.superPkgSubMap = dm.superPkgSubMap
    return ModuleResolve(
        resolves: resolves,
        binDeps: dm.binDepMap,
        crossBinDeps: dm.crossBinDepMap
    )
}

func setFinalTargetDirectory(globalConfig: GlobalConfig, isCrossCompile: Bool, isDebug: Bool, isMock: Bool): (String,
    String) {
    var targetDir = globalConfig.targetDir
    var nativeDir = targetDir
    if (isCrossCompile) {
        targetDir = Path(targetDir).join(crossCompileTarget).toString()
    }

    if (isMock) {
        targetDir = Path(targetDir).join(MOCK).toString()
        nativeDir = Path(nativeDir).join(MOCK).toString()
    }

    if (isDebug) {
        nativeDir = Path(nativeDir).join(DEBUG).toString()
        targetDir = Path(targetDir).join(DEBUG).toString()
    } else {
        nativeDir = Path(nativeDir).join(RELEASE).toString()
        targetDir = Path(targetDir).join(RELEASE).toString()
    }

    // Set CANGJIE_PATH variable.
    if (nativeDir != targetDir) {
        globalConfig.cjPathList.add(nativeDir)
    }
    globalConfig.cjPathList.add(targetDir)

    return (targetDir, nativeDir)
}

// Record package information in buildConfig.
func prepareBuild(buildConfig: BuildConfig, curResolveData: ModuleResolve): Unit {
    for (r in curResolveData.resolves) {
        buildConfig.requiresMap[r.fullName] = r.requires
        buildConfig.resolveItemMap[r.fullName] = r
    }

    buildConfig.packageList = PackageList(curResolveData.resolves)

    for ((_, deps) in curResolveData.binDeps) {
        for ((fullName, info) in deps.packageRequires) {
            if (!buildConfig.requiresMap.contains(fullName)) {
                buildConfig.requiresMap[fullName] = info.requires
            }
        }
    }

    for (fullName in buildConfig.packageList.macros) {
        buildConfig.pkgRequireByMacro.add(all: getDepSet(fullName, buildConfig))
    }

    for ((_, deps) in curResolveData.crossBinDeps) {
        for ((fullName, info) in deps.packageRequires) {
            if (!buildConfig.requiresMap.contains(fullName)) {
                buildConfig.requiresMap[fullName] = info.requires
            }
        }
    }

    for ((_, jsonData) in buildConfig.jsonInformation) {
        jsonData.add(all: buildConfig.getOptionCacheData())
        if (resolveLtoCombineBuildMode(buildConfig).usesLto) {
            jsonData.add(buildConfig.ltoValue)
        }
    }

    collectParentPackages(buildConfig)
}

private func collectParentPackages(buildConfig: BuildConfig): Unit {
    for (pkgName in buildConfig.packageList.all) {
        for (i in (pkgName.size - 1)..0 : -1 where pkgName[i] == b'.') {
            let parentPkg = pkgName[0..i]
            if (!buildConfig.requiredForTests && !buildConfig.packageList.all.contains(parentPkg)) {
                continue
            }
            buildConfig.hasSubPkgs.add(parentPkg)
        }
    }
}

// Call cjc to compile.
func startBuild(buildConfig: BuildConfig, res: ModuleResolve): Bool {
    var flag: Bool = true
    try {
        flag = parallelBuild(res, buildConfig)
    } catch (e: Exception) {
        eprintln(e.toString())
        return false
    }

    if (!flag) {
        return false
    }

    return buildCodeCheck(buildConfig)
}

func addCompileCost(compilePerformanceTargetDir : String): Unit {
    sortCompileCost(compilePerformanceTargetDir)
    var SHOW_CACHEPath = Path(compilePerformanceTargetDir).join("time_cost.json").toString()
    var COMMAND_CACHEPath = Path(compilePerformanceTargetDir).join("package_command.json").toString()
    var CJPM_COMPILE_INFOPath = Path(compilePerformanceTargetDir).join("memory_cost.json").toString()
    createAndWriteFile(SHOW_CACHEPath, SHOW_CACHE.serialize().toJson().toJsonString())
    createAndWriteFile(COMMAND_CACHEPath, COMMAND_CACHE.serialize().toJson().toJsonString())
    createAndWriteFile(CJPM_COMPILE_INFOPath,CJPM_COMPILE_INFO.serialize().toJson().toJsonString())
}

func sortCompileCost(compilePerformancePath : String): Unit {
    var startMap = HashMap<String, Int64>()
    var endMap = HashMap<String, Int64>()
    var allPkgs = ArrayList<String>()
    for (k in SHOW_CACHE) {
        if (k.ph == "B") {
            allPkgs.add(k.name)
            startMap[k.name] = k.ts
        } else {
            endMap[k.name] = k.ts
        }
    }
    let pkgSize = allPkgs.size
    var threadTime = Array<Int64>(pkgSize, repeat: 0)
    var threadQueue = HashMap<String, Int64>()
    for (name in allPkgs) {
        for (i in 0..threadTime.size) {
            if (startMap[name] >= threadTime[i]) {
                threadQueue[name] = i
                threadTime[i] = endMap[name]
                break
            }
        }
    }

    for (cache in SHOW_CACHE) {
        cache.tid = threadQueue[cache.name]
    }

    var timeCache = HashMap<String, String>()
    for (k in allPkgs) {
        timeCache[k] = ((endMap[k] - startMap[k]) * Duration.millisecond).toString()
    }
    var timeCachePath = Path(compilePerformancePath).join("time-cache.json").toString()
    createAndWriteFile(timeCachePath, timeCache.serialize().toJson().toJsonString())

    return
}

func constructCjcInvocation(compileTask: CompileTask, buildConfig: BuildConfig): ArrayList<String> {
    let res: ArrayList<String> = ArrayList<String>()

    if (let Some(obj) <- compileTask.prevStageObj) {
        res.add(obj)
    } else {
        res.add(all: ["-p", compileTask.packagePath])
    }

    res.add(all: appendImportPaths(compileTask, buildConfig))
    res.add(all: appendCommandOptions(compileTask))
    if (compileTask.outputType != Obj) {
        res.add(all: getDepLinkCommand(compileTask, buildConfig))
    }

    for (option in compileTask.customizedOption) {
        res.add(all: extractOptionByString(option))
    }

    res.add(all: extractOptionByString(compileTask.compileOption))
    res.add(all: extractOptionByString(compileTask.overrideOption))
    res.add(all: appendLinkOption(compileTask))
    res.add(all: getTypeCommand(compileTask))
    return res
}

func appendImportPaths(compileTask: CompileTask, buildConfig: BuildConfig): ArrayList<String> {
    let res = ArrayList<String>()

    // When user wants to use multiplatform dependency without writing a multiplatform project
    // we must give user access to all desirable source set scopes
    let features = if (compileTask.isMultiplatform) {
        compileTask.featureMapping.addFeature(compileTask.sourceSetFeatures).collect()
    } else { compileTask.allEnabledFeatures }

    for (p in buildConfig.globalConfig.cjPathList) {
        if (directoryExists(p)) {
            res.add("--import-path=${p}")
        }
    }

    let dependencies = getDepSet(compileTask, buildConfig)
    let bestFitFeatures = buildConfig.packageList.bestFitFeatures(features)
    let CJMPPathSet = HashSet<String>()
    for (depName in dependencies) {
        if (let Some(suffix) <- bestFitFeatures.get(depName)) {
            let depRootName: String = getRootPkgName(depName)
            let libPath = Path(compileTask.targetDir).join(swapOrgName(depRootName)).join(suffix).toString()
            CJMPPathSet.add(libPath)
        }
    }
    res.add(all: CJMPPathSet |> map { p => "--import-path=${p}"} |> collectArray)
    return res
}

func appendCommandOptions(compileTask: CompileTask, ignoreTestFlags!: Bool = false): ArrayList<String> {
    let res = ArrayList<String>()
    if (state.isExperimental) {
        res.add("--experimental")
    }
    if (compileTask.isCrossCompile) {
        res.add("--target=${crossCompileTarget}")
    }
    if (!compatVersion.isEmpty()) {
        res.add("--compat-version=${compatVersion}")
    }
    if (compileTask.isDebug) {
        res.add("-g")
    }
    if (compileTask.isCov) {
        res.add("--coverage")
    }
    if (compileTask.mockSupported) {
        res.add("--mock=on")
    }
    if (compileTask.outputType != Chir && !compileTask.hasSubPkgs && (!ignoreTestFlags && !compileTask.requiredForTests)) {
        res.add("--no-sub-pkg")
    }
    res.add("--output-dir=${compileTask.targetPath}")
    res
}

func appendLinkOption(compileTask: CompileTask, ignoreTestFlags!: Bool = false): ArrayList<String> {
    if (compileTask.linkOption.isEmpty()) {
        return ArrayList<String>()
    }
    if (compileTask.outputType == Static && (!ignoreTestFlags && !compileTask.requiredForTests)) {
        return ArrayList<String>()
    }
    return ArrayList<String>(["--link-options", compileTask.linkOption])
}

func getDepLinkCommand(compileTask: CompileTask, buildConfig: BuildConfig): ArrayList<String> {
    let res = ArrayList<String>()

    // Link strategy is resolved in lto_combine_mode.cj (see CompileTaskLinkStrategy).
    match (resolveCompileTaskLinkStrategy(compileTask)) {
        case ModuleCombineLink =>
            res.add(all: getBuildArgs(compileTask, buildConfig))
            res.add(all: getForcedLibArgs(compileTask, buildConfig))
        case ProjectCombineLink =>
            res.add(all: getLtoCombineBuildArgs(compileTask, buildConfig))
        case StandardLink =>
            res.add(all: getBuildArgs(compileTask, buildConfig))
        case NoLink => ()
    }

    return res
}

func getOutput(compileTask: CompileTask): Option<String> {
    match (compileTask.outputType) {
        case Static =>
            if (compileTask.combineFlags.isLto && !isIosLtoCombineLinkTask(compileTask)) {
                makeLtoName(compileTask.filename)
            } else {
                makeCangjieStaticlibName(compileTask.filename)
            }
        case Dynamic => makeTargetDylibName(compileTask.filename, compileTask.target)
        case Exe => makeTargetExeName(compileTask.filename, compileTask.target)
        case Obj => "${swapOrgName(compileTask.filename)}.o"
        case _ => None
    }
}

func getTypeCommand(compileTask: CompileTask, ignoreTestFlags!: Bool = false): ArrayList<String> {
    let res = ArrayList<String>()
    if (compileTask.isAnalysisCompilePerformance) {
        res.add("--profile-compile-time")
        res.add("--profile-compile-memory")
    }

    if (!ignoreTestFlags && compileTask.exportForTests) {
        res.add("--export-for-test")
    }

    for ((chirpath, commonCjo) in compileTask.prevStageArtifacts) {
        res.add("--common-part-chir=${chirpath}")
        res.add("--common-part-cjo=${commonCjo}")
    }

    if (compileTask.isMacro) {
        assertion { compileTask.outputType == Exe || compileTask.outputType == Dynamic }
        // There's an edgecase, when package with `macro package` header 
        // Does reexport of other macro package but is being compiled as executable
        if (compileTask.outputType == Dynamic) {
            res.add("--compile-macro")
            return res
        } 
    }


    appendLtoCompileArgs(res, compileTask)

    res.add("--output-type=${compileTask.outputType.asCompilerArg}")

    if (let Some(v) <- compileTask.compileTargetOutput) {
        res.add("--compile-target=${v.asCompilerArg}")
    }

    if (let Some(output) <- getOutput(compileTask)) {
        res.add("-o=${output}")
    }

    res.add(all: compileTask.supressed)
    return res
}

// Select the bin-dependency table by the platform the compile task actually builds for:
// a macro that is executed at compile time is built on the host and must only see host
// dependencies, while a cross-compiled package must only see target dependencies.
// There is no fallback across the two tables in either direction.
func selectBinDepMap(compileTask: CompileTask, buildConfig: BuildConfig): HashMap<String, BinDeps> {
    if (compileTask.isCrossCompile) {
        buildConfig.crossBinDepMap
    } else {
        buildConfig.binDepMap
    }
}

func getBuildArgs(compileTask: CompileTask, buildConfig: BuildConfig): ArrayList<String> {
    let res = ArrayList<String>()
    // Record dependent root packages
    let cLibNameList = ArrayList<String>([compileTask.rootPkgName])

    // Record dependent package names
    let linkSort: HashSet<String> = getDepSet(compileTask, buildConfig)

    let allOptions = ArrayList<String>()
    let libPathSet = HashSet<String>()
    let stdDeps = StdDeps()

    let isLinkTask = match (compileTask.id) {
        case Link(_, _, _, _, _, _) => true
        case _ => false
    }

    let addStdDeps = { depName =>
        if (!isLinkTask) {
            return
        }
        if (let Some(resolveItem) <- buildConfig.resolveItemMap.get(depName)) {
            stdDeps.add(all: resolveItem.stdRequires)
        } else {
            eprintln("Error: cannot find ResolveItem of ${depName}")
        }
    }

    addStdDeps(compileTask.fullName)
    for (index in (buildConfig.packageList.all.size - 1)..=0 : -1) {
        let depName = buildConfig.packageList.all[index]
        if (!linkSort.contains(depName)) {
            continue
        }

        let depRootName: String = getRootPkgName(depName)
        cLibNameList.add(depRootName, at: 0)
        if (buildConfig.packageList.isMacro(depName) || buildConfig.packageList.isTest(depName)) {
            continue
        }
        addStdDeps(depName)
        let libPath: String = if (let Some(suffix) <- buildConfig.packageList.productSuffixes.get(depName)) {
            Path(compileTask.targetDir).join(swapOrgName(depRootName)).join(suffix).toString()
        } else {
            Path(compileTask.targetDir).join(swapOrgName(depRootName)).toString()
        }

        let linkArray: ArrayList<String> = linkSourcePackage(depName, libPath, compileTask, buildConfig)
        if (linkArray.size <= 1) {
            allOptions.add(all: linkArray)
            continue
        }
        if (libPathSet.contains(libPath)) {
            allOptions.add(linkArray[linkArray.size - 1])
        } else {
            allOptions.add(all: linkArray)
            libPathSet.add(libPath)
        }
    }

    // On-demand-linking scope on OHOS targets (see wrapLinkAsNeeded); the pair closes behind this block.
    let pkgOptions = ArrayList<String>()
    pkgOptions.add(all: allOptions)
    let (libPathOptions, binStdDeps) = getLinkOptionForBindep(selectBinDepMap(compileTask, buildConfig), linkSort,
        compileTask)
    let binOptions = ArrayList<String>()
    binOptions.add(all: libPathOptions, at: 0)
    pkgOptions.add(all: binOptions)
    res.add(all: wrapLinkAsNeeded(pkgOptions, compileTask))
    if (!(isIosModuleLtoCombineRootCompileTask(compileTask) && compileTask.outputType == Static)) {
        res.add(all: getMinimizedCLibLinkStr(getCLibLinkMap(compileTask, buildConfig), cLibNameList))
    }

    if (isLinkTask) {
        stdDeps.add(all: binStdDeps)
        res.add(all: topoSort(stdDeps).iterator().map { std: String => "-lcangjie-std-${std.removePrefix("std.")}" } |> collectArray)
    }

    res
}

// Collect source link inputs and dependencies referenced only by forced-linked packages.
// Returns (source link options, binary dependency names, modules whose native C libraries are needed).
func collectForcedSourceLinkOptions(compileTask: CompileTask, buildConfig: BuildConfig,
    linkSort: HashSet<String>): (ArrayList<String>, HashSet<String>, ArrayList<String>) {
    let allOptions = ArrayList<String>()
    let libPathSet = HashSet<String>()
    let binDepSet = HashSet<String>()
    let forcedLibSet: HashSet<String> = HashSet<String>(compileTask.subPkgSet)
    // The root may not import every subpackage, so collect their dependencies explicitly.
    for (forcedLib in compileTask.subPkgSet) {
        forcedLibSet.add(all: getDepSet(forcedLib, buildConfig))
    }
    let cLibNameList = ArrayList<String>([compileTask.rootPkgName]) // Record dependent root packages
    for (depName in forcedLibSet where !linkSort.contains(depName)) {
        if (buildConfig.superPkgMap.contains(compileTask.fullName) &&
            buildConfig.superPkgMap.contains(depName.split(".")[0]) &&
            compileTask.fullName != depName.split(".")[0]) {
            // combined libs have been connected already
            // sub-packages of combined libs will not be forced-linked
            continue
        }

        let depRootName: String = getRootPkgName(depName)
        if (isIosLtoCombineLinkTask(compileTask) && compileTask.outputType == Dynamic) {
            // Include native C libraries referenced only by the packages merged into this dylib.
            cLibNameList.add(depRootName)
        }
        if (buildConfig.packageList.isMacro(depName) || buildConfig.packageList.isTest(depName)) {
            continue
        }
        // Organization-qualified roots use the same normalized directory as ordinary dependencies.
        let libPath = Path(compileTask.targetDir).join(swapOrgName(depRootName)).toString()
        let linkArray: ArrayList<String> = forcedLinkPackage(depName, libPath, compileTask)
        if (linkArray.size <= 1 || libPathSet.add(libPath)) {
            allOptions.add(all: linkArray)
        } else {
            // Reuse an existing search directory, but retain the additional library name.
            allOptions.add(linkArray[linkArray.size - 1])
        }
        binDepSet.add(all: getDepSet(depName, buildConfig))
    }
    return (allOptions, binDepSet, cLibNameList)
}

func getForcedLibArgs(compileTask: CompileTask, buildConfig: BuildConfig): ArrayList<String> {
    let res = ArrayList<String>()
    let linkSort = getDepSet(compileTask, buildConfig)
    let (allOptions, binDepSet, cLibNameList) = collectForcedSourceLinkOptions(compileTask, buildConfig, linkSort)
    // If a binary artifact is depended by the main package directly or indirectly, it will be collected by `getBuildArgs`.
    // But if it's also depended by a child package which is not depended by the main package directly or indirectly,
    // it will be added into `binDepSet`.
    // So we should remove it from `binDepSet` because we only need link it once.
    binDepSet.remove(all: linkSort)
    if (isIosModuleLtoCombineRootCompileTask(compileTask) && compileTask.outputType == Static) {
        // Native C libraries of a static iOS root are linked later by the application.
        allOptions.add(all: appendOptionForBindep(selectBinDepMap(compileTask, buildConfig), binDepSet,
            compileTask), at: 0)
        addForcedLibArgs(res, allOptions, compileTask.target)
        return res
    }
    allOptions.add(all: getForcedBinDep(compileTask, buildConfig, binDepSet))
    appendForcedCLibLinkOptions(allOptions, compileTask, buildConfig, cLibNameList)
    addForcedLibArgs(res, allOptions, compileTask.target,
        iosDynamic: isIosLtoCombineLinkTask(compileTask) && compileTask.outputType == Dynamic)
    if (isIosLtoCombineLinkTask(compileTask)) {
        // cjc resolves iOS dylib std dependencies, including imports from merged bitcode.
        // The runtime directory scan below uses library names unsuitable for this target.
        return res
    }
    if (let Some(stdLinks) <- addStdLibsLink(compileTask.target)) {
        res.add(all: stdLinks)
    } else {
        println("Warning: cannot find std dynamic libraries for target '${compileTask.target}' " +
            "from $CANGJIE_HOME/runtime/lib while compiling combined package ${compileTask.fullName}, " +
            "output may be invalid if sub packages import std libraries")
    }

    return res
}

func getForcedBinDep(compileTask: CompileTask, buildConfig: BuildConfig, binDepSet: HashSet<String>): ArrayList<String> {
    let compileTarget = getCompileTarget()

    if (compileTarget.contains("darwin") || compileTarget.contains("apple")) {
        return getForcedBinDepForMac(compileTask, buildConfig, binDepSet)
    } else {
        return getForcedBinDepForLinuxOrWin(compileTask, buildConfig, binDepSet)
    }
}

func getForcedBinDepForLinuxOrWin(compileTask: CompileTask, buildConfig: BuildConfig,
    binDepSet: HashSet<String>): ArrayList<String> {
    var binOptions = ArrayList<String>()
    binOptions.add(all: appendOptionForBindep(selectBinDepMap(compileTask, buildConfig), binDepSet, compileTask), at: 0)
    return binOptions
}

func getForcedBinDepForMac(compileTask: CompileTask, buildConfig: BuildConfig, binDepSet: HashSet<String>): ArrayList<String> {
    var binOptions = ArrayList<String>()
    binOptions.add(all: getForcedBinDepPath(selectBinDepMap(compileTask, buildConfig), binDepSet, compileTask), at: 0)
    return binOptions
}

func getForcedBinDepPath(binDepMap: HashMap<String, BinDeps>, binDepSet: HashSet<String>,
    compileTask: CompileTask): ArrayList<String> {
    let libPathSet = ArrayList<String>()
    for ((_, eachModuleDepMap) in binDepMap) {
        for (index in (eachModuleDepMap.packageRequiresSort.size - 1)..=0 : -1) {
            let depName = eachModuleDepMap.packageRequiresSort[index]
            if (!binDepSet.contains(depName)) {
                continue
            }
            let info = eachModuleDepMap.packageRequires[depName]
            if (info.isMacroPackage) {
                continue
            }
            let linkArray: ArrayList<String> = forcedLinkPackage(info.libName, info.libPath, compileTask)
            libPathSet.add(all: linkArray)
        }
    }
    return libPathSet
}

func addForcedLibArgs(res: ArrayList<String>, allOptions: ArrayList<String>, compileTarget: String,
    iosDynamic!: Bool = false): Unit {
    if (!compileTarget.contains("darwin") && !compileTarget.contains("apple")) {
        if (!allOptions.isEmpty()) {
            res.add("--link-options=--whole-archive")
            res.add(all: allOptions)
            res.add("--link-options=--no-whole-archive")
        }
        return
    }
    // Apple inputs are file paths or triples of arguments: -L, directory, -l<library>.
    var pathSet = HashSet<String>()
    var linkArr = ArrayList<String>()
    var index = 0
    var optionsNameSet = HashSet<String>()
    while (index < allOptions.size) {
        if (allOptions[index] != "-L") {
            // iOS dynamic roots consume bitcode directly; other file inputs keep force_load semantics.
            if (iosDynamic && allOptions[index].endsWith(".bc")) {
                res.add(allOptions[index])
            } else {
                // The singular option preserves each linker argument, including spaces in paths.
                res.add("--link-option=-force_load")
                res.add("--link-option=${allOptions[index]}")
            }
            index += 1
            continue
        }
        if (!pathSet.contains(allOptions[index + 1])) {
            linkArr.add(allOptions[index])
            linkArr.add(allOptions[index + 1])
            pathSet.add(allOptions[index + 1])
        }
        if (!optionsNameSet.contains(allOptions[index + 2])) {
            linkArr.add(allOptions[index + 2])
            optionsNameSet.add(allOptions[index + 2])
        }
        index += 3
    }
    res.add(all: linkArr)
}

// find dependent package names of a package if we need to know if it's combined
public func getDepSet(compileTask: CompileTask, buildConfig: BuildConfig): HashSet<String> {
    let superPkgMap: ?HashMap<String, SuperPackageConfig> =
        if (compileTask.combineFlags.isCombined) { buildConfig.superPkgMap } else { None }
    getDepSet(compileTask.fullName, buildConfig.requiresMap, buildConfig.superPkgSubMap,
        isForMacroRequire: buildConfig.packageList.isMacro(compileTask.fullName), superPkgMap: superPkgMap)
}

// find dependet package names of a package when we don't need to know if it's combined
public func getDepSet(fullName: String, buildConfig: BuildConfig): HashSet<String> {
    getDepSet(fullName, buildConfig.requiresMap, buildConfig.superPkgSubMap, isForMacroRequire: buildConfig.packageList.isMacro(fullName))
}

public func getDepSet(fullName: String, requiresMap: HashMap<String, HashSet<String>>,
    superPkgSubMap: HashMap<String, String>, isForMacroRequire!: Bool = false, superPkgMap!: ?HashMap<String, SuperPackageConfig> = None): HashSet<String> {
    var linkPkgs = HashSet<String>()
    var queue = ArrayList<String>()
    queue.add(fullName)
    let currentRoot = fullName.split(".")[0]
    while (queue.size != 0) {
        var cur = queue[0]
        queue.remove(at: 0)
        if (!requiresMap.contains(cur)) {
            continue
        }
        for (k in requiresMap[cur]) {
            var finalPkg = k

            // for bin-dependencies, if lib of sub pkg does not exist,
            // but lib of its root exists, use root lib instead
            if (!isForMacroRequire && superPkgSubMap.contains(k)) {
                printSuperPkgWarn(k)
                finalPkg = superPkgSubMap[k]
            }

            // for sub packages in other combined module,
            // if current module is combined, use root lib instead
            let finalRoot = k.split(".")[0]
            if (let Some(superPkgMap) <- superPkgMap && superPkgMap.contains(finalRoot) && (finalRoot != currentRoot)) {
                linkPkgs.add(finalRoot)
                continue
            }

            if (!linkPkgs.contains(finalPkg)) {
                linkPkgs.add(finalPkg)
                queue.add(finalPkg)
            }
        }
    }
    return linkPkgs
}

public func printSuperPkgWarn(subPkgName: String): Unit {
    if (!FIXED_SUBPACKAGE.contains(subPkgName)) {
        FIXED_SUBPACKAGE.add(subPkgName)
        eprintln("Warning: binary package '${subPkgName}' may be combined by " +
            "'lib${subPkgName.split(".")[0]}${DYLIB_POSTFIX}', cjpm will use combined package instead")
    }
}

func addStdLibsLink(compileTarget: String): ?ArrayList<String> {
    let isTargetLinux = compileTarget.contains("linux")
    let cjHome = getVariable("CANGJIE_HOME") ?? return None
    let runtimePath = Path(cjHome).join("runtime").join("lib").toString()
    if (directoryExists(runtimePath)) {
        let (platform, framework) = getTargetKeywords(compileTarget)

        // get directory of std dylib
        let runtimeDirList = getDirectoryList(runtimePath)
        var runtimeLibPath = ""
        for (dirInfo in runtimeDirList) {
            if (checkRuntimeLibDir(dirInfo.name, platform, framework)) {
                runtimeLibPath = dirInfo.path.toString()
                break
            }
        }
        if (runtimeLibPath.isEmpty()) {
            return None
        }

        // get dylibs
        let libSet = HashSet<String>()
        for (fileInfo in getFileList(runtimeLibPath)) {
            libSet.add(fileInfo.name)
        }

        // add links
        if (!libSet.isEmpty()) {
            let res = ArrayList<String>()
            if (isTargetLinux) {
                res.add("--link-options=--as-needed")
            }
            for (lib in libSet) {
                res.add("-l:${lib}")
            }
            if (isTargetLinux) {
                res.add("--link-options=--no-as-needed")
            }
            return res
        }
    }
    return None
}

func getTargetKeywords(compileTarget: String): (String, String) {
    var platform = "unknown"
    var framework = "unknown"

    // check platform
    if (compileTarget.contains("darwin")) {
        platform = "darwin"
    } else if (compileTarget.contains("ohos")) {
        platform = "ohos"
    } else if (compileTarget.contains("android")) {
        platform = "android"
    } else if (compileTarget.contains("linux")) {
        platform = "linux"
    } else if (compileTarget.contains("windows") || compileTarget.contains("w64")) {
        platform = "windows"
    }

    // check framework
    if (compileTarget.contains("aarch64") || compileTarget.contains("arm64")) {
        framework = "aarch64"
    } else if (compileTarget.contains("x86")) {
        framework = "x86"
    }

    return (platform, framework)
}

func checkRuntimeLibDir(dirName: String, platform: String, framework: String): Bool {
    if (platform == "linux" && (dirName.contains("ohos") || dirName.contains("android"))) {
        return false
    }
    return dirName.contains(platform) && dirName.contains(framework)
}

func topoSort(stdDeps: StdDeps): ArrayList<String> {
    let adjacencyMap = HashMap<String, ArrayList<String>>()
    let inDegreeMap = HashMap<String, Int>()
    let handled = HashSet<String>()
    for (depMap in stdDeps) {
        for ((currentNode, depNodes) in depMap where !handled.contains(currentNode)) {
            handled.add(currentNode)
            depNodes.iterator().forEach { depNode =>
                inDegreeMap.addIfAbsent(depNode, 0)
                adjacencyMap.addIfAbsent(depNode, ArrayList<String>())
                adjacencyMap[depNode].add(currentNode)
            }
            inDegreeMap.addIfAbsent(currentNode, 0)
            inDegreeMap[currentNode] += depNodes.size
        }
    }

    let queue = ArrayDeque<String>()
    for ((node, inDegree) in inDegreeMap where inDegree == 0) {
        queue.addLast(node)
    }

    let topoResult = ArrayList<String>()
    while (let Some(current) <- queue.removeFirst()) {
        topoResult.add(current)
        let successors = adjacencyMap.get(current) ?? ArrayList<String>()
        for (successor in successors) {
            inDegreeMap[successor] -= 1
            if (inDegreeMap[successor] == 0) {
                queue.addLast(successor)
            }
        }
    }

    if (topoResult.size != inDegreeMap.size) {
        eprintln("Error: cyclic dependency detected when sorting standard libraries")
    }
    topoResult.reverse()
    topoResult
}

@When[(os != "iOS") && (env != "ohos") && (env != "android")]
func supportCompilePipelineParallel(): Bool { true }

@When[(os == "iOS") || (env == "ohos") || (env == "android")]
func supportCompilePipelineParallel(): Bool { false }

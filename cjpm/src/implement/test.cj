// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

package cjpm.implement

import std.deriving.{Derive, DeriveExclude}
import std.collection.*
import std.collection.concurrent.*
import std.sync.*
import std.fs.*
import std.env.getVariables
import stdx.encoding.json.*
import stdx.serialization.serialization.*
import cjpm.config.*
import cjpm.util.{Result, PackageFqName, unorderedHash}

var dependencyMap: HashMap<String, HashSet<String>> = HashMap<String, HashSet<String>>()
@When[os == "Windows"]
const TEST_GCNO_FILE: String = "$test"
@When[os != "Windows"]
const TEST_GCNO_FILE: String = "\\$test"

class PkgTestInfo {
    PkgTestInfo(
        public let fqname: PackageFqName,
        public let packagePath: CJMPSource,
        public var linkOptions!: Array<String>,
        public let outLogFile!: String = "",
        public let errLogFile!: String = ""
    ) { }
}

// Command test implement.
public func doTest(unparseArgs: Array<String>, testConfig: TestConfig): Bool {
    if (testConfig.skipBuild && testConfig.noRun) {
        eprintln("Warning: cjpm doesn't do ${testConfig.origCommand} in current mode")
        return true
    }

    let (packagesToTest, packagePathsToTest, checkFlag) = testArgsCheck(unparseArgs, testConfig)

    if (!checkFlag) {
        return false
    }

    let tomlInfo: TomlInfo = loadModuleFile(DIR_CURRENT) ?? return false

    testConfig.packagesToTest = packagesToTest
    testConfig.packagePathsToTest = packagePathsToTest

    if (!testConfig.isModuleTest && !testConfig.testModule.isEmpty()) {
        eprintln("Error: single package unittest option conflicts with module test by '--module'")
        return false
    }

    if (!replaceEnvforTargetDir(tomlInfo, Path(DIR_CURRENT).join(CONFIG_FILE_NAME).toString())) {
        return false
    }
    var configFileDir: String
    if (tomlInfo.isPkgConfig) {
        configFileDir = tomlInfo.pkg.targetDir
    } else {
        configFileDir = tomlInfo.workspace.targetDir
    }
    testConfig.globalConfig.targetDir = getOriginTargetDirectory(testConfig.globalConfig.targetDir, DIR_CURRENT,
        testConfig.targetDir, configFileDir, true) ?? return false
    testConfig.originTargetPath = testConfig.globalConfig.targetDir

    var targetName: String = targetConfigName
    if (testConfig.isCrossCompile) {
        targetName = crossCompileTarget
    }
    if (!tomlInfo.replaceTargetConfig(DIR_CURRENT, targetName, testConfig.isDebug, true)) {
        return false
    }

    if (!replaceEnvforScriptDir(tomlInfo, Path(DIR_CURRENT))) {
        return false
    }
    let configScriptFileDir = getScriptDirValue(tomlInfo)
    testConfig.globalConfig.scriptDir = getScriptDirectory(testConfig.globalConfig.scriptDir,
        testConfig.globalConfig.rootPath, configScriptFileDir, true) ?? return false

    var scriptConfig: ScriptConfig = ScriptConfig()
    if (!testConfig.globalConfig.isSkipScript) {
        scriptConfig = makeScriptConfigByToml(testConfig.globalConfig.scriptDir, testConfig.globalConfig.rootPath,
            tomlInfo, testConfig.isDebug, testConfig.isVerbose, testConfig.isCrossCompile) ?? return false
        if (!runScript(scriptConfig, Pre, testConfig.origCommand)) {
            return false
        }
    }

    if (testConfig.isBench) {
        testConfig.profile = tomlInfo.profile.bench
    } else {
        testConfig.profile = tomlInfo.profile.test
    }
    if (!verifyConfigForTest(tomlInfo, testConfig)) {
        return false
    }

    if (!checkForWorkspace(DIR_CURRENT, tomlInfo, testConfig.memberModule,
        options: WorkspaceCheckOptions(isDebug: testConfig.isDebug, isTest: true))) {
        return false
    }
    if (COMMON_INFO.inWorkspace && !testConfig.isModuleTest && !testConfig.memberModule.isEmpty()) {
        eprintln("Error: single package unittest option conflicts with -m/--member option")
        return false
    }

    if (!verifyEnvConfig(testConfig.profile.envConfig, testConfig.origCommand,
        Path(DIR_CURRENT).join(CONFIG_FILE_NAME).toString())) {
        return false
    }
    testConfig.envConfig = testConfig.profile.envConfig

    testConfig.globalConfig.isVerbose = testConfig.isVerbose
    testConfig.globalConfig.isDebug = testConfig.isDebug
    testConfig.globalConfig.isTest = true
    testConfig.globalConfig.isCross = testConfig.isCrossCompile
    testConfig.globalConfig.resolveType = RESOLVE_TEST
    let (dm, flag, mockUsed) = resolve(testConfig.globalConfig)
    if (!flag) {
        return false
    }
    testConfig.packageDepMap = dm.packageDepMap

    if (testConfig.testModule.isEmpty() && dm.globalConfig.rootName != WORKSPACE_NAME) {
        testConfig.testModule = HashSet<String>(dm.globalConfig.rootName)
    } else if (!testConfig.testModule.isEmpty()) {
        for (testModuleName in testConfig.testModule) {
            if (!dm.depAnalysisEngine.finalDepMap.contains(testModuleName)) {
                eprintln("Error: cannot find module '${testModuleName}' of option '--module'")
                return false
            }
        }
    }
    testConfig.globalConfig.scriptList = dm.globalConfig.scriptList

    testConfig.reportFormat = testConfig.reportFormat ?? testConfig.profile.reportFormat
    testConfig.reportPath = testConfig.reportPath ?? testConfig.profile.reportPath

    testConfig.isProgressReportDisabled = match (testConfig.isProgressReportDisabled) {
        case true => true
        case false => testConfig.profile.isProgressReportDisabled
    }

    testConfig.isProgressReportBrief = match (testConfig.isProgressReportBrief) {
        case true => true
        case false => testConfig.profile.isProgressReportBrief
    }

    testConfig.progressReportEntriesLimit = match (testConfig.progressReportEntriesLimit) {
        case Some(limit) => limit
        case None => testConfig.profile.progressReportEntriesLimit
    }

    if (let Some(limit) <- testConfig.progressReportEntriesLimit && limit < 0) {
        eprintln("Error: illegal format of option '--progress-entries-limit'. " +
            "Expected positive integer or 0 to disable the limit (default), but got: '${limit}'")
        return false
    }

    testConfig.mock = match (testConfig.profile.mock) {
        case Some(mock) => mock // explicit mock compilation option is preferred
        case None where testConfig.isBench => MockSupport.RuntimeError
        case None where mockUsed => MockSupport.On
        case None => MockSupport.Off
    }

    if (!execPreTestArgs(testConfig)) {
        return false
    }

    return startTest(testConfig, scriptConfig)
}

func startTest(testConfig: TestConfig, scriptConfig: ScriptConfig): Bool {
    let historyFile = Path(testConfig.originTargetPath).join(HISTORY_FILE_NAME).toString()
    if (!fileExists(historyFile)) {
        eprintln("Error: load file '${historyFile}' failed")
        if (testConfig.skipBuild) {
            eprintln("Error: failed to show unittest result, please generate it with '--no-run' option first")
        }
        return false
    }
    let resolve: ModuleResolve = if (let Some(res) <- loadHistoryFile(historyFile)) {
        res
    } else {
        return false
    }

    (testConfig.globalConfig.targetDir, testConfig.globalConfig.nativeDir) = setFinalTargetDirectory(
        testConfig.globalConfig, testConfig.isCrossCompile, testConfig.isDebug, testConfig.mock == MockSupport.On)
    let (ldPath, cLibLinkMap, crossCLibLinkMap, cjPathList) = configureModuleResolveData(
        testConfig.globalConfig.targetDir, testConfig.globalConfig.nativeDir, resolve)
    testConfig.globalConfig.cLibLinkMap = cLibLinkMap.clone()
    testConfig.globalConfig.crossCLibLinkMap = crossCLibLinkMap.clone()
    testConfig.globalConfig.ldPath.add(all: ldPath)
    testConfig.globalConfig.cjPathList.add(all: cjPathList)

    let (testPkgsMap, linkMap) = prepareTest(resolve, testConfig)

    if (!parallelTest(testConfig, testPkgsMap, linkMap)) {
        return false
    }

    if (testConfig.globalConfig.isSkipScript) {
        return true
    }

    if (!runMultiScriptPost(testConfig.globalConfig)) {
        return false
    }

    return runScript(scriptConfig, Post, testConfig.origCommand)
}

private enum TestArgKind {
    | Long(String)
    | Short(String)
    | PkgArg(PackageFqName)
    | DirArg(String)
    | Unknown(String)
}

// Parses non-flag argument of `cjpm test` and decides whether that's an explicit path, or package fully qualified name
private func deduceTestArgKind(s: String): TestArgKind {
    if (s.startsWith('--')) {
        Long(s[2..])
    } else if (s.startsWith('-')) {
        Short(s[1..])
    } else {
        if (state.isExperimental && !s.contains('/') && !s.contains('\\')) {
            PkgArg(PackageFqName(s))
        } else if (directoryExists(s)) {
            DirArg(s)
        } else {
            Unknown(s)
        }
    }
}

func testArgsCheck(unparseArgs: Array<String>, testConfig: TestConfig): (HashSet<PackageFqName>, HashSet<String>, Bool) {
    var checkFlag: Bool = true
    var packagesToTest = HashSet<PackageFqName>()
    var packagePathsToTest = HashSet<String>()

    if (unparseArgs.size == 0) {
        return (packagesToTest, packagePathsToTest, checkFlag)
    }

    for (val in unparseArgs) {
        if (val.trimAscii().isEmpty()) {
            eprintln("Error: invalid path '${val}' for 'cjpm test'")
            checkFlag = false
            continue
        }
        match (deduceTestArgKind(val)) {
            case Long(option) =>
                if (!customizedOptionCheck(option, "")) {
                    checkFlag = false
                } else {
                    testConfig.customizedOption.add(option)
                }
            case Short(flag) =>
                eprintln("Error: unknown command '${val}' for cjpm ${testConfig.origCommand}")
                checkFlag = false
            case PkgArg(fqname) =>
                testConfig.isModuleTest = false
                packagesToTest.add(fqname)
            case DirArg(path) where state.isExperimental =>
                testConfig.isModuleTest = false
                let pname = scanDependency(Path(path))
                    .map { t => ": ${t.packageName}" }
                    .getOrDefault { => "" }
                eprintln("Error: package arguments as directory paths are deprecated in experimental, please specify full-qualified name of the package instead${pname}")
                checkFlag = false
            case DirArg(path) where !state.isExperimental =>
                testConfig.isModuleTest = false
                packagePathsToTest.add(getCanonicalPath(path))
            case Unknown(path) =>
                eprintln("Error: the path '${path}' does not exist")
                checkFlag = false
            case _ => () // Check exaustiveness, if planning to change
        }
    }
    return (packagesToTest, packagePathsToTest, checkFlag)
}

func execPreTestArgs(testConfig: TestConfig): Bool {
    if (testConfig.skipBuild) {
        return true
    }

    let buildConfig = BuildConfig()
    buildConfig.isIncremental = true
    buildConfig.isDebug = testConfig.isDebug
    buildConfig.memberModule = testConfig.memberModule
    buildConfig.isCrossCompile = testConfig.isCrossCompile
    buildConfig.isCov = testConfig.isCov
    buildConfig.isVerbose = testConfig.isVerbose
    buildConfig.customizedOption = testConfig.customizedOption
    buildConfig.targetDir = testConfig.targetDir
    buildConfig.globalConfig = GlobalConfig(testConfig.globalConfig)
    buildConfig.globalConfig.targetDir = TARGET
    buildConfig.globalConfig.resolveType = RESOLVE_BUILD
    buildConfig.requiredForTests = true

    if (testConfig.mock == MockSupport.On) {
        buildConfig.mockSupported = true
    }

    let targetDirectoryCache: String = testConfig.globalConfig.targetDir
    let commonInfoCache: CommonInfo = COMMON_INFO
    COMMON_INFO = CommonInfo()
    if (!doBuild(buildConfig)) {
        eprintln("Error: please execute '${generateBuildCmd(testConfig)}' successfully first")
        return false
    }
    testConfig.rebuildList = buildConfig.rebuildList
    testConfig.testPkgs = HashSet<String>(buildConfig.packageList.test)
    testConfig.globalConfig.targetDir = targetDirectoryCache
    testConfig.globalConfig.nativeDir = buildConfig.globalConfig.nativeDir
    testConfig.globalConfig.overrideCompileOption = buildConfig.globalConfig.overrideCompileOption
    testConfig.superPkgSubMap = buildConfig.superPkgSubMap

    COMMON_INFO = commonInfoCache
    return true
}

func generateBuildCmd(testConfig: TestConfig): String {
    var cmdList = ArrayList<String>()
    cmdList.add("${CJPM_TOOL} build -i")
    if (testConfig.isDebug) {
        cmdList.add("-g")
    }
    if (!testConfig.memberModule.isEmpty()) {
        cmdList.add("--member=\"${testConfig.memberModule}\"")
    }
    if (testConfig.isSpecifiedConcurrency) {
        cmdList.add("-j${maxParallelSize}")
    }
    if (testConfig.isCrossCompile) {
        cmdList.add("--target=${crossCompileTarget}")
    }
    if (testConfig.mock == MockSupport.On) {
        cmdList.add("--mock")
    }
    if (testConfig.isCov) {
        cmdList.add("--coverage")
    }
    if (testConfig.customizedOption.size != 0) {
        for (option in testConfig.customizedOption) {
            cmdList.add("--${option}")
        }
    }
    if (!testConfig.targetDir.isEmpty()) {
        cmdList.add("--target-dir=${testConfig.targetDir}")
    }
    return String.join(cmdList.toArray(), delimiter: " ")
}

func collectCovData(isCov: Bool, pkgName: String): Bool {
    if (!isCov) {
        return true
    }

    var covOutput = Path(DIR_COV_OUTPUT).join(pkgName).toString()
    if (!createDirectory(covOutput)) {
        return false
    }

    if (directoryExists(BUILD_GCNO_OUTPUT) && !getFileList(BUILD_GCNO_OUTPUT).isEmpty()) {
        exec("${COPY_COMMAND} ${BUILD_GCNO_OUTPUT}${PATH_SPLIT_CHAR}* ${covOutput} ${REMOVE_OUTPUT}")
    }

    for (subFile in getFileList(TEST_GCNO_OUTPUT)) {
        let filePath = subFile.path.toString()
        if (filePath.endsWith("-${pkgName}$test.gcno")) {
            exec("${COPY_COMMAND} ${TEST_GCNO_OUTPUT}${PATH_SPLIT_CHAR}*-${pkgName}${TEST_GCNO_FILE}.gcno ${covOutput} ${REMOVE_OUTPUT}")
            break
        }
    }

    for (subFile in getFileList(DIR_CURRENT)) {
        let filePath = subFile.path.toString()
        if (filePath.endsWith(".gcda")) {
            exec("${MOVE_COMMAND} ${DIR_CURRENT}${PATH_SPLIT_CHAR}*-${pkgName}.gcda ${covOutput} ${REMOVE_OUTPUT}")
            exec("${MOVE_COMMAND} ${DIR_CURRENT}${PATH_SPLIT_CHAR}*-${pkgName}${TEST_GCNO_FILE}.gcda ${covOutput} ${REMOVE_OUTPUT}")
            break
        }
    }

    return true
}

// Get all the information in preparation for unittest.
func prepareTest(res: ModuleResolve, testConfig: TestConfig): (HashMap<PackageFqName, PkgDescTest>, HashMap<PackageFqName, Array<String>>) {
    // Record the packages that need to be tested, the format is ["pkgPath": PkgDescTest].
    var testPkgsMap = HashMap<PackageFqName, PkgDescTest>()
    // Record all dependency.
    dependencyMap = getDependencyMap(res, testConfig)
    // Record c libs.
    var cLibPathSet = HashSet<String>()

    // Recod test module names for workspace
    var testModuleNames: HashSet<String> = HashSet<String>(testConfig.testModule)
    if (COMMON_INFO.inWorkspace && testConfig.isModuleTest && testModuleNames.isEmpty()) {
        testModuleNames = appendModulesForWorkspace(res)
    }

    for (r in res.resolves) {
        if (testConfig.isCrossCompile) {
            for ((_, cLibPath) in r.crossCLibs) {
                cLibPathSet.add(cLibPath)
            }
        } else {
            for ((_, cLibPath) in r.cLibs) {
                cLibPathSet.add(cLibPath)
            }
        }

        if (r.isMacroPackage) {
            continue
        }
        // package will be added into testPkgsMap if one of following conditions is satisfied:
        // 1. in single-package test mode, and package is contained in input package list;
        // 2. in module test mode, and module of the package is in module list or in test-member of workspace

        let fqname = PackageFqName(r.fullName)
        let specifiedArgIsPresent = if (state.isExperimental) {
            !testConfig.isModuleTest && testConfig.packagesToTest.contains(fqname)
        } else {
            (!testConfig.isModuleTest && testConfig.packagePathsToTest.contains(r.packagePath.allPaths[0].toString()))
        }
        let testCheck: Bool = (testConfig.isModuleTest &&
            ((COMMON_INFO.inWorkspace && testModuleNames.contains(r.rootPkgName)) ||
            testConfig.testModule.contains(r.rootPkgName))) ||
            specifiedArgIsPresent

        if (testCheck) {
            testPkgsMap[fqname] = PkgDescTest(
                fqname,
                r.packagePath,
                r.hasTestFiles,
                r.hasProdFiles,
                r.hasTestsInProdFiles
            )
        }
    }

    return (testPkgsMap, getTestLinkMap(testConfig, res, testPkgsMap.values(), dependencyMap))
}

func getTestLinkMap(testConfig: TestConfig, res: ModuleResolve, testPkgsMap: Collection<PkgDescTest>,
    dependencyMap: HashMap<String, HashSet<String>>): HashMap<PackageFqName, Array<String>> {
    let linkMap = HashMap<PackageFqName, Array<String>>()
    for (pkgDesc in testPkgsMap) {
        let requires = if (dependencyMap.contains(pkgDesc.fqname.value)) {
            dependencyMap[pkgDesc.fqname.value]
        } else { HashSet<String>() }
        linkMap[pkgDesc.fqname] = getLinkList(res, pkgDesc.fqname.value, requires, testConfig).toArray()
    }
    return linkMap
}

func appendModulesForWorkspace(res: ModuleResolve): HashSet<String> {
    let testModuleNames = HashSet<String>()
    if (!COMMON_INFO.memberModule.isEmpty()) { // for the single module
        for (r in res.resolves) {
            if (COMMON_INFO.memberModule == getCanonicalPath(r.modulePath)) {
                testModuleNames.add(r.rootPkgName)
                break
            }
        }
    } else { // for all workspace modules
        for (r in res.resolves) {
            if (testModuleNames.contains(r.rootPkgName)) {
                continue
            }
            if (COMMON_INFO.testMembers.contains(getCanonicalPath(r.modulePath))) {
                testModuleNames.add(r.rootPkgName)
            }
        }
    }
    return testModuleNames
}

// Generate the required static library files in parallel, then execute the test command.
func parallelTest(testConfig: TestConfig, testPkgsMap: HashMap<PackageFqName, PkgDescTest>,
    linkMap: HashMap<PackageFqName, Array<String>>): Bool {
    if (!testConfig.isModuleTest) {
        for (pkgFqName in testConfig.packagesToTest) {
            if (!testPkgsMap.contains(pkgFqName)) {
                eprintln("Warning: unknown package `${pkgFqName}`, it will be ignored")
            }
        }
    }

    backupGcnoData(testConfig.isCov, BUILD_GCNO_OUTPUT)

    if (!compileAllTests(linkMap, testPkgsMap, testConfig)) {
        return false
    }

    backupGcnoData(testConfig.isCov, TEST_GCNO_OUTPUT)

    if (!execAllTests(testPkgsMap, testConfig)) {
        return false
    }

    return saveTestIncremental(testConfig, testPkgsMap)
}

func appendLinkOption(option: String): Array<String> {
    if (!option.isEmpty()) {
        return ["--link-options", option]
    }
    return []
}

// Collect bin-dependencies link options for cjpm test.
// A test binary is linked for exactly one platform: cross-compiled tests must use the
// target-platform table, every other test the host-platform table. There is no fallback
// across the two tables, mirroring the choice made for regular compile/link tasks.
func appendBinOptionForTest(res: ModuleResolve, requires: HashSet<String>, isLto: Bool,
    isCrossCompile: Bool): ArrayList<String> {
    let binDeps = if (isCrossCompile) { res.crossBinDeps } else { res.binDeps }
    let binOptions = ArrayList<String>()
    for ((_, eachModuleDepMap) in binDeps) {
        for (depName in eachModuleDepMap.packageRequiresSort) {
            if (!requires.contains(depName)) {
                continue
            }
            let info = eachModuleDepMap.packageRequires[depName]
            if (info.isMacroPackage) {
                continue
            }
            binOptions.add(all: linkPackage(info.libName, info.libPath, isLto), at: 0)
        }
    }
    return binOptions
}

func getLinkList(res: ModuleResolve, fullName: String, requires: HashSet<String>,
    testConfig: TestConfig): ArrayList<String> {
    let cLibNameList = HashSet<String>()
    let validCommand = ArrayList<String>()
    // On-demand-linking scope for the tested package's library block; own options below stay outside the pair.
    let pkgOptions = ArrayList<String>()
    let ownOptions = ArrayList<String>()
    pkgOptions.add(all: appendBinOptionForTest(res, requires, testConfig.isLto, testConfig.isCrossCompile))

    for (r in res.resolves) {
        if (!requires.contains(r.fullName) && r.fullName != fullName) {
            continue
        }
        if (r.isMacroPackage) {
            continue
        }
        cLibNameList.add(r.rootPkgName)
        if (r.fullName == fullName) {
            ownOptions.add(all: getTestConditionOption(testConfig.customizedOption, r.customizedOption))
            if (!r.compileOption.isEmpty()) {
                ownOptions.add(all: extractOptionByString(r.compileOption))
            }
            if (!testConfig.globalConfig.overrideCompileOption.isEmpty()) {
                ownOptions.add(all: extractOptionByString(testConfig.globalConfig.overrideCompileOption))
            }
            ownOptions.add(all: extractOptionByString(testConfig.profile.compileOption))
            ownOptions.add(all: appendLinkOption(r.linkOption))
            break
        }
        if (r.isPureTestPkg()) {
            continue
        }
        let libPath = Path(testConfig.globalConfig.targetDir).join(swapOrgName(r.rootPkgName)).toString()
        pkgOptions.add(all: linkPackage(r.fullName, libPath, testConfig.isLto), at: 0)
    }
    validCommand.add(all: wrapLinkAsNeeded(pkgOptions, getCompileTarget()))
    validCommand.add(all: ownOptions)

    for (k in cLibNameList) {
        if (testConfig.globalConfig.cLibLinkMap.contains(k)) {
            validCommand.add(all: testConfig.globalConfig.cLibLinkMap[k])
        }
    }

    let reduced = ArrayList<String>()

    var index: Int64 = 0
    let libPathSet = HashSet<String>()
    // Cleanup to remove redundant LIBRARY_PATH locations
    while (index < validCommand.size) {
        if (validCommand[index] == "-L") {
            if (!libPathSet.contains(validCommand[index + 1])) {
                reduced.add(validCommand[index])
                reduced.add(validCommand[index + 1])
                libPathSet.add(validCommand[index + 1])
            }
            index += 2
        } else {
            reduced.add(validCommand[index])
            index += 1
        }
    }
    return reduced
}

func getTestConditionOption(cmdOption: HashSet<String>, conditionMap: HashMap<String, String>): Array<String> {
    cmdOption.iterator()
        .filterMap { k: String => conditionMap.get(k) }
        .flatMap { k: String => extractOptionByString(k).iterator() }|>
        collectArray
}

// Dependency analysis
func getDependencyMap(res: ModuleResolve, testConfig: TestConfig): HashMap<String, HashSet<String>> {
    let requiresMap = HashMap<String, HashSet<String>>()
    for (r in res.resolves) {
        requiresMap[r.fullName] = r.requires
    }
    for ((_, deps) in res.binDeps) {
        for ((fullName, info) in deps.packageRequires) {
            if (requiresMap.contains(fullName)) {
                continue
            }
            requiresMap[fullName] = info.requires
        }
    }
    for ((_, deps) in res.crossBinDeps) {
        for ((fullName, info) in deps.packageRequires) {
            if (requiresMap.contains(fullName)) {
                continue
            }
            requiresMap[fullName] = info.requires
        }
    }

    var dependencyMap = HashMap<String, HashSet<String>>()
    for (r in res.resolves) {
        if (r.requires.size == 0) {
            continue
        }
        dependencyMap[r.fullName] = getDepSet(r.fullName, requiresMap, testConfig.superPkgSubMap)
    }
    return dependencyMap
}

public func getOutput(targetDir: String, fullName: String, isCross: Bool): String {
    let output = Path(targetDir).join(UNITTEST_BIN).join(swapOrgName(fullName)).toString()
    return getUnittestOutput(output, isCross)
}

func getRootPackageDir(pkgInfo: PkgTestInfo, targetDir: String) {
    let pkgRootName = swapOrgName(pkgInfo.fqname.value.split(".")[0])
    if (pkgInfo.packagePath.isMultiplatform) {
        let suffix = pkgInfo.packagePath.product.outputSuffix.toString()
        return getPath(targetDir.replace(UNITTEST_BIN, RELEASE), pkgRootName, suffix)
    } else {
        return getPath(targetDir.replace(UNITTEST_BIN, RELEASE), pkgRootName)
    }
}

func addOptionsForSeparateCompilation(pkgInfo: PkgTestInfo, testConfig: TestConfig) {
    let rootProdPkgDir = getRootPackageDir(pkgInfo, testConfig.globalConfig.targetDir)
    if (testConfig.isLto) {
        pkgInfo.linkOptions = ["${rootProdPkgDir}${PATH_SPLIT_CHAR}${swapOrgName(pkgInfo.fqname.value)}.bc"].concat(pkgInfo.linkOptions)
    } else {
        pkgInfo.linkOptions = ["-L", rootProdPkgDir, "-l${swapOrgName(pkgInfo.fqname.value)}"].concat(pkgInfo.linkOptions)
    }
}

func packageTest(pkgInfo: PkgTestInfo, testConfig: TestConfig, hasProdFiles: Bool): Bool {
    let cmdList = ArrayList<String>()
    cmdList.add(all: [])
    for (p in testConfig.globalConfig.cjPathList where directoryExists(p)) {
        cmdList.add(all: ["--import-path", p])
    }

    if (pkgInfo.packagePath.isMultiplatform) {
        let rootName = getRootPkgName(pkgInfo.fqname.value)
        let suffix = pkgInfo.packagePath.product.outputSuffix.toString()
        let cjopath = getPath(testConfig.globalConfig.targetDir, rootName, suffix)
        cmdList.add(all: ["--import-path", cjopath])
    }

    if (hasProdFiles) {
        addOptionsForSeparateCompilation(pkgInfo, testConfig)
        cmdList.add("--test-only")
    } else {
        cmdList.add("--test")
    }
    cmdList.add(all: pkgInfo.linkOptions)
    cmdList.add(all: ["-p", pkgInfo.packagePath.product.srcDir.toString()])
    cmdList.add(all: ["-o", getOutput(testConfig.globalConfig.targetDir, pkgInfo.fqname.value, testConfig.isCrossCompile)])
    cmdList.add("--mock=${testConfig.mock}")
    if (testConfig.isCrossCompile) {
        cmdList.add("--target=${crossCompileTarget}")
    }
    if (!compatVersion.isEmpty()) {
        cmdList.add("--compat-version=${compatVersion}")
    }
    if (testConfig.isDebug) {
        cmdList.add("-g")
    }
    if (testConfig.isCov) {
        cmdList.add("--coverage")
    }
    if (testConfig.isLto) {
        cmdList.add("--lto=${testConfig.ltoValue}")
    }
    cmdList.add("--no-sub-pkg")

    if (state.isExperimental) {
        cmdList.add("--experimental")
    }

    if (!deleteFile(pkgInfo.outLogFile)) {
        return false
    }
    if (!deleteFile(pkgInfo.errLogFile)) {
        return false
    }

    let envBuilder = EnvironmentBuilder()
    envBuilder.prepend(LD_PATH, testConfig.globalConfig.ldPath)
    let env = getVariables()

    if (testConfig.isVerbose || testConfig.profile.verbose) {
        let verbose: String = "Compiling test package `${pkgInfo.fqname}`: ${getCmdStr(envBuilder.asCliStrings(env), COMPILE_TOOL, cmdList)}\n"
        if (!createAndWriteFile(pkgInfo.outLogFile, verbose)) {
            return false
        }
    }

    let code = execAndToFile(
        COMPILE_TOOL,
        cmdList,
        File(pkgInfo.outLogFile, OpenMode.Append),
        File(pkgInfo.errLogFile, OpenMode.ReadWrite),
        envBuilder: envBuilder,
        originalEnv: env
    )
    code == 0
}

// It is too hard to do proper json escaping for serialization and then command line,
// so Unittest prefers to inherit json configuration from test runner.
func mkUnittestArgs(testConfig: TestConfig, includeJson!: Bool): Array<String> {
    let args = ArrayList<String>()
    if (testConfig.isBench) {
        args.add("--bench")
    }
    if (testConfig.dryRun) {
        args.add("--dry-run")
    }
    if (let Some(filters) <- testConfig.filters) {
        args.add("--filter=${filters}")
    }
    if (let Some(tags) <- testConfig.includeTags) {
        args.add("--include-tags=${tags}")
    }
    if (let Some(tags) <- testConfig.excludeTags) {
        args.add("--exclude-tags=${tags}")
    }
    if (testConfig.noColor) {
        args.add("--no-color")
    }
    if (testConfig.showTags) {
        args.add("--show-tags")
    }
    if (testConfig.noCaptureOutput) {
        args.add("--no-capture-output")
    }
    if (testConfig.showAllOutput) {
        args.add("--show-all-output")
    }
    if (let Some(timeout) <- testConfig.timeoutEach) {
        args.add("--timeout-each=${timeout}")
    }
    if (let Some(nWorkers) <- testConfig.nWorkers) {
        args.add("--parallel=${nWorkers}")
    }
    if (let Some(randomSeed) <- testConfig.randomSeed) {
        args.add("--random-seed=${randomSeed}")
    }
    if (let Some(baselinePath) <- testConfig.baselinePath) {
        args.add("--baseline-path=${baselinePath}")
    }
    // to generate report, at least one option should be specified explicitly
    // for benchmarks always generate report so that it can compare with previous run
    if (testConfig.reportFormat.isSome() || testConfig.reportPath.isSome() || testConfig.isBench) {
        if (let Some(reportFormat) <- testConfig.reportFormat) {
            args.add("--report-format=${reportFormat}")
        }

        let reportPath = testConfig.reportPath ?? Path(testConfig.globalConfig.targetDir).join("reports").toString()
        args.add("--report-path=${reportPath}")
    }
    if (includeJson) {
        let jsonTestConfiguration = testConfig.profile.toStringWithoutCompilationOptions()
        if (!jsonTestConfiguration.isEmpty()) {
            args.add("--json-configuration=${jsonTestConfiguration}")
        }
    }
    if (testConfig.isProgressReportDisabled) {
        args.add("--no-progress")
    }
    if (testConfig.isProgressReportBrief) {
        args.add("--progress-brief")
    }
    if (let Some(limit) <- testConfig.progressReportEntriesLimit) {
        args.add("--progress-entries-limit=${limit}")
    }

    args.toArray()
}

func mkExecTestRunnerCommand(testConfig: TestConfig, pkgFullName: String, runnerArgs: Array<String>): (String, ArrayList<String>, EnvironmentBuilder) {
    let envBuilder = EnvironmentBuilder.fromEnvConfig(testConfig.envConfig)
    for ((key, value) in HashMap<String, String>()) {
        envBuilder.replace(key, value)
    }
    envBuilder.prepend(LD_PATH, testConfig.globalConfig.ldPath)

    let cmdList = ArrayList<String>()
    let output = getOutput(getCanonicalPath(testConfig.globalConfig.targetDir), pkgFullName, testConfig.isCrossCompile)

    cmdList.add(all: mkUnittestArgs(testConfig, includeJson: true))
    cmdList.add(all: runnerArgs)

    (output, cmdList, envBuilder)
}

func mkExecTestPackageCommand(testConfig: TestConfig, pkgFullName: String): TestPackageExecuteCommand {
    TestPackageExecuteCommand(
        getOutput(getCanonicalPath(testConfig.globalConfig.targetDir), pkgFullName, testConfig.isCrossCompile),
        mkUnittestArgs(testConfig, includeJson: false),
        HashMap<String, String>()
    )
}

func compileAllTests(linkMap: HashMap<PackageFqName, Array<String>>, testPkgsMap: HashMap<PackageFqName, PkgDescTest>,
    testConfig: TestConfig): Bool {
    if (testConfig.skipBuild || testPkgsMap.isEmpty()) {
        if (testPkgsMap.isEmpty()) { // if no test package to compile, then generate dummy runner
            if (!checkTestDir(testConfig.globalConfig.targetDir, testPkgsMap.values())) {
                return false
            }
            TestRunner.generateSources(testConfig)
            TestRunner.compile(testConfig)
        }
        return true
    }

    if (!checkTestDir(testConfig.globalConfig.targetDir, testPkgsMap.values())) {
        return false
    }

    if (testConfig.isIncremental) {
        loadTestIncremental(testConfig)
        let finalTestPkgsMap = HashMap<PackageFqName, PkgDescTest>()
        for ((pkgFqName, pkgDesc) in testPkgsMap) {
            var needRebuild = cachedCompatVersion(testConfig) != compatVersion ||
                testConfig.rebuildList.contains(pkgDesc.fqname.value)
            if (!needRebuild) {
                needRebuild = rebuildTestPkgs(testConfig, pkgDesc.fqname)
            }
            if (!needRebuild) {
                needRebuild = rebuildTestSources(testConfig, pkgDesc.srcDir, pkgDesc.fqname)
            }
            if (needRebuild) {
                finalTestPkgsMap.add(pkgDesc.fqname, pkgDesc)
            }
        }
        return parallelCompileTests(linkMap, finalTestPkgsMap, testConfig)
    }

    return parallelCompileTests(linkMap, testPkgsMap, testConfig)
}

// Check packages: rebuild if cjo file is changed
func rebuildTestPkgs(testConfig: TestConfig, fqname: PackageFqName): Bool {
    try {
        let binPath: Path = Path(testConfig.globalConfig.targetDir).join(UNITTEST_BIN)
        let cjoFilePath = binPath.join("${fqname}.cjo")
        let testCjoFilePath = binPath.join("${fqname}$test.cjo")
        if (fileExists(cjoFilePath)) {
            return max(FileInfo(cjoFilePath).lastModificationTime.toUnixTimeStamp().toSeconds().toString(),
                FileInfo(binPath.join(getUnittestOutput(fqname.value, testConfig.isCrossCompile)))
                    .lastModificationTime.toUnixTimeStamp().toSeconds().toString()) !=
                    testConfig.incrementalCache[fqname.value]["binTimeStamp"]
        } else if (fileExists(testCjoFilePath)) {
            return max(FileInfo(testCjoFilePath).lastModificationTime.toUnixTimeStamp().toSeconds().toString(),
                FileInfo(binPath.join(getUnittestOutput(fqname.value, testConfig.isCrossCompile)))
                    .lastModificationTime.toUnixTimeStamp().toSeconds().toString()) !=
                    testConfig.incrementalCache[fqname.value]["binTimeStamp"]
        } else {
            return true
        }
    } catch (e: Exception) {
        return true
    }
}

// Check test sources for both mixed and pure test packages.
func rebuildTestSources(testConfig: TestConfig, pkgSrcDir: CJMPSource, pkgName: PackageFqName): Bool {
    try {
        if (getTestSourceHash(pkgSrcDir) != testConfig.incrementalCache[pkgName.value]["sourceHash"]) {
            return true
        }
    } catch (e: Exception) {
        return true
    }

    // Pure test packages are absent from the production build's rebuild list.
    if (!testConfig.testPkgs.contains(pkgName.value)) {
        return false
    }

    for (require in testConfig.packageDepMap[pkgName.value].requires) {
        if (testConfig.rebuildList.contains(require)) {
            return true
        }
    }

    return false
}

// Read the compatibility version recorded in the test incremental cache.
// Returns an empty string when the cache was produced before the compatibility mode was introduced.
func cachedCompatVersion(testConfig: TestConfig): String {
    if (!testConfig.incrementalCache.contains(".compat-version")) {
        return ""
    }
    let info = testConfig.incrementalCache[".compat-version"]
    if (!info.contains("version")) {
        return ""
    }
    return info["version"]
}

// Load test incremental cache
func loadTestIncremental(testConfig: TestConfig): Unit {
    let testCachePath: Path = Path(testConfig.globalConfig.targetDir).join(UNITTEST_BIN).join(INCREMENTAL_CACHE)
    if (!fileExists(testCachePath)) {
        return
    }

    // load json file
    // Package entries contain sourceHash and binTimeStamp.
    // The .testrunner entry contains fileTimeStamp and binTimeStamp.
    var buf: String = ""
    try {
        buf = String.fromUtf8(File.readFrom(testCachePath))
        testConfig.incrementalCache = HashMap<String, HashMap<String, String>>.deserialize(
            DataModel.fromJson(JsonValue.fromStr(buf)))
    } catch (e: Exception) {
        return
    }

    return
}

// Save test incremental cache
func saveTestIncremental(testConfig: TestConfig, testPkgsMap: HashMap<PackageFqName, PkgDescTest>): Bool {
    testConfig.incrementalCache.add(".compat-version", HashMap<String, String>([("version", compatVersion)]))
    let testBinPath: Path = Path(testConfig.globalConfig.targetDir).join(UNITTEST_BIN)
    testConfig.incrementalCache.add(".testrunner",
        HashMap<String, String>([
            ("binTimeStamp", max(
                FileInfo(testBinPath.join("${TestRunner.PKG_FULL_NAME}.cjo"))
                    .lastModificationTime.toUnixTimeStamp().toSeconds(),
                FileInfo(testBinPath.join(makeExeName(TestRunner.PKG_FULL_NAME)))
                    .lastModificationTime.toUnixTimeStamp().toSeconds()).toString()),
            ("fileTimeStamp", FileInfo(testBinPath.join("testrunner.cj"))
                .lastModificationTime.toUnixTimeStamp().toSeconds().toString())]))
    for ((pkgFqName, pkgDesc) in testPkgsMap) {
        let pkgCache = HashMap<String, String>()
        let cjoFilePath = testBinPath.join("${pkgDesc.fqname}.cjo")
        let testCjoFilePath = testBinPath.join("${pkgDesc.fqname}$test.cjo")
        if (fileExists(cjoFilePath)) {
            pkgCache.add("binTimeStamp", max(FileInfo(cjoFilePath).lastModificationTime.
                toUnixTimeStamp().toSeconds(), FileInfo(testBinPath.
                join(getUnittestOutput(pkgDesc.fqname.value, testConfig.isCrossCompile))).lastModificationTime.
                toUnixTimeStamp().toSeconds()).toString())
        } else if (fileExists(testCjoFilePath)) {
            pkgCache.add("binTimeStamp", max(FileInfo(testCjoFilePath).lastModificationTime.
                toUnixTimeStamp().toSeconds(), FileInfo(testBinPath.
                join(getUnittestOutput(pkgDesc.fqname.value, testConfig.isCrossCompile))).lastModificationTime.
                toUnixTimeStamp().toSeconds()).toString())
        } else {
            pkgCache.add("binTimeStamp", "")
        }
        pkgCache.add("sourceHash", getTestSourceHash(pkgDesc.srcDir))
        testConfig.incrementalCache.add(pkgDesc.fqname.value, pkgCache)
    }
    let cacheStr = testConfig.incrementalCache.serialize().toJson().toJsonString()
    return createAndWriteFile(testBinPath.join(INCREMENTAL_CACHE).toString(), cacheStr)
}

// Hash the unordered collection of _test.cj modification times, as PackageSource.incHash does for production sources.
// Include every file's modification time rather than only the maximum; precision depends on FileInfo.
func getTestSourceHash(pkgSrcDir: CJMPSource): String {
    let hash = pkgSrcDir.files()
        .filter { it => it.path.toString().endsWith("_test.cj") }
        .map { it => it.lastModificationTime } |>
        unorderedHash
    return hash.toString()
}

// Create a unittest directory to store middle files.
func checkTestDir(targetDir: String, testPkgsMap: Collection<PkgDescTest>): Bool {
    let testBinPath: String = Path(targetDir).join(UNITTEST_BIN).toString()
    if (!createDirectory(testBinPath)) {
        return false
    }

    let testLogPath: String = Path(targetDir).join(".test-logs").toString()
    if (!createDirectory(testLogPath)) {
        return false
    }

    for (pkgDesc in testPkgsMap) {
        let rootPkgName: String = getRootPkgName(swapOrgName(pkgDesc.fqname.value))
        let logModPath: String = Path(testLogPath).join(rootPkgName).toString()
        if (!createDirectory(logModPath)) {
            return false
        }
    }

    return true
}

func packageTestIfNeeded(pkgInfo: PkgTestInfo, testConfig: TestConfig, pkgDesc: PkgDescTest): Bool {
    return if (pkgDesc.hasTestFiles) {
        packageTest(pkgInfo, testConfig, pkgDesc.hasProdFiles)
    } else {
        true
    }
}

func parallelCompileTests(
    linkMap: HashMap<PackageFqName, Array<String>>,
    testPkgsMap: HashMap<PackageFqName, PkgDescTest>,
    testConfig: TestConfig
): Bool {
    let logger = BoundedFileLogger(testPkgsMap.size)
    logger.start()

    var testFlag: Bool = true
    let testLogPath: Path = Path(testConfig.globalConfig.targetDir).join(".test-logs")
    let sem = Semaphore(maxParallelSize)
    let testFut = ArrayList<Future<Bool>>()
    for ((pkgFqName, pkgDesc) in testPkgsMap) {
        sem.acquire()
        if (pkgDesc.hasTestsInProdFiles && !pkgDesc.hasTestFiles) {
            // If no test files, then generate dummy test file to further run prod package's tests
            DummyTestFile.generateSources(testConfig.globalConfig.targetDir, pkgDesc.fqname.value)
            DummyTestFile.compile(testConfig, pkgDesc, linkMap)
        }
        testFut.add(spawn { =>
            try {
                let rootPkgName: String = getRootPkgName(swapOrgName(pkgDesc.fqname.value))
                let outLogFile = testLogPath.join(rootPkgName).join("${swapOrgName(pkgDesc.fqname.value)}.outlog").toString()
                let errLogFile = testLogPath.join(rootPkgName).join("${swapOrgName(pkgDesc.fqname.value)}.errlog").toString()
                let pkgInfo = PkgTestInfo(
                    pkgDesc.fqname,
                    pkgDesc.srcDir,
                    linkOptions: linkMap[pkgDesc.fqname],
                    outLogFile: outLogFile,
                    errLogFile: errLogFile
                )
                let flag = packageTestIfNeeded(pkgInfo, testConfig, pkgDesc)
                logger.log((pkgInfo.outLogFile, pkgInfo.errLogFile))
                return flag
            } finally {
                sem.release()
                logger.release()
            }
        })
    }

    // Compile test runner
    sem.acquire()
    testFut.add(
        spawn {
            =>
            try {
                TestRunner.generateSources(testConfig)
                return TestRunner.compile(testConfig)
            } finally {
                sem.release()
            }
        })

    for (f in testFut) {
        try {
            let res = f.get() // Wait for the thread to complete
            if (!res) {
                testFlag = false
            }
        } catch (e: Exception) {
            testFlag = false
        }
    }

    if (!logger.unsafeWait()) {
        testFlag = false
    }
    return testFlag
}

class DummyTestFile {
    static func generateSources(targetDir: String, packageName: String): Unit {
        let path = Path(targetDir).join(UNITTEST_BIN).join("._${packageName}_test.cj")
        File.writeTo(path, "package ${packageName}".toArray())
    }

    static func compile(testConfig: TestConfig, pkgDesc: PkgDescTest, linkMap: HashMap<PackageFqName, Array<String>>): Bool {
        let fqname = pkgDesc.fqname
        let cmdList = ArrayList<String>()
        if (testConfig.isCov) {
            cmdList.add("--coverage")
        }
        cmdList.add(all: [])
        cmdList.add(
            Path(testConfig.globalConfig.targetDir).join(UNITTEST_BIN).join("._${fqname}_test.cj").toString())
        cmdList.add(all: ["-o", getOutput(testConfig.globalConfig.targetDir, fqname.value, testConfig.isCrossCompile)])

        let pkgInfo = PkgTestInfo(
            fqname,
            pkgDesc.srcDir,
            linkOptions: linkMap.get(fqname) ?? Array<String>()
        )
        addOptionsForSeparateCompilation(pkgInfo, testConfig)
        cmdList.add("--test-only")
        cmdList.add(all: pkgInfo.linkOptions)

        if (pkgDesc.srcDir.isMultiplatform) {
            let rootName = getRootPkgName(fqname.value)
            let suffix = pkgDesc.srcDir.product.outputSuffix.toString()
            let cjopath = getPath(testConfig.globalConfig.targetDir, rootName, suffix)
            cmdList.add(all: ["--import-path", cjopath])
        } else {
            cmdList.add(all: ["--import-path", testConfig.globalConfig.targetDir])
        }

        for (p in testConfig.globalConfig.cjPathList where directoryExists(p)) {
            cmdList.add(all: ["--import-path", p])
        }

        if (testConfig.isCrossCompile) {
            cmdList.add("--target=${crossCompileTarget}")
        }
        if (!compatVersion.isEmpty()) {
            cmdList.add("--compat-version=${compatVersion}")
        }

        let envBuilder = EnvironmentBuilder()
        envBuilder.prepend(LD_PATH, testConfig.globalConfig.ldPath)
        let env = getVariables()

        if (testConfig.isVerbose || testConfig.profile.verbose) {
            println("Compiling dummy test file: ${getCmdStr(envBuilder.asCliStrings(env), COMPILE_TOOL, cmdList)}")
        }

        return execAndToTerminal(
            COMPILE_TOOL,
            cmdList.toArray(),
            envBuilder: envBuilder,
            originalEnv: env
        )
    }
}

class TestRunner {
    static let PKG_FULL_NAME: String = "std.testrunner"
    static let RUNNER_SOURCE = """
package std.testrunner // Hack to make testRunnerEntryMain not public
import std.unittest.testRunnerEntryMain
main() { testRunnerEntryMain() }"""

    static func generateSources(testConfig: TestConfig): Unit {
        let path = Path(testConfig.globalConfig.targetDir).join(UNITTEST_BIN).join("testrunner.cj")
        if (testConfig.isIncremental && fileExists(path)) {
            return
        }
        File.writeTo(path, TestRunner.RUNNER_SOURCE.toArray())
    }

    static func compile(testConfig: TestConfig): Bool {
        if (testConfig.isIncremental && isIncremental(testConfig)) {
            return true
        }
        let cmdList = ArrayList<String>()
        if (testConfig.isCov) {
            cmdList.add("--coverage")
        }
        cmdList.add(Path(testConfig.globalConfig.targetDir).join(UNITTEST_BIN).join("testrunner.cj").toString())
        if (!compatVersion.isEmpty()) {
            cmdList.add("--compat-version=${compatVersion}")
        }
        cmdList.add(all: ["-o", getOutput(testConfig.globalConfig.targetDir, TestRunner.PKG_FULL_NAME, false)])


        let envBuilder = EnvironmentBuilder()
        envBuilder.prepend(LD_PATH, testConfig.globalConfig.ldPath)
        let env = getVariables()

        if (testConfig.isVerbose || testConfig.profile.verbose) {
            println("Compiling test runner: ${getCmdStr(envBuilder.asCliStrings(env), COMPILE_TOOL, cmdList)}")
        }

        return execAndToTerminal(
            COMPILE_TOOL,
            cmdList.toArray(),
            envBuilder: envBuilder,
            originalEnv: env
        )
    }

    static func exec(testConfig: TestConfig, tests: ExecutableTestProject): Bool {
        let path = Path(testConfig.globalConfig.targetDir).join(UNITTEST_BIN)
        if (!directoryExists(path.toString())) {
            Directory.create(path, recursive: true)
        }
        let configFile = File.createTemp(path)
        try {
            let json = tests.toJson()
            configFile.write(json.toArray())
            let (command, args, envBuilder) = mkExecTestRunnerCommand(testConfig, TestRunner.PKG_FULL_NAME,
                ["--internal-testrunner-input-path=${configFile.info.path}"])
            let env = getVariables()
            if (testConfig.isVerbose || testConfig.profile.verbose) {
                let cmdStr = getCmdStr(envBuilder.asCliStrings(env), command, args)
                println("Executing test runner: ${cmdStr}; with input: ${json}")
            }
            execAndToTerminal(command, args.toArray(), envBuilder: envBuilder, originalEnv: env)
        } finally {
            configFile.close()
            remove(configFile.info.path)
        }
    }

    private static func isIncremental(testConfig: TestConfig): Bool {
        try {
            if (cachedCompatVersion(testConfig) != compatVersion) {
                return false
            }
            let binPath: Path = Path(testConfig.globalConfig.targetDir).join(UNITTEST_BIN)
            return (
                FileInfo(binPath.join("testrunner.cj"))
                    .lastModificationTime.toUnixTimeStamp().toSeconds().toString() ==
                    testConfig.incrementalCache[".testrunner"]["fileTimeStamp"]) &&
                (max(FileInfo(binPath.join("${TestRunner.PKG_FULL_NAME}.cjo"))
                    .lastModificationTime.toUnixTimeStamp().toSeconds(),
                FileInfo(binPath.join(makeExeName(TestRunner.PKG_FULL_NAME)))
                    .lastModificationTime.toUnixTimeStamp().toSeconds()).toString() ==
                testConfig.incrementalCache[".testrunner"]["binTimeStamp"])
        } catch (e: Exception) {
            return false
        }
    }
}

func execAllTests(testPkgsMap: HashMap<PackageFqName, PkgDescTest>, testConfig: TestConfig): Bool {
    if (!testConfig.skipBuild && (testConfig.noRun || testConfig.isVerbose)) {
        println("   Finished `test` profile compilation")
        // Note: Currently IDE relies on the message below to find correct path to test executable.
        println("   Executable files at `${Path(testConfig.globalConfig.targetDir).join(UNITTEST_BIN)}`")
    }

    if (testConfig.noRun || testConfig.isCrossCompile) {
        return true
    }

    var execTestFlag = true

    let (flag, tests) = makeExecutableTests(testConfig, testPkgsMap.values())
    execTestFlag &&= flag
    if (!TestRunner.exec(testConfig, tests)) {
        execTestFlag = false
    }
    if (!collectAllCovData(testConfig, testPkgsMap.values())) {
        execTestFlag = false
    }

    return deleteDirectory(BUILD_GCNO_OUTPUT) && deleteDirectory(TEST_GCNO_OUTPUT) && execTestFlag
}

func makeExecutableTests(testConfig: TestConfig, pkgFullNames: Collection<PkgDescTest>): (Bool, ExecutableTestProject) {
    let moduleNameToPackages = HashMap<String, ArrayList<ExecutableTestPackage>>()
    var successFlag = true
    for (pkgDesc in pkgFullNames) {
        if (!pkgDesc.hasTestFiles && !pkgDesc.hasTestsInProdFiles) {
            continue
        }
        if (!validateOutputAndReport(testConfig.globalConfig.targetDir, pkgDesc.fqname.value, testConfig.isCrossCompile)) {
            successFlag = false
            continue
        }
        let rootPkgName = getRootPkgName(pkgDesc.fqname.value)
        let executeCommand = mkExecTestPackageCommand(testConfig, pkgDesc.fqname.value)
        let packageInfo = ExecutableTestPackage(pkgDesc.fqname.value, executeCommand)
        if (let Some(packages) <- moduleNameToPackages.get(rootPkgName)) {
            packages.add(packageInfo)
        } else {
            moduleNameToPackages.add(rootPkgName, ArrayList([packageInfo]))
        }
    }
    let modules = ArrayList<ExecutableTestModule>()
    for ((rootPkgName, packages) in moduleNameToPackages) {
        modules.add(ExecutableTestModule(rootPkgName, packages.toArray()))
    }
    (successFlag, ExecutableTestProject(modules.toArray()))
}

func validateOutputAndReport(targetDir: String, pkgFullName: String, isCross: Bool): Bool {
    let output = getOutput(targetDir, pkgFullName, isCross)
    if (!fileExists(output)) {
        eprintln("Error: failed to show unittest result, " +
            "please generate the '${output}' file with '--no-run' option first")
        false
    } else {
        true
    }
}

func collectAllCovData(testConfig: TestConfig, pkgFullNames: Collection<PkgDescTest>): Bool {
    var successFlag = true
    for (pkgDesc in pkgFullNames) {
        if (!collectCovData(testConfig.isCov, pkgDesc.fqname.value)) {
            successFlag = false
        }
    }
    successFlag
}

func backupGcnoData(isCov: Bool, outputDir: String): Bool {
    if (!isCov) {
        return true
    }

    if (!createDirectory(outputDir)) {
        return false
    }

    for (subFile in getFileList(DIR_CURRENT)) {
        let filePath = subFile.path.toString()
        if (filePath.endsWith(".gcno")) {
            exec("${MOVE_COMMAND} *.gcno ${outputDir} ${REMOVE_OUTPUT}")
            break
        }
    }

    return true
}

public func getUnittestOutput(output: String, isCross: Bool): String {
    if (isCross) {
        return makeTargetExeName(output, crossCompileTarget)
    }
    return makeExeName(output)
}

func verifyConfigForTest(cfg: TomlInfo, testConfig: TestConfig): Bool {
    let configFilePath: String = Path(DIR_CURRENT).join(CONFIG_FILE_NAME).toString()
    if (!cfg.checkJsonEnvVars()) {
        return false
    }
    cfg.replaceJsonEnvVars()

    if (!safeCheck(cfg.pkg.targetDir, configFilePath)) {
        return false
    }

    if (!ltoValueCheck(testConfig.profile.ltoValue, configFilePath)) {
        return false
    }

    if (!testConfig.profile.ltoValue.isEmpty()) {
        testConfig.isLto = supportLtoForCurrentTarget()
        testConfig.ltoValue = testConfig.profile.ltoValue
    }

    if (!verifyTargetConfig(cfg.targetConfigMap, DIR_CURRENT, configFilePath, WorkspaceCheckOptions(isTest: true))) {
        return false
    }

    return combineDevDependencies(cfg)
}

public func combineDevDependencies(tomlInfo: TomlInfo): Bool {
    for ((devDepName, devDep) in tomlInfo.testDependencies) {
        if (tomlInfo.dependencies.contains(devDepName)) {
            var dep = tomlInfo.dependencies[devDepName]
            let (isAlternative, errInfo) = dep.isAlternative(devDep)
            if (!errInfo.isEmpty()) {
                eprintln("Error: modules with name '${devDepName}' in dependency tree are conflicted, " +
                    "which is detected from test-dependencies. " +
                    "Please check test-dependencies config in ${Path(DIR_CURRENT).join(CONFIG_FILE_NAME).toString()}")
                eprintln(errInfo)
                return false
            }
            if (!isAlternative) {
                continue
            }
        }
        tomlInfo.dependencies.add(devDepName, devDep)
    }
    return true
}

// Serialization should remain compatible std.unittest.
struct ExecutableTestProject <: Serializable<ExecutableTestProject> {
    ExecutableTestProject(let testModules: Array<ExecutableTestModule>) {}
    static let API_VERSION = 2

    public func serialize(): DataModel {
        DataModelStruct()
            .add(field<Int64>("apiVersion", API_VERSION))
            .add(field<Array<ExecutableTestModule>>("testModules", testModules))
    }

    public static func deserialize(_: DataModel): ExecutableTestProject {
        throw Exception("Implemented in std.unittest")
    }

    func toJson(): String {
        this.serialize().toJson().toString()
    }
}

// Serialization should remain compatible std.unittest.
struct ExecutableTestModule <: Serializable<ExecutableTestModule> {
    ExecutableTestModule(let name: String, let testPackages: Array<ExecutableTestPackage>) {}

    public func serialize(): DataModel {
        DataModelStruct()
            .add(field<String>("name", name))
            .add(field<Array<ExecutableTestPackage>>("testPackages", testPackages))
    }

    public static func deserialize(_: DataModel): ExecutableTestModule {
        throw Exception("Implemented in std.unittest")
    }
}

// Serialization should remain compatible std.unittest.
struct ExecutableTestPackage <: Serializable<ExecutableTestPackage> {
    ExecutableTestPackage(let name: String, let executeCommand: TestPackageExecuteCommand) {}

    public func serialize(): DataModel {
        DataModelStruct()
            .add(field<String>("name", name))
            .add(field<TestPackageExecuteCommand>("executeCommand", executeCommand))
    }

    public static func deserialize(_: DataModel): ExecutableTestPackage {
        throw Exception("Implemented in std.unittest")
    }
}

// Serialization should remain compatible std.unittest.
struct TestPackageExecuteCommand <: Serializable<TestPackageExecuteCommand> {
    TestPackageExecuteCommand(
        public let command: String,
        public let args: Array<String>,
        public let env: Map<String, String>
    ) {}

    public func serialize(): DataModel {
        DataModelStruct()
            .add(field<String>("command", command))
            .add(field<Array<String>>("args", args))
            .add(field<HashMap<String, String>>("env", HashMap<String, String>(env)))
    }

    public static func deserialize(_: DataModel): TestPackageExecuteCommand {
        throw Exception("Implemented in std.unittest")
    }
}

// Support structure which contains only the information from ResolveItem struct relevant to compilation and
// execution of the tests
@Derive[Hashable]
struct PkgDescTest {
    PkgDescTest(
        let fqname: PackageFqName,
        @DeriveExclude let srcDir: CJMPSource,
        @DeriveExclude let hasTestFiles: Bool,
        @DeriveExclude let hasProdFiles: Bool,
        @DeriveExclude let hasTestsInProdFiles: Bool
    ) {}
}

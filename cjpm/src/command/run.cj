// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

package cjpm.command

import std.collection.*
import std.regex.*
import cjpm.implement.*
import cjpm.config.*

let RUN_SHORT_OPTION: String = "gV"
let RUN_LONG_OPTION: Array<String> = ["verbose", "skip-build", "name=", "build-args=", "run-args=", "target-dir=",
    "skip-script", "enable-features=", "no-feature-deduce", "compat-version="]

class RunCommand <: Handle {
    private let RUN_USAGE: String = """
Compile and run an executable product.

Usage:
  cjpm run [option]

Available options:
  -h, --help                  help for run
  --name <value>              name of the executable product to run, default to 'main'
  --build-args <value>        the arguments to pass to the build process
  --skip-build                skip compile, only run the executable product
  --run-args <value>          the arguments to pass to the executable product
  --target-dir <value>        specify target directory
  --compat-version <value>    generate artifacts according to the specified compatibility version
  --enable-features <value>   explicitly specify comma-separated list of features to be enabled
  --no-feature-deduce         disables auto-enabling of features, deduced from other options, machine properties, etc.
  -g                          enable debug version
  -V, --verbose               enable verbose
  --skip-script               disable script 'build.cj'
  -- <values>                 pass all arguments after '--' to the executable product."""
  

    init(args: Array<String>) {
        this.cmdName = args[0]
        this.arguments = args[1..] // remove run itself
        this.shortOptionSpec = RUN_SHORT_OPTION
        this.longOptionSpecs = RUN_LONG_OPTION
    }

    public override func printPass(): Unit {
        print("\ncjpm run finished\n")
    }

    func handleUnparseArgs(unparseArgs: Array<String>): Bool {
        if (unparseArgs.isEmpty()) {
            return true
        }

        if (unparseArgs.contains("--name")) {
            eprintln("Error: the '--name' option needs a value")
            return false
        }

        if (unparseArgs.contains("--build-args")) {
            eprintln("Error: the '--build-args' option needs a value")
            return false
        }

        if (unparseArgs.contains("--run-args")) {
            eprintln("Error: the '--run-args' option needs a value")
            return false
        }

        if (unparseArgs.contains("--target-dir")) {
            eprintln("Error: the '--target-dir' option needs a value")
            return false
        }

        if (unparseArgs.contains("--compat-version")) {
            eprintln("Error: the '--compat-version' option needs a value")
            return false
        }

        if (unparseArgs.contains("--enable-features")) {
            if (state.isExperimental) {
                eprintln("Error: the '--enable-features' option needs a value")
                return false
            } else {
                eprintln("Error: `--enable-features` is part of experimental Cangjie Multiplatform feature, " +
                    "please enable `experimental = true` in cjpm.toml of this project")
                return false
            }
        }

        eprintln("Error: unknown command '${unparseArgs[0]}' for cjpm run")
        return false
    }

    public override func printHelp(): Unit {
        println(RUN_USAGE)
        return
    }

    // Split arguments at the first standalone '--': options before it, run arguments after it.
    func splitRunArgs(allArgs: Array<String>): (Array<String>, ArrayList<String>) {
        var beforeRunArgs: ArrayList<String> = ArrayList<String>()
        var afterRunArgs: ArrayList<String> = ArrayList<String>()
        var isInRange: Bool = false
        for (nowArg in allArgs) {
            if (nowArg == "--" && !isInRange) {
                isInRange = true
                continue
            }

            if (!isInRange) {
                beforeRunArgs.add(nowArg)
            } else {
                afterRunArgs.add(nowArg)
            }
        }
        return (beforeRunArgs.toArray(), afterRunArgs)
    }

    // Parses the run options, confirms the compat target and checks unknown arguments in
    // sequence; returns the run config when all steps pass.
    func prepareRunOptions(arguments: Array<String>): Option<RunConfig> {
        let beforeArgs = splitRunArgs(arguments)[0]
        let (argMap, unparseArgs) = getParseOption(beforeArgs, RUN_SHORT_OPTION, RUN_LONG_OPTION)
        if (!handleUnparseArgs(unparseArgs)) {
            return None
        }
        if (!handleCompatVersionOption(beforeArgs, RUN_SHORT_OPTION, RUN_LONG_OPTION, argMap)) {
            return None
        }
        let runConfig = RunConfig()
        if (!handleRunOptions(argMap, splitRunArgs(arguments)[1], runConfig)) {
            return None
        }
        return Some(runConfig)
    }

    func handleRunOptions(argMap: HashMap<String, String>, afterRunArgs: ArrayList<String>, runConfig: RunConfig): Bool {
        runConfig.isVerbose = getBoolOption(argMap, "-V", "--verbose")
        runConfig.isDebug = getBoolOption(argMap, "-g")
        runConfig.skipBuild = getBoolOption(argMap, "--skip-build")
        runConfig.buildArgs = getArgValue(argMap, "--build-args")[0]
        runConfig.runArgs = getArgValue(argMap, "--run-args")[0]
        let (val, succ) = getArgValue(argMap, "--enable-features")
        if (!state.isExperimental && succ) {
            eprintln("Error: `--enable-features` is part of experimental Cangjie Multiplatform feature, " +
                "please enable `experimental = true` in cjpm.toml of this project")
            return false
        }
        runConfig.enableFeatures = val
        runConfig.newRunArgs = afterRunArgs
        runConfig.globalConfig.isSkipScript = getBoolOption(argMap, "--skip-script")
        runConfig.globalConfig.noFeatureDeduce = getBoolOption(argMap, "--no-feature-deduce")
        if (!state.isExperimental && runConfig.globalConfig.noFeatureDeduce) {
            eprintln("Error: `--no-feature-deduce` is part of experimental Cangjie Multiplatform feature, " +
                "please enable `experimental = true` in cjpm.toml of this project")
            return false
        }

        let (runName, nameFlag) = getArgValue(argMap, "--name")
        if (nameFlag) {
            if (runName.isEmpty()) {
                eprintln("Error: the name of the executable product can't be empty")
                return false
            }
            if (Regex(REGEXP_OUTPUT_NAME).find(runName).isNone()) {
                eprintln("Error: the '--name' option expects a valid executable name, e.g. '${EXAMPLE_OUTPUT_NAME}'")
                return false
            }
            runConfig.name = runName
        }

        if (let Some(dir) <- handleTargetDirOption(argMap)) {
            runConfig.targetPath = dir
        } else {
            return false
        }
        return true
    }

    public override func handleCommand(): Bool {
        let runConfig = prepareRunOptions(this.arguments) ?? return false
        if (!execPreRun(runConfig)) {
            return false
        }

        return doRun(runConfig)
    }
}

func execPreRun(runConfig: RunConfig): Bool {
    if (runConfig.skipBuild) {
        return true
    }

    let buildOption = ArrayList<String>()
    buildOption.add("build")
    buildOption.add(all: extractOptionByString(runConfig.buildArgs))
    buildOption.add("-i")
    if (runConfig.isDebug) {
        buildOption.add("-g")
    }
    if (runConfig.isVerbose) {
        buildOption.add("-V")
    }
    if (!runConfig.enableFeatures.isEmpty()) {
        if (state.isExperimental) {
            buildOption.add("--enable-features=${runConfig.enableFeatures}")
        } else {
            eprintln("Error: `--enable-features` is part of experimental Cangjie Multiplatform feature, " +
                "please enable `experimental = true` in cjpm.toml of this project")
            return false
        }
    }
    if (!runConfig.targetPath.isEmpty()) {
        buildOption.add("--target-dir=${runConfig.targetPath}")
    }
    if (runConfig.globalConfig.isSkipScript) {
        buildOption.add("--skip-script")
    }
    if (runConfig.globalConfig.noFeatureDeduce) {
        buildOption.add("--no-feature-deduce")
    }

    let cmdHandler = CommandFactory().createCommandHandler(buildOption.toArray())
    if (hasHelpCommand(cmdHandler)) {
        return true
    }
    return cmdHandler.handleCommand()
}

// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

package cjpm.implement

import std.collection.*
import cjpm.config.*
import std.env.*
import std.fs.*

@When[os == "macOS"]
private func exportCjlintDylib(): ?EnvironmentBuilder {
    if (let Some(home) <- getVariable("CANGJIE_HOME")) {
        let builder = EnvironmentBuilder()
        builder.prepend(LD_PATH, "${home}/tools/lib")
        return builder
    }
    return None
}

@When[os != "macOS"]
private func exportCjlintDylib(): ?EnvironmentBuilder {
    return None
}

// Use cjlint to check codes in srcDir
func buildCodeCheck(buildConfig: BuildConfig): Bool {
    if (!buildConfig.isLint) {
        return true
    }
    var tomlInfo = loadModuleFile(DIR_CURRENT) ?? return false
    return doLint(tomlInfo, buildConfig.isVerbose, targetDir: buildConfig.globalConfig.targetDir)
}

func doLint(tomlInfo: TomlInfo, isVerbose: Bool, targetDir!: String = TARGET): Bool {
    if (state.isExperimental) {
        var totalflag = true
        var hasErrors = false
        let cjlintEnv = exportCjlintDylib()
        for (path in tomlInfo.pkg.actualSources.allPaths) {
            // Default operation: cjlint -f srcDir
            if (isVerbose) {
                let cmdStr: String = "cjlint -f ${path} 2>&1"
                println("check codes in ${path}: ${cmdStr}")
            }
            let (flag, outInfo, errInfo) = execWithOutput("cjlint", ArrayList<String>(["-f", path.toString()]),
                envBuilder: cjlintEnv, spawnForScript: true)
            let output: String = errInfo + outInfo
            print(output)
            totalflag &&= flag
            hasErrors ||= output.contains("error:") || output.contains("error\u{1B}[0m:")
        }

        if (!totalflag) {
            return false
        }
        if (hasErrors) {
            eprintln("Error: code specifications with level 'MANDATORY' are violated, please check related files")
            deleteDirectory(targetDir)
            return false
        }
        return true
    } else {
        // Default operation: cjlint -f srcDir
        if (isVerbose) {
            let cmdStr: String = "cjlint -f ${tomlInfo.pkg.srcDir.value} 2>&1"
            println("check codes in ${tomlInfo.pkg.srcDir.value}: ${cmdStr}")
        }
        let cjlintEnv = exportCjlintDylib()
        let (flag, outInfo, errInfo) = execWithOutput("cjlint", ArrayList<String>(["-f", tomlInfo.pkg.srcDir.value]),
            envBuilder: cjlintEnv, spawnForScript: true)
        let output: String = errInfo + outInfo
        print(output)
        if (!flag) {
            return false
        }
        if (output.contains("error:") || output.contains("error\u{1B}[0m:")) {
            eprintln("Error: code specifications with level 'MANDATORY' are violated, please check related files")
            deleteDirectory(targetDir)
            return false
        }
        return true
    }
}
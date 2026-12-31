// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

package cjpm.config

public func replaceNativeInfo(oriInfo: TargetInfo, newInfo: TargetInfo): Unit {
    oriInfo.compileOption = combineOptionString(oriInfo.compileOption, newInfo.compileOption)
    oriInfo.overrideCompileOption = combineOptionString(oriInfo.overrideCompileOption, newInfo.overrideCompileOption)
    oriInfo.linkOption = combineOptionString(oriInfo.linkOption, newInfo.linkOption)
    return
}

public func makeTargetMacroName(fileName: String, target: String): String {
    let processedFileName = swapOrgName(fileName)
    if (target.contains("mingw32") || target.contains("windows-gnu")) {
        return "lib-macro_${processedFileName}.dll"
    } else if (target.contains("apple-ios") || target.contains("darwin")) {
        return "lib-macro_${processedFileName}.dylib"
    } else {
        return "lib-macro_${processedFileName}.so"
    }
}

public func makeTargetDylibName(fileName: String, target: String): String {
    let processedFileName = swapOrgName(fileName)
    if (target.contains("mingw32") || target.contains("windows-gnu")) {
        return "lib${processedFileName}.dll"
    } else if (target.contains("apple-ios") || target.contains("darwin")) {
        return "lib${processedFileName}.dylib"
    } else {
        return "lib${processedFileName}.so"
    }
}

public func makeTargetExeName(exeName: String, target: String): String {
    let processedFileName = swapOrgName(exeName)
    if (target.contains("mingw32") || target.contains("windows-gnu")) {
        if (!processedFileName.endsWith(".exe")) {
            return "${processedFileName}.exe"
        }
    }
    return processedFileName
}

public func makeTargetObjName(objName: String, target: String): String {
    let processedFileName = swapOrgName(objName)
    if (target.contains("mingw32") || target.contains("windows-gnu")) {
        return "${processedFileName}.obj"
    }
    return "${processedFileName}.o"
}
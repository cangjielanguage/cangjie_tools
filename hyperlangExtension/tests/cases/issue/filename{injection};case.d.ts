// Copyright (c) Huawei Technologies Co., Ltd. 2026. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

// Regression test for issue #1016: characters that can break out of a Cangjie
// identifier ('{', '}', ';') must be replaced before building AutoGenType names.
export interface FilenameInjectionHolder {
    value: string | number;
}

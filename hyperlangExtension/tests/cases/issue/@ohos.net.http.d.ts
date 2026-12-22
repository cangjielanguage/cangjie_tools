// Copyright (c) Huawei Technologies Co., Ltd. 2026. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

// Regression test for issue #1016: '@' and '.' in a .d.ts file name must be
// sanitized before being embedded into AutoGenType*In<fileName> identifiers.
export interface OhosNetHttpHolder {
    value: string | number;
}

// Copyright (c) Huawei Technologies Co., Ltd. 2026. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

macro package completion_macros

import std.ast.*

public macro Linked(_: Tokens): Tokens {
    return quote(public prop vm: Model { get() { Model() } })
}

public macro Panel(input: Tokens): Tokens {
    let view = (parseDecl(input) as ClassDecl).getOrThrow()
    var members = Tokens()
    for (member in view.body.decls) {
        members = members + quote($member)
    }
    return quote(public class View { $members })
}

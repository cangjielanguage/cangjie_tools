// Copyright (c) Huawei Technologies Co., Ltd. 2026. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

package interpolation_chain

class Foo {
    public func bar(): String {
        "x"
    }
}

func makeFoo(): Foo {
    return Foo()
}

main() {
    let message = "content ${makeFoo().bar()}"
    println(message)
    return 0
}

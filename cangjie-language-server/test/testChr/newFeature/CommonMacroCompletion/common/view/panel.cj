// Copyright (c) Huawei Technologies Co., Ltd. 2026. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

@NonProduct
features {}
package completion_model.view

import completion_macros.*

public class Model {
    public let detail: Int64 = 1
}

@Panel
public class View {
    @Linked
    public var vm: Model = Model()

    public func inspect(): Int64 {
        this.vm.detail
    }
}

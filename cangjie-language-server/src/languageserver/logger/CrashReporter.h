// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#ifndef LSPSERVER_CRASHREPORTER_H
#define LSPSERVER_CRASHREPORTER_H

#include <cstddef>
#include <string>

namespace ark {
class CrashReporter {
public:
    static void RegisterHandlers();
    static void RecordMessageSize(size_t bytes);
    static void RecordCompilerEvent(const std::string &name, bool started);
};
} // namespace ark

#endif // LSPSERVER_CRASHREPORTER_H

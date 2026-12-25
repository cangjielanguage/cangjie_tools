// Copyright (c) Huawei Technologies Co., Ltd. 2026. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#ifndef CJFMT_DIRECTORY_H
#define CJFMT_DIRECTORY_H

#include <cstdio>
#include <memory>
#include <string>
#include <vector>

namespace Cangjie::Format {
#ifdef _WIN32
using Directory = std::shared_ptr<void>;
#else
struct DirectoryFd;
using Directory = std::shared_ptr<DirectoryFd>;
#endif
using FileStream = std::unique_ptr<std::FILE, decltype(&std::fclose)>;

enum class FileAccess { READ, IN_PLACE, OUTPUT };

Directory OpenRoot(const std::string& path, bool create);
bool CollectSources(const Directory& root, std::vector<std::string>& files);
FileStream OpenDirectoryFile(const Directory& root, const std::string& relative, FileAccess access);
} // namespace Cangjie::Format
#endif // CJFMT_DIRECTORY_H

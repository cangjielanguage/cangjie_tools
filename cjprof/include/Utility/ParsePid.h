// Copyright (c) Huawei Technologies Co., Ltd. 2026. All rights reserved.
// Licensed under Apache-2.0 with Runtime Library Exception.

#ifndef CJPROF_PARSE_PID_H
#define CJPROF_PARSE_PID_H

#include <cerrno>
#include <cstdlib>
#include <limits>
#include <sys/types.h>

inline bool ParsePid(const char *text, pid_t &pid)
{
    errno = 0;
    char *end = nullptr;
    long long value = std::strtoll(text, &end, 10);
    if (end == text || *end != '\0' || errno == ERANGE || value <= 0 ||
        value > std::numeric_limits<pid_t>::max()) {
        return false;
    }
    pid = static_cast<pid_t>(value);
    return true;
}

#endif

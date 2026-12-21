// Copyright (c) Huawei Technologies Co., Ltd. 2026. All rights reserved.
// Licensed under Apache-2.0 with Runtime Library Exception.

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <string>
#include "Utility/ParsePid.h"

int main()
{
    pid_t pid = 17;
    for (const char *text : {"", "abc", "0", "-1", "123x", "999999999999999999999999"}) {
        assert(!ParsePid(text, pid));
        assert(pid == 17);
    }
    errno = ERANGE;
    assert(ParsePid("123", pid) && pid == 123);
    const auto maximum = std::to_string(std::numeric_limits<pid_t>::max());
    assert(ParsePid(maximum.c_str(), pid));
    const auto overflow = std::to_string(static_cast<unsigned long long>(std::numeric_limits<pid_t>::max()) + 1);
    assert(!ParsePid(overflow.c_str(), pid));
}

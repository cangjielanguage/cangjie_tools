// Copyright (c) Huawei Technologies Co., Ltd. 2026. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include "Format/Directory.h"
#include <cstdlib>
#include <fstream>
#include <sys/stat.h>
#include <unistd.h>

using namespace Cangjie::Format;

namespace {
void Check(bool passed, const char* step)
{
    if (!passed) {
        std::fprintf(stderr, "Directory test failed at %s\n", step);
        std::exit(EXIT_FAILURE);
    }
}
} // namespace

int main()
{
    char work[] = "cjfmt-test-XXXXXX";
    Check(mkdtemp(work) && chdir(work) == 0, "create workspace");
    Check(mkdir("src", S_IRWXU) == 0 && mkdir("src/sub", S_IRWXU) == 0 &&
        mkdir("outside", S_IRWXU) == 0, "mkdir");
    constexpr auto file = "src/sub/a.cj";
    std::ofstream(file) << "inside";
    std::ofstream("outside/a.cj") << "outside";
    auto root = OpenRoot("src", false);
    std::vector<std::string> files;
    Check(root && CollectSources(root, files) && files == std::vector<std::string>{"sub/a.cj"}, "scan");

    if (geteuid() != 0) {
        Check(chmod("src/sub", S_IXUSR) == 0, "deny enumeration");
        std::vector<std::string> partial;
        Check(!CollectSources(root, partial), "unreadable subtree");
        Check(chmod("src/sub", S_IRWXU) == 0, "restore permissions");
    }

    // Change one entry after enumeration, without a timing-dependent race.
    auto reject = [&root, &files](const char* step) {
        for (auto mode : {FileAccess::READ, FileAccess::IN_PLACE, FileAccess::OUTPUT}) {
            Check(!OpenDirectoryFile(root, files.front(), mode), step);
        }
    };
    Check(rename("src/sub", "saved") == 0 && symlink("../outside", "src/sub") == 0, "replace directory");
    reject("linked parent");
    Check(unlink("src/sub") == 0 && rename("saved", "src/sub") == 0, "restore directory");
    Check(unlink(file) == 0 && mkfifo(file, S_IRUSR | S_IWUSR) == 0, "create pipe");
    reject("pipe");
    Check(unlink(file) == 0 && symlink("../../outside/a.cj", file) == 0, "create symlink");
    reject("symlink");
    Check(unlink(file) == 0 && link("outside/a.cj", file) == 0, "create hard link");
    reject("hard link");
    Check(std::ifstream("outside/a.cj").get() == 'o', "outside file intact");
    Check(unlink(file) == 0 && rename("src", "moved") == 0 && symlink("outside", "src") == 0, "replace root");
    std::ofstream("moved/sub/a.cj") << "inside";
    auto input = OpenDirectoryFile(root, files.front(), FileAccess::READ);
    Check(input && std::fgetc(input.get()) == 'i', "held root");

    Check(unlink("src") == 0 && unlink("moved/sub/a.cj") == 0 && unlink("outside/a.cj") == 0, "unlink");
    Check(rmdir("moved/sub") == 0 && rmdir("moved") == 0 && rmdir("outside") == 0, "rmdir");
    Check(chdir("..") == 0 && rmdir(work) == 0, "remove workspace");
}

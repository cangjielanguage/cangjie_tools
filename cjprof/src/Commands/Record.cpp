// Copyright (c) Huawei Technologies Co., Ltd. 2025-2026. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0 
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include <cerrno>
#include <cinttypes>
#include <cstdlib>
#include <getopt.h>
#include <fstream>
#include <limits>
#include <strings.h>
#include "Symbol/Elf.h"
#include "Commands/Record.h"
#include "Recorder/LinuxRecorder.h"
#include "Utility/ParsePid.h"

int Record::Execute(int argc, char **argv)
{
    Recorder::Cfg cfg;
    const auto result = ParseArgs(argc, argv, cfg);
    if (result != ParseResult::RUN) {
        return result == ParseResult::HELP ? OK : ERR;
    }

    Recorder *recorder = &LinuxRecorder::GetInstance();

    recorder->Configure(cfg);
    if (!recorder->Start()) {
        return ERR;
    }

    recorder->Stop();

    return OK;
}

void Record::PrintHelp()
{
    static const char *help =
        " Usage: cjprof record [<options>] [<command>]\n"
        "    or: cjprof record [<options>] -- <command> [<options>]\n"
        "\n"
        "    -f, --freq <freq>     profile at this frequency\n"
        "    -h, --help            show this help message\n"
        "    -o, --output <file>   output file name, default to 'cjprof.data'\n"
        "    -p, --pid <pid>       record events on existing process id\n";
    printf("%s\n", help);
}

static bool ReadMaxFreq(uint64_t &maxFreq)
{
    std::ifstream ifs("/proc/sys/kernel/perf_event_max_sample_rate");
    std::string line;
    if (!std::getline(ifs, line) || line.empty() || line.find_first_not_of("0123456789") != std::string::npos) {
        return false;
    }
    errno = 0;
    const auto value = std::strtoull(line.c_str(), nullptr, 10);
    if (errno == ERANGE || value == 0 || value > std::numeric_limits<uint64_t>::max()) {
        return false;
    }
    maxFreq = static_cast<uint64_t>(value);
    return true;
}

static bool ParseFreq(const char *arg, uint64_t &freq)
{
    uint64_t maxFreq = 0;
    const bool hasMaxFreq = ReadMaxFreq(maxFreq);
    if (strcasecmp(arg, "max") == 0) {
        if (!hasMaxFreq) {
            fprintf(stderr, "error: Cannot read a valid frequency from /proc/sys/kernel/perf_event_max_sample_rate.\n");
            return false;
        }
        freq = maxFreq;
        printf("info: Using a maximum frequency rate of %" PRIu64 " Hz.\n", freq);
        return true;
    }

    errno = 0;
    char *endPtr = nullptr;
    const long value = std::strtol(arg, &endPtr, 10);
    if (endPtr == arg || *endPtr != '\0' || errno == ERANGE || value <= 0) {
        printf("warning: Invalid frequency value, use the default value (%" PRIu64 " Hz).\n", freq);
        return true;
    }

    freq = static_cast<uint64_t>(value);
    if (hasMaxFreq && freq > maxFreq) {
        freq = maxFreq;
        printf("warning: Maximum frequency rate (%" PRIu64 " Hz) exceeded, throttling from %ld Hz to %" PRIu64
            " Hz.\n",
            maxFreq, value, maxFreq);
    }
    return true;
}

Command::ParseResult Record::ParseArgs(int argc, char **argv, Recorder::Cfg &cfg)
{
    static option longOpts[] = {
        { "freq", required_argument, nullptr, 'f' },
        { "help", no_argument, nullptr, 'h' },
        { "output", required_argument, nullptr, 'o' },
        { "pid", required_argument, nullptr, 'p' },
        { 0, 0, nullptr, 0 }
    };

    bool interrupted = false;
    while (!interrupted) {
        int c = getopt_long(argc, argv, "f:ho:p:", longOpts, nullptr);
        if (c == -1)
            break;

        switch (c) {
            case 'f':
                if (!ParseFreq(optarg, cfg.freq)) {
                    return ParseResult::ERROR;
                }
                break;

            case 'o':
                cfg.output = optarg;
                break;

            case 'p':
            {
                pid_t pid;
                if (!ParsePid(optarg, pid)) {
                    fprintf(stderr, "error: Invalid pid '%s'.\n", optarg);
                    return ParseResult::ERROR;
                }
                cfg.pid = pid;
                cfg.mode = Recorder::Cfg::ATTACH;
                break;
            }

            case 'h':
                PrintHelp();
                return ParseResult::HELP;
            default:
                interrupted = true;
                break;
        }
    }

    if (!interrupted && (optind < argc)) {
        cfg.mode = Recorder::Cfg::LAUNCH;
        cfg.argv = &argv[optind];
    }

    if (interrupted || (cfg.mode == Recorder::Cfg::INVALID)) {
        PrintHelp();
        return ParseResult::ERROR;
    }

    return ParseResult::RUN;
}

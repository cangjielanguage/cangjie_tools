// Copyright (c) Huawei Technologies Co., Ltd. 2025-2026. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0 
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include <getopt.h>
#include <cstdint>
#include <fstream>
#include <limits>
#include "Data/Hprof.h"
#include "Reporter/FlameGraph.h"
#include "Reporter/FlatReporter.h"
#include "Commands/Report.h"

int Report::Execute(int argc, char **argv)
{
    Reporter::Cfg cfg;
    const auto result = ParseArgs(argc, argv, cfg);
    if (result != ParseResult::RUN) {
        return result == ParseResult::HELP ? OK : ERR;
    }
    std::ifstream ifs(cfg.input, std::ios::binary);
    char *canonicalPath = realpath(cfg.input.c_str(), nullptr);
    if (canonicalPath == nullptr) {
        return ERR;
    }
    free(canonicalPath);
    if (ifs.fail()) {
        fprintf(stderr, "error: Open file '%s' failed.\n", cfg.input.c_str());
        return ERR;
    }

    ifs.seekg(0, ifs.end);
    const std::streamoff size = ifs.tellg();
    std::string data;
    if (size < 0 || size > std::numeric_limits<std::streamsize>::max() ||
        static_cast<std::uintmax_t>(size) > data.max_size()) {
        fprintf(stderr, "error: Cannot determine '%s' file size.\n", cfg.input.c_str());
        return ERR;
    }
    ifs.seekg(0, ifs.beg);
    if (!ifs) {
        fprintf(stderr, "error: Cannot seek input file '%s'.\n", cfg.input.c_str());
        return ERR;
    }

    data.resize(static_cast<size_t>(size));
    ifs.read(data.data(), size);
    const auto bytesRead = ifs.gcount();
    if (!ifs || bytesRead != size) {
        fprintf(stderr, "error: Cannot read complete input file '%s' (expected %lld bytes, read %lld).\n",
            cfg.input.c_str(), static_cast<long long>(size), static_cast<long long>(bytesRead));
        return ERR;
    }

    Hprof hprof;
    if (!hprof.Parse(data)) {
        return ERR;
    }

    auto strings = hprof.GetStrings();
    auto frames = hprof.GetFrames();
    auto stackTraces = hprof.GetStackTraces();
    auto cpuSamples = hprof.GetCpuSamples();
    std::vector<Reporter::StackTraceSample> stackTraceSamples;
    for (auto samples : cpuSamples) {
        for (auto stackTrace : samples.second.stackTraces) {
            stackTraceSamples.push_back({ std::vector<std::string>(), stackTrace.second });
            auto stackTraceIdx = stackTrace.first;
            auto trace = stackTraces.find(stackTraceIdx);
            if (trace == stackTraces.end()) {
                fprintf(stderr, "error: Sample references a missing stack trace (%u).\n", stackTraceIdx);
                return ERR;
            }
            for (auto frameId : trace->second.frames) {
                auto frame = frames.find(frameId);
                if (frame == frames.end() || strings.find(frame->second.name) == strings.end()) {
                    fprintf(stderr, "error: Stack trace references a missing frame or function name.\n");
                    return ERR;
                }
                stackTraceSamples.back().stackTrace.push_back(strings.at(frame->second.name));
            }
        }
    }

    if (stackTraceSamples.empty()) {
        fprintf(stderr, "error: No sampling data is available.\n");
        return ERR;
    }

    Reporter *reporter;
    if (cfg.type == Reporter::Cfg::FLAME_GRAPH) {
        reporter = &FlameGraph::GetInstance();
    } else {
        reporter = &FlatReporter::GetInstance();
    }
    reporter->Configure(cfg);
    reporter->SetSampleData(stackTraceSamples);
    return reporter->Report() ? OK : ERR;
}

Command::ParseResult Report::ParseArgs(int argc, char **argv, Reporter::Cfg &cfg)
{
    static option longOpts[] = {
        { "flame-graph", no_argument, nullptr, 'F' },
        { "help", no_argument, nullptr, 'h' },
        { "input", required_argument, nullptr, 'i' },
        { "output", required_argument, nullptr, 'o' },
        { 0, 0, nullptr, 0 }
    };

    bool interrupted = false;
    while (!interrupted) {
        int c = getopt_long(argc, argv, "Fhi:o:", longOpts, nullptr);
        if (c == -1)
            break;

        switch (c) {
            case 'F':
                cfg.type = Reporter::Cfg::FLAME_GRAPH;
                break;

            case 'i':
                cfg.input = optarg;
                break;

            case 'o':
                cfg.output = optarg;
                break;

            case 'h':
                PrintHelp();
                return ParseResult::HELP;
            default:
                interrupted = true;
                break;
        }
    }

    if ((optind < argc) || interrupted) {
        PrintHelp();
        return ParseResult::ERROR;
    }

    return ParseResult::RUN;
}

void Report::PrintHelp()
{
    static const char *help =
        " Usage: cjprof report [<options>]\n"
        "\n"
        "    -F, --flame-graph     generate flame graph\n"
        "    -h, --help            show this help message\n"
        "    -i, --input <file>    input file name, default to 'cjprof.data'\n"
        "    -o, --output <file>   output file name, only used for flame graph, default to 'FlameGraph.svg'\n";
    printf("%s\n", help);
}

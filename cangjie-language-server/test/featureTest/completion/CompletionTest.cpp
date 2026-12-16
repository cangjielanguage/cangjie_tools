// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include "gtest/gtest.h"

#include <fstream>
#include<string>
#include<thread>
#include<vector>

#include "common.h"
#include "SingleInstance.h"

using namespace test::common;

namespace TestCompletion {
    bool LspCompletionTest(TestParam param)
    {
        SingleInstance *p = SingleInstance::GetInstance();
        std::string testFile = p->messagePath + "/" + param.testFile;
        std::string baseFile = p->messagePath + "/" + param.baseFile;

        std::string rootUri;
        bool isMultiModule = false;

        if (CreateMsg(p->pathIn, testFile, rootUri, isMultiModule) != true) {
            return false;
        }

        if (IsMacroExpandTest(rootUri)) {
            return true;
        }
        if (CreateBuildScript(p->pathBuildScript, testFile)) {
            BuildDynamicBinary(p->pathBuildScript);
        }
        /* Wait until the task is complete. The join blocking mode is not used. */
        StartLspServer(SingleInstance::GetInstance()->useDB);

        if (IsLspMacroSrvFailed()) {
            std::cout << "LSPMacroServer failed to start (exec fail)" << std::endl;
            return false;
        }

        /* Check the test case result. */
        nlohmann::json expLines = ReadExpectedResult(param.baseFile);
        if (expLines.contains("stderrMustNotContain")) {
            const auto unexpected = expLines.at("stderrMustNotContain").get<std::string>();
            std::ifstream errors(p->stderrPath);
            if (!errors.is_open()) {
                return false;
            }
            for (std::string line; std::getline(errors, line);) {
                if (line.find(unexpected) != std::string::npos) {
                    std::cout << "Unexpected server stderr: " << line << std::endl;
                    return false;
                }
            }
            expLines.erase("stderrMustNotContain");
        }
        nlohmann::json result = ReadFileById(p->pathOut, param.id);

        /* if CheckResult return false, print the reason */
        std::string reason = "none";
        /* if case is diff show info */
        bool showErr = CheckResult(expLines, result, TestType::Completion, reason);
        if (!showErr) {
            std::cout << "the false reason is : " << reason << std::endl;
            ShowDiff(expLines, result, param, p->messagePath);
        }
        return showErr;
    }

    class CompletionTest : public testing::TestWithParam<struct TestParam> {
    protected:
        void SetUp()
        {
            SetUpConfig("completion");
        }
    };

    INSTANTIATE_TEST_SUITE_P(Completion, CompletionTest, testing::ValuesIn(GetTestCaseList("completion")));

    TEST_P(CompletionTest, CompletionCase)
    {
        TestParam param = GetParam();
        ASSERT_TRUE(LspCompletionTest(param));
    }
}

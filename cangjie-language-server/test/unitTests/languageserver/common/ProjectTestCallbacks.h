// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#ifndef LSPSERVER_PROJECTTESTCALLBACKS_H
#define LSPSERVER_PROJECTTESTCALLBACKS_H

#include "Callbacks.h"

// CompilerCangjieProject::InitInstance keeps the first callbacks for the whole process lifetime and
// CompilerCangjieProjectTest asserts that they are the ones returned by GetProjectTestCallbacks(). The order of
// the test suites depends on the platform, so every suite that may run before CompilerCangjieProjectTest has to
// create the project with these shared callbacks.
class ProjectTestCallbacks : public ark::Callbacks {
public:
    std::string publishedFile;
    int64_t publishedVersion = -1;
    std::vector<ark::DiagnosticToken> publishedDiagnostics;

    void Reset()
    {
        publishedFile.clear();
        publishedVersion = -1;
        publishedDiagnostics.clear();
    }

    std::vector<ark::DiagnosticToken> GetDiagsOfCurFile(std::string) override { return {}; }
    void UpdateDiagnostic(std::string, ark::DiagnosticToken) override {}
    void RemoveDiagOfCurPkg(const std::string&) override {}
    void RemoveDiagOfCurFile(const std::string&) override {}
    void RemoveUnusedDiagsOfCurFile(const std::string&) override {}
    void RemoveDiagnostic(std::string, ark::DiagnosticToken) override {}
    void ReadyForDiagnostics(std::string file, int64_t version, std::vector<ark::DiagnosticToken> diagnostics) override
    {
        publishedFile = std::move(file);
        publishedVersion = version;
        publishedDiagnostics = std::move(diagnostics);
    }
    std::string GetContentsByFile(const std::string&) override { return {}; }
    int64_t GetVersionByFile(const std::string&) override { return -1; }
    void RemoveDocByFile(const std::string&) override {}
    bool NeedReParser(const std::string&) override { return false; }
    void UpdateDocNeedReparse(const std::string&, int64_t, bool) override {}
    void AddDocWhenInitCompile(const std::string&) override {}
    void ReportCjoVersionErr(std::string) override {}
    void PublishCompletionTip(const ark::CompletionTip&) override {}
    std::string CreateProgressToken() override { return "project-test"; }
    void SendWorkDoneProgressCreate(const ark::WorkDoneProgressCreateParams&) override {}
    void SendWorkDoneProgressBegin(const std::string&, const ark::WorkDoneProgressBegin&) override {}
    void SendWorkDoneProgressReport(const std::string&, const ark::WorkDoneProgressReport&) override {}
    void SendWorkDoneProgressEnd(const std::string&, const ark::WorkDoneProgressEnd&) override {}
};

inline ProjectTestCallbacks &GetProjectTestCallbacks()
{
    static ProjectTestCallbacks callbacks;
    return callbacks;
}

#endif // LSPSERVER_PROJECTTESTCALLBACKS_H

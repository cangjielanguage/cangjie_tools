// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include "common/DiagnosticEngine.h"
#include "common/CommonFunc.h"

#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#ifdef _WIN32
#include <windows.h>
#include "cangjie/Basic/StringConvertor.h"
#endif

#include "cangjie/Utils/FileUtil.h"

namespace Cangjie::CodeCheck {
std::atomic<unsigned> CodeCheckDiagnosticEngine::errorCount = 0;
std::atomic<unsigned> CodeCheckDiagnosticEngine::warningCount = 0;

const unsigned FORMAT_LEN = 2;
const int JSON_INDENT = 4;

CodeCheckDiagCategory CodeCheckDiagnostic::GetDiagnoseCategory(CodeCheckDiagKind diagKind)
{
    if (diagKind > CodeCheckDiagKind::mandatory_diag_begin && diagKind <= CodeCheckDiagKind::mandatory_diag_end) {
        return CodeCheckDiagCategory::MANDATORY;
    }
    return CodeCheckDiagCategory::SUGGESTIONS;
}

/**
    String buggyFilePath: 必选, 文件路径
    String bugId：不填，平台自动生成
    String defectLevel：必选，级别
    String defectType：规则
    String analyzerName：工具名
    String description：缺陷描述
    int mainBuggyLine：代码行
    String mainBuggyCode：代码行对应的代码，选填，若不填，平台会自动填充
    List<FixInfo> fixCode：可选，自动修复使用
    String mergeKey：不填，平台自动自动生成
    String extra：选填，扩展字段
    String ruleUrl：??
    String functionName: 所在函数名称
    String engine: ??
    String category: ??
    String subcategory: ??
    String issueType: ??
    String cwe: ??
    List<EventInfo> events: ??
    String language: 选填, 语言
*/
nlohmann::ordered_json CodeCheckDiagnostic::ToJsonValue() const
{
    nlohmann::ordered_json jsonObj;
#ifdef _WIN32
    auto pathName = Cangjie::StringConvertor::NormalizeStringToUTF8(path);
    jsonObj["file"] = pathName.has_value() ? pathName.value() : path;
#else
    jsonObj["file"] = path;
#endif
    jsonObj["line"] = start.line;
    jsonObj["column"] = start.column;
    jsonObj["endLine"] = end.line;
    jsonObj["endColumn"] = end.column;
    jsonObj["analyzerName"] = "cangjieCodeCheck";
#ifdef _WIN32
    auto message = Cangjie::StringConvertor::NormalizeStringToUTF8(diagMessage);
    jsonObj["description"] = message.has_value() ? message.value() : diagMessage;
#else
    jsonObj["description"] = diagMessage;
#endif
    jsonObj["defectLevel"] = CODE_CHECK_CLEARANCE_REQUIREMENT_NAMES[static_cast<int>(diagCategory)];
    jsonObj["defectType"] = CODE_CHECK_DIAG_NAMES[static_cast<int>(kind)];
    jsonObj["language"] ="cangjie";
    return jsonObj;
}

static void AppendQuotedCsvField(std::string& csv, const std::string& field)
{
    csv.push_back('"');
    for (char ch : field) {
        if (ch == '"') {
            csv.push_back('"');
        }
        csv.push_back(ch);
    }
    csv.push_back('"');
}

std::string CodeCheckDiagnostic::ToCsvValue() const
{
    std::string csvValue;
    if (path.find_first_of(",\"\r\n") == std::string::npos) {
        (void)csvValue.append(path);
    } else {
        AppendQuotedCsvField(csvValue, path);
    }
    csvValue.push_back(',');
    (void)csvValue.append(std::to_string(start.line)).append(",");
    (void)csvValue.append(std::to_string(start.column)).append(",");
    (void)csvValue.append(std::to_string(end.line)).append(",");
    (void)csvValue.append(std::to_string(end.column)).append(",");
    AppendQuotedCsvField(csvValue, diagMessage);
    csvValue.push_back(',');
    (void)csvValue.append(CODE_CHECK_DIAG_NAMES[static_cast<int>(kind)]).append(",");
    (void)csvValue.append(CODE_CHECK_CLEARANCE_REQUIREMENT_NAMES[static_cast<int>(diagCategory)]).append("\n");
    return csvValue;
}

static auto DiagnosticPosition(const Position& pos)
{
    return std::tie(pos.fileID, pos.line, pos.column);
}

static void PrepareDiagnostics(std::list<CodeCheckDiagnostic>& diagnostics)
{
    // Stable sorting keeps newer messages first at each position.
    diagnostics.sort([](const auto& lhs, const auto& rhs) {
        if (lhs.start.IsZero() || rhs.start.IsZero()) {
            return !rhs.start.IsZero();
        }
        return DiagnosticPosition(lhs.start) < DiagnosticPosition(rhs.start);
    });

    // Walk backwards to retain the first occurrence of each message.
    std::set<std::string_view> messages;
    auto it = diagnostics.end();
    while (it != diagnostics.begin()) {
        auto current = std::prev(it);
        if (current->start.IsZero()) {
            break;
        }
        if (it == diagnostics.end() || DiagnosticPosition(it->start) != DiagnosticPosition(current->start)) {
            messages.clear();
        }
        if (messages.emplace(current->diagMessage).second) {
            it = current;
        } else {
            diagnostics.erase(current);
        }
    }
}

CodeCheckDiagnosticEngine::~CodeCheckDiagnosticEngine()
{
#ifndef CANGJIE_ENABLE_GCOV
    try {
#endif
        if (!reportFile.empty()) {
            if (!reportWriteAttempted) {
                (void)DiagnosticToFile();
            }
        } else {
            PrepareDiagnostics(diagnosticList);
            for (auto& diag : diagnosticList) {
                DiagnosticPrint(diag);
            }
        }
#ifndef CANGJIE_ENABLE_GCOV
    } catch (...) {
        abort();
    }
#endif
}

std::string CodeCheckDiagnosticEngine::ConvertDiagListToJsonString()
{
#ifndef CANGJIE_ENABLE_GCOV
    try {
#endif
        auto jsonArray = nlohmann::ordered_json::array();
        for (const auto& diag : diagnosticList) {
            jsonArray.emplace_back(diag.ToJsonValue());
        }
        return jsonArray.dump(JSON_INDENT, ' ', false, nlohmann::json::error_handler_t::ignore);
#ifndef CANGJIE_ENABLE_GCOV
    } catch (const std::exception& e) {
        std::cerr << "Failed to generate json file: " << e.what() << std::endl;
        return {};
    }
#endif
}

std::string CodeCheckDiagnosticEngine::ConvertDiagListToCsvString()
{
    std::string value = "SourceFile,Line,Column,EndLine,EndColumn,Description,DefectType,DefectLevel\n";
    for (auto &i : diagnosticList) {
        (void)value.append(i.ToCsvValue());
    }
    return value;
}

bool CodeCheckDiagnosticEngine::DiagnosticToFile()
{
    reportWriteAttempted = true;
    if (!reportToFile) {
        Errorln("no set report path");
        return false;
    }
    size_t reportFileLength = reportFile.length();
    // 1 is the size of "."
    if (reportFileLength + format.size() + 1 > reportFile.max_size()) {
        Errorln("The report file name is too long: ", reportFile);
        return false;
    }
    std::string extension = "." + format;
    std::string targetName = CommonFunc::HasEnding(reportFile, extension) ? reportFile : reportFile + extension;
    PrepareDiagnostics(diagnosticList);
    auto source = format == "csv" ? ConvertDiagListToCsvString() : ConvertDiagListToJsonString();
    // An empty report still contains [] or the CSV header.
    if (source.empty()) {
        return false;
    }
    if (source.size() > static_cast<size_t>(std::numeric_limits<long>::max())) {
        // 检查source.size是否在long的范围内，防止后续类型转换后产生溢出
        Errorln("The size of the source is too large to write to the file.");
        return false;
    }
    std::ofstream outStream(targetName, std::ios_base::trunc);
    if (!outStream.is_open()) {
        Errorln("Create target file ", targetName, " error!");
        return false;
    }
    outStream.write(source.data(), static_cast<long>(source.size()));
    if (!outStream.good()) {
        Errorln("Write target file ", targetName, " error!");
        outStream.close();
        return false;
    }
    outStream.close();
    if (!outStream.good()) {
        Errorln("Close target file ", targetName, " error!");
        return false;
    }
    return true;
}

void CodeCheckDiagnosticEngine::DiagnosticPrint(const CodeCheckDiagnostic &diag)
{
    switch (diag.clearanceRequirement) {
        case CodeCheckClearanceRequirement::MANDATORY: {
            std::cerr << diag.path << ":" << diag.start.line << ":" << diag.start.column << ":" << " ";
#ifdef _WIN32
            CONSOLE_SCREEN_BUFFER_INFO colorInfo;
            GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &colorInfo);
            auto oldColorInfo = colorInfo.wAttributes;
            SetConsoleTextAttribute(GetStdHandle(STD_OUTPUT_HANDLE), FOREGROUND_INTENSITY | FOREGROUND_RED);
            std::cerr << "error";
            SetConsoleTextAttribute(GetStdHandle(STD_OUTPUT_HANDLE), oldColorInfo);
            std::cerr << ": ";
#else
            std::cerr << RED_ERROR_MARK;
#endif
            std::cerr << diag.diagMessage << std::endl;
            break;
        }
        case CodeCheckClearanceRequirement::SUGGESTIONS: {
            std::cerr << diag.path << ":" << diag.start.line << ":" << diag.start.column << ":" << " ";
#ifdef _WIN32
            CONSOLE_SCREEN_BUFFER_INFO colorInfo;
            GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &colorInfo);
            SetConsoleTextAttribute(GetStdHandle(STD_OUTPUT_HANDLE),
                FOREGROUND_INTENSITY | FOREGROUND_RED | FOREGROUND_GREEN);
            std::cerr << "warning";
            SetConsoleTextAttribute(GetStdHandle(STD_OUTPUT_HANDLE), colorInfo.wAttributes);
            std::cerr << ": ";
#else
            std::cerr << YELLOW_WARNING_MARK;
#endif
            std::cerr << diag.diagMessage << std::endl;
            break;
        }
    }
}

void CodeCheckDiagnosticEngine::PushToDiagnosticList(CodeCheckDiagnostic &diag)
{
    std::lock_guard<std::mutex> guard(lock);
    diagnosticList.emplace_front(diag);
}

void CodeCheckDiagnosticEngine::ConvertToDiagMessage(CodeCheckDiagnostic &diagnostic) noexcept
{
    std::string formatStr = CODE_CHECK_DIAG_MESSAGES[static_cast<int>(diagnostic.kind)];
    uint8_t index = 0;
    auto formatPos = formatStr.find('%');
    auto &formatArgs = diagnostic.args;
    while (formatPos != std::string::npos) {
        if (index >= formatArgs.size()) {
            break;
        }
        std::string argStr;
        switch (formatStr[formatPos + 1]) {
            case 'd':
                if (auto val = std::get_if<int>(&formatArgs[index].arg)) {
                    argStr = std::to_string(*val);
                } else {
                    Errorln("The num ", index, "format parameter does not match");
                }
                break;
            case 's':
                if (auto val = std::get_if<std::string>(&formatArgs[index].arg)) {
                    argStr = *val;
                } else {
                    Errorln("The num ", index, "format parameter does not match");
                }
                break;
            case 'c':
                if (auto val = std::get_if<char>(&formatArgs[index].arg); val) {
                    argStr = std::string(1, *val);
                } else {
                    Errorln("The num ", index, "format parameter does not match");
                }
                break;
            case 'p':
                if (auto val = std::get_if<Position>(&formatArgs[index].arg); val) {
                    argStr = sm->GetSource((*val).fileID).path + ":" + std::to_string((*val).line) + ":" +
                        std::to_string((*val).column);
                } else {
                    Errorln("The num ", index, "format parameter does not match");
                }
                break;
            default:
                Errorln("%", formatStr[formatPos + 1], " is illegal format");
                break;
        }
        if (!argStr.empty()) {
            (void)formatStr.replace(formatPos, FORMAT_LEN, argStr);
            formatPos += argStr.size();
        }
        ++index;
        formatPos = formatStr.find('%', formatPos);
    }
    diagnostic.diagMessage = formatStr;
}
} // namespace Cangjie::CodeCheck

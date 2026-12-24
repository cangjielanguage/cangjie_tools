// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include "CrashReporter.cpp"
#include <gtest/gtest.h>
#ifdef __linux__
#include <cstdlib>
#include <iterator>
#include <thread>
#elif defined(_WIN32)
#include <aclapi.h>
#endif

using namespace ark;

#ifdef __linux__

#elif defined(_WIN32)
TEST(CrashReporterTest, ReportExceptionTest001)
{
    EXCEPTION_POINTERS exceptionPointers = {nullptr, nullptr};
    exceptionPointers.ExceptionRecord = new EXCEPTION_RECORD();
    exceptionPointers.ExceptionRecord->ExceptionCode = EXCEPTION_ACCESS_VIOLATION;

    EXPECT_STREQ("Access violation", ReportException(&exceptionPointers));
}

TEST(CrashReporterTest, ReportExceptionTest002)
{
    EXCEPTION_POINTERS exceptionPointers = {nullptr, nullptr};
    exceptionPointers.ExceptionRecord = new EXCEPTION_RECORD();
    exceptionPointers.ExceptionRecord->ExceptionCode = EXCEPTION_BREAKPOINT;

    EXPECT_STREQ("Exception: Breakpoint", ReportException(&exceptionPointers));
}

TEST(CrashReporterTest, ReportExceptionTest003)
{
    EXCEPTION_POINTERS exceptionPointers = {nullptr, nullptr};
    exceptionPointers.ExceptionRecord = new EXCEPTION_RECORD();
    exceptionPointers.ExceptionRecord->ExceptionCode = EXCEPTION_ARRAY_BOUNDS_EXCEEDED;

    EXPECT_STREQ("Exception: Array index out of bounds", ReportException(&exceptionPointers));
}

TEST(CrashReporterTest, ReportExceptionTest004)
{
    EXCEPTION_POINTERS exceptionPointers = {nullptr, nullptr};
    exceptionPointers.ExceptionRecord = new EXCEPTION_RECORD();
    exceptionPointers.ExceptionRecord->ExceptionCode = EXCEPTION_STACK_OVERFLOW;

    EXPECT_STREQ("Exception: Stack overflow", ReportException(&exceptionPointers));
}

TEST(CrashReporterTest, ReportExceptionTest005)
{
    EXCEPTION_POINTERS exceptionPointers = {nullptr, nullptr};
    exceptionPointers.ExceptionRecord = new EXCEPTION_RECORD();
    exceptionPointers.ExceptionRecord->ExceptionCode = EXCEPTION_PRIV_INSTRUCTION;

    EXPECT_STREQ("Exception: General Protection Fault", ReportException(&exceptionPointers));
}

TEST(CrashReporterTest, ReportExceptionTest006)
{
    EXCEPTION_POINTERS exceptionPointers = {nullptr, nullptr};
    exceptionPointers.ExceptionRecord = new EXCEPTION_RECORD();
    exceptionPointers.ExceptionRecord->ExceptionCode = EXCEPTION_ILLEGAL_INSTRUCTION;

    EXPECT_STREQ("Exception: Illegal instruction in program", ReportException(&exceptionPointers));
}

TEST(CrashReporterTest, ReportExceptionTest007)
{
    EXCEPTION_POINTERS exceptionPointers = {nullptr, nullptr};
    exceptionPointers.ExceptionRecord = new EXCEPTION_RECORD();
    exceptionPointers.ExceptionRecord->ExceptionCode = EXCEPTION_INT_OVERFLOW;

    EXPECT_STREQ("Exception: Integer overflow", ReportException(&exceptionPointers));
}

TEST(CrashReporterTest, ReportExceptionTest008)
{
    EXCEPTION_POINTERS exceptionPointers = {nullptr, nullptr};
    exceptionPointers.ExceptionRecord = new EXCEPTION_RECORD();
    exceptionPointers.ExceptionRecord->ExceptionCode = EXCEPTION_INT_DIVIDE_BY_ZERO;

    EXPECT_STREQ("Exception: Integer division by zero", ReportException(&exceptionPointers));
}

TEST(CrashReporterTest, ReportExceptionTest009)
{
    EXCEPTION_POINTERS exceptionPointers = {nullptr, nullptr};
    exceptionPointers.ExceptionRecord = new EXCEPTION_RECORD();
    exceptionPointers.ExceptionRecord->ExceptionCode = EXCEPTION_FLT_UNDERFLOW;

    EXPECT_STREQ("Exception: Floating point value underflow", ReportException(&exceptionPointers));
}

TEST(CrashReporterTest, ReportExceptionTest010)
{
    EXCEPTION_POINTERS exceptionPointers = {nullptr, nullptr};
    exceptionPointers.ExceptionRecord = new EXCEPTION_RECORD();
    exceptionPointers.ExceptionRecord->ExceptionCode = 0x12345678;

    EXPECT_STREQ("Unknown exception", ReportException(&exceptionPointers));
}

TEST(CrashReporterTest, InitStackTest001)
{
#ifdef _M_IX86

#elif _M_X64
    DWORD dwImageType = IMAGE_FILE_MACHINE_AMD64;
    STACKFRAME64 frame = {0};
    CONTEXT context = {0};
    context.Rip = 0x12345678;
    context.Rsp = 0x9ABCDEF0;

    InitStack(dwImageType, frame, context);

    EXPECT_EQ(dwImageType, IMAGE_FILE_MACHINE_AMD64);
    EXPECT_EQ(frame.AddrPC.Offset, 0x12345678);
    EXPECT_EQ(frame.AddrPC.Mode, AddrModeFlat);
    EXPECT_EQ(frame.AddrFrame.Offset, 0x9ABCDEF0);
    EXPECT_EQ(frame.AddrFrame.Mode, AddrModeFlat);
    EXPECT_EQ(frame.AddrStack.Offset, 0x9ABCDEF0);
    EXPECT_EQ(frame.AddrStack.Mode, AddrModeFlat);
#elif _M_IA64

#else
#error "Platform not supported!"
#endif
}

#endif

#ifdef __linux__
TEST(CrashReporterTest, RegisterHandlersTest001)
{
    // Install handlers only in the child. A broken pipe must not invoke the logger.
    EXPECT_EXIT({
        CrashReporter::RegisterHandlers();
        struct sigaction action {};
        if (sigaction(SIGPIPE, nullptr, &action) != 0 || action.sa_handler != SIG_IGN) {
            _exit(EXIT_FAILURE);
        }
        (void)raise(SIGPIPE);
        _exit(EXIT_SUCCESS);
    }, ::testing::ExitedWithCode(EXIT_SUCCESS), "");
}

TEST(CrashReporterTest, FatalSignalWritesStackAndRedactedHistory)
{
    char directory[] = "/tmp/lsp-crash-XXXXXX";
    ASSERT_NE(mkdtemp(directory), nullptr);
    const std::string logs = std::string(directory) + "/.log";
    EXPECT_EXIT({
        Logger::SetPath(directory);
        CrashReporter::RegisterHandlers();
        if (access(logs.c_str(), F_OK) == 0) {
            _exit(EXIT_SUCCESS);
        }
        CrashReporter::RecordMessageSize(sizeof("sample"));
        CrashReporter::RecordCompilerEvent("PRIVATE_SOURCE_MARKER", true);
        std::thread other([] { CrashReporter::RecordCompilerEvent("PerformSema", true); });
        other.join();
        std::thread worker([] {
            CrashReporter::RecordCompilerEvent("PerformParse", true);
            (void)raise(SIGABRT);
        });
        worker.join();
        _exit(EXIT_SUCCESS);
    }, ::testing::ExitedWithCode(EXIT_FAILURE), "");
    auto readReport = [&logs](const std::string &name) {
        const auto path = logs + "/" + name;
        struct stat info {};
        EXPECT_EQ(lstat(path.c_str(), &info), 0);
        EXPECT_TRUE(S_ISREG(info.st_mode));
        EXPECT_EQ(info.st_mode & (S_IRWXU | S_IRWXG | S_IRWXO), S_IRUSR | S_IWUSR);
        std::ifstream file(path);
        EXPECT_TRUE(file.is_open());
        std::string data{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
        EXPECT_EQ(unlink(path.c_str()), 0);
        return data;
    };
    const auto dump = readReport("crash.dump");
    EXPECT_NE(dump.find("SIGABRT"), std::string::npos);
    EXPECT_NE(dump.find("stack[0]:"), std::string::npos);
    EXPECT_EQ(readReport("messageInfo.txt"), "Received RPC bytes: " + std::to_string(sizeof("sample")) + "\n");
    EXPECT_EQ(readReport("kernelLog.txt"), "function: PerformParse state: start\n");
    struct stat dirInfo {};
    ASSERT_EQ(lstat(logs.c_str(), &dirInfo), 0);
    EXPECT_TRUE(S_ISDIR(dirInfo.st_mode));
    EXPECT_EQ(dirInfo.st_mode & (S_IRWXU | S_IRWXG | S_IRWXO), S_IRWXU);
    EXPECT_EQ(rmdir(logs.c_str()), 0);
    EXPECT_EQ(rmdir(directory), 0);
}

TEST(CrashReporterTest, FatalSignalTightensExistingLogPermissionsAndAppends)
{
    char directory[] = "/tmp/lsp-crash-XXXXXX";
    ASSERT_NE(mkdtemp(directory), nullptr);
    const std::string logs = std::string(directory) + "/.log";
    ASSERT_EQ(mkdir(logs.c_str(), S_IRWXU | S_IRGRP | S_IXGRP | S_IROTH | S_IXOTH), 0);
    ASSERT_EQ(chmod(logs.c_str(), S_IRWXU | S_IRGRP | S_IXGRP | S_IROTH | S_IXOTH), 0);
    const auto dumpPath = logs + "/crash.dump";
    {
        std::ofstream existing(dumpPath, std::ios::app);
        existing << "existing crash data\n";
        ASSERT_TRUE(existing.good());
    }
    ASSERT_EQ(chmod(dumpPath.c_str(), S_IRUSR | S_IWUSR | S_IRGRP | S_IWGRP | S_IROTH | S_IWOTH), 0);
    EXPECT_EXIT({
        Logger::SetPath(directory);
        CrashReporter::RegisterHandlers();
        (void)raise(SIGABRT);
        _exit(EXIT_SUCCESS);
    }, ::testing::ExitedWithCode(EXIT_FAILURE), "");
    struct stat dirInfo {};
    ASSERT_EQ(lstat(logs.c_str(), &dirInfo), 0);
    EXPECT_TRUE(S_ISDIR(dirInfo.st_mode));
    EXPECT_EQ(dirInfo.st_mode & (S_IRWXU | S_IRWXG | S_IRWXO), S_IRWXU);
    auto checkAndRead = [&logs](const std::string &name) {
        const auto path = logs + "/" + name;
        struct stat info {};
        EXPECT_EQ(lstat(path.c_str(), &info), 0);
        EXPECT_TRUE(S_ISREG(info.st_mode));
        EXPECT_EQ(info.st_mode & (S_IRWXU | S_IRWXG | S_IRWXO), S_IRUSR | S_IWUSR);
        std::ifstream file(path);
        EXPECT_TRUE(file.is_open());
        std::string data{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
        EXPECT_EQ(unlink(path.c_str()), 0);
        return data;
    };
    const auto dump = checkAndRead("crash.dump");
    EXPECT_EQ(dump.rfind("existing crash data\n", 0), 0);
    EXPECT_NE(dump.find("SIGABRT"), std::string::npos);
    EXPECT_EQ(checkAndRead("messageInfo.txt"), "");
    EXPECT_EQ(checkAndRead("kernelLog.txt"), "");
    EXPECT_EQ(rmdir(logs.c_str()), 0);
    EXPECT_EQ(rmdir(directory), 0);
}

namespace {
void VerifyLinkedReportFiles(const std::string &directory, const std::string &logs,
    const std::string &messageTarget, const std::string &kernelTarget)
{
    auto readFile = [](const std::string &path) {
        std::ifstream file(path);
        EXPECT_TRUE(file.is_open());
        return std::string{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    };
    EXPECT_EQ(readFile(messageTarget), "keep message target\n");
    EXPECT_EQ(readFile(kernelTarget), "keep kernel target\n");
    struct stat info {};
    ASSERT_EQ(lstat((logs + "/messageInfo.txt").c_str(), &info), 0);
    EXPECT_TRUE(S_ISLNK(info.st_mode));
    ASSERT_EQ(lstat((logs + "/kernelLog.txt").c_str(), &info), 0);
    EXPECT_TRUE(S_ISREG(info.st_mode));
    EXPECT_EQ(info.st_nlink, 2u);
    const auto dumpPath = logs + "/crash.dump";
    ASSERT_EQ(lstat(dumpPath.c_str(), &info), 0);
    EXPECT_TRUE(S_ISREG(info.st_mode));
    EXPECT_EQ(info.st_mode & (S_IRWXU | S_IRWXG | S_IRWXO), S_IRUSR | S_IWUSR);
    EXPECT_NE(readFile(dumpPath).find("SIGABRT"), std::string::npos);
    EXPECT_EQ(unlink(dumpPath.c_str()), 0);
    EXPECT_EQ(unlink((logs + "/messageInfo.txt").c_str()), 0);
    EXPECT_EQ(unlink((logs + "/kernelLog.txt").c_str()), 0);
    EXPECT_EQ(unlink(messageTarget.c_str()), 0);
    EXPECT_EQ(unlink(kernelTarget.c_str()), 0);
    struct stat dirInfo {};
    ASSERT_EQ(lstat(logs.c_str(), &dirInfo), 0);
    EXPECT_EQ(dirInfo.st_mode & (S_IRWXU | S_IRWXG | S_IRWXO), S_IRWXU);
    EXPECT_EQ(rmdir(logs.c_str()), 0);
    EXPECT_EQ(rmdir(directory.c_str()), 0);
}
} // namespace

TEST(CrashReporterTest, FatalSignalRefusesLinkedReportFiles)
{
    char directory[] = "/tmp/lsp-crash-XXXXXX";
    ASSERT_NE(mkdtemp(directory), nullptr);
    const std::string logs = std::string(directory) + "/.log";
    ASSERT_EQ(mkdir(logs.c_str(), S_IRWXU), 0);
    const auto messageTarget = std::string(directory) + "/message-target.txt";
    const auto kernelTarget = std::string(directory) + "/kernel-target.txt";
    {
        std::ofstream file(messageTarget);
        file << "keep message target\n";
        ASSERT_TRUE(file.good());
    }
    {
        std::ofstream file(kernelTarget);
        file << "keep kernel target\n";
        ASSERT_TRUE(file.good());
    }
    ASSERT_EQ(symlink(messageTarget.c_str(), (logs + "/messageInfo.txt").c_str()), 0);
    ASSERT_EQ(link(kernelTarget.c_str(), (logs + "/kernelLog.txt").c_str()), 0);
    EXPECT_EXIT({
        Logger::SetPath(directory);
        CrashReporter::RegisterHandlers();
        CrashReporter::RecordMessageSize(5);
        CrashReporter::RecordCompilerEvent("PerformSema", true);
        (void)raise(SIGABRT);
        _exit(EXIT_SUCCESS);
    }, ::testing::ExitedWithCode(EXIT_FAILURE), "");
    ASSERT_NO_FATAL_FAILURE(VerifyLinkedReportFiles(directory, logs, messageTarget, kernelTarget));
}

TEST(CrashReporterTest, FatalSignalRefusesLinkedLogDirectory)
{
    char directory[] = "/tmp/lsp-crash-XXXXXX";
    ASSERT_NE(mkdtemp(directory), nullptr);
    const std::string target = std::string(directory) + "/target";
    const std::string logs = std::string(directory) + "/.log";
    ASSERT_EQ(mkdir(target.c_str(), S_IRWXU), 0);
    ASSERT_EQ(symlink(target.c_str(), logs.c_str()), 0);
    EXPECT_EXIT({
        Logger::SetPath(directory);
        CrashReporter::RegisterHandlers();
        (void)raise(SIGABRT);
        _exit(EXIT_SUCCESS);
    }, ::testing::ExitedWithCode(EXIT_FAILURE), "");
    struct stat info {};
    ASSERT_EQ(lstat(logs.c_str(), &info), 0);
    EXPECT_TRUE(S_ISLNK(info.st_mode));
    EXPECT_EQ(lstat((target + "/crash.dump").c_str(), &info), -1);
    EXPECT_EQ(lstat((target + "/messageInfo.txt").c_str(), &info), -1);
    EXPECT_EQ(lstat((target + "/kernelLog.txt").c_str(), &info), -1);
    EXPECT_EQ(unlink(logs.c_str()), 0);
    EXPECT_EQ(rmdir(target.c_str()), 0);
    EXPECT_EQ(rmdir(directory), 0);
}

#elif defined(_WIN32)
namespace {
std::string MakeCrashTestPath()
{
    static int counter = 0;
    char temp[MAX_PATH]{};
    (void)GetTempPathA(MAX_PATH, temp);
    return std::string(temp) + "lsp-crash-test-" + std::to_string(GetCurrentProcessId()) + "-" +
        std::to_string(counter++);
}

struct WinCrashStateGuard {
    ~WinCrashStateGuard()
    {
        g_paths = CrashPaths{};
        g_security = WinSecurity{};
        g_recording.store(false);
        g_messages.next.store(0);
        for (auto &entry : g_messages.entries) {
            entry.store(0);
        }
        g_compilerEvents.next.store(0);
        for (auto &entry : g_compilerEvents.entries) {
            entry.store(0);
        }
    }
};

void InitializeWinCrashPaths(const std::string &directory)
{
    ASSERT_TRUE(PrepareWinSecurity());
    g_paths = CrashPaths{};
    ASSERT_TRUE(CopyPath(g_paths.directory, sizeof(g_paths.directory), directory));
    ASSERT_TRUE(CopyPath(g_paths.crashDump, sizeof(g_paths.crashDump), directory + "\\crash.dump"));
    ASSERT_TRUE(CopyPath(g_paths.messageLog, sizeof(g_paths.messageLog), directory + "\\messageInfo.txt"));
    ASSERT_TRUE(CopyPath(g_paths.kernelLog, sizeof(g_paths.kernelLog), directory + "\\kernelLog.txt"));
}

void CleanupWinCrashPaths(const std::string &directory)
{
    (void)DeleteFileA((directory + "\\crash.dump").c_str());
    (void)DeleteFileA((directory + "\\messageInfo.txt").c_str());
    (void)DeleteFileA((directory + "\\kernelLog.txt").c_str());
    (void)RemoveDirectoryA(directory.c_str());
}

std::string ReadWinCrashFile(const std::string &path)
{
    std::ifstream file(path, std::ios::binary);
    EXPECT_TRUE(file.is_open());
    return std::string{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

void ExpectPrivateWinDacl(const std::string &path)
{
    PSID owner = nullptr;
    PACL dacl = nullptr;
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    ASSERT_EQ(GetNamedSecurityInfoA(path.c_str(), SE_FILE_OBJECT,
        OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION, &owner, nullptr, &dacl, nullptr, &descriptor),
        ERROR_SUCCESS);
    ASSERT_TRUE(descriptor != nullptr);
    ASSERT_TRUE(dacl != nullptr);
    ASSERT_TRUE(g_security.ready);
    EXPECT_TRUE(EqualSid(owner, g_security.sid));
    SECURITY_DESCRIPTOR_CONTROL control = 0;
    DWORD revision = 0;
    ASSERT_TRUE(GetSecurityDescriptorControl(descriptor, &control, &revision));
    EXPECT_NE(control & SE_DACL_PROTECTED, 0);
    EXPECT_NE(control & SE_DACL_PRESENT, 0);
    ACL_SIZE_INFORMATION aclInfo{};
    ASSERT_TRUE(GetAclInformation(dacl, &aclInfo, sizeof(aclInfo), AclSizeInformation));
    ASSERT_EQ(aclInfo.AceCount, 1u);
    ACCESS_ALLOWED_ACE *ace = nullptr;
    ASSERT_TRUE(GetAce(dacl, 0, reinterpret_cast<LPVOID *>(&ace)));
    EXPECT_EQ(ace->Header.AceType, ACCESS_ALLOWED_ACE_TYPE);
    EXPECT_EQ(ace->Header.AceFlags & (OBJECT_INHERIT_ACE | CONTAINER_INHERIT_ACE | INHERIT_ONLY_ACE), 0);
    EXPECT_EQ(ace->Mask, static_cast<DWORD>(FILE_ALL_ACCESS));
    EXPECT_TRUE(EqualSid(reinterpret_cast<PSID>(&ace->SidStart), g_security.sid));
    (void)LocalFree(descriptor);
}
}

TEST(CrashReporterTest, VectoredExceptionHandlerTest001)
{
    WinCrashStateGuard guard;
    EXCEPTION_RECORD exceptionRecord = {0};
    exceptionRecord.ExceptionCode = EXCEPTION_ACCESS_VIOLATION;
    exceptionRecord.NumberParameters = 2;
    exceptionRecord.ExceptionInformation[0] = 0;
    exceptionRecord.ExceptionInformation[1] = 0x1000;
    EXCEPTION_POINTERS exceptionPointers = {0};
    exceptionPointers.ExceptionRecord = &exceptionRecord;
    exceptionPointers.ContextRecord = new CONTEXT();
    exceptionPointers.ContextRecord->Rip = 0x12345678;
    exceptionPointers.ContextRecord->Rsp = 0x87654321;
    g_paths = CrashPaths{};

    LONG result = VectoredExceptionHandler(&exceptionPointers);

    EXPECT_EQ(result, EXCEPTION_CONTINUE_SEARCH);
    delete exceptionPointers.ContextRecord;
}

TEST(CrashReporterTest, VectoredExceptionHandlerSkipsCppExceptionsAndReportsBreakpoints)
{
    WinCrashStateGuard guard;
    const auto directory = MakeCrashTestPath();
    InitializeWinCrashPaths(directory);
    CONTEXT context{};
    context.Rip = 0x12345678;
    context.Rsp = 0x87654321;

    auto invoke = [&context](DWORD code) {
        EXCEPTION_RECORD record{};
        record.ExceptionCode = code;
        EXCEPTION_POINTERS pointers{};
        pointers.ExceptionRecord = &record;
        pointers.ContextRecord = &context;
        EXPECT_EQ(VectoredExceptionHandler(&pointers), EXCEPTION_CONTINUE_SEARCH);
    };
    invoke(0xE06D7363);
    EXPECT_EQ(VectoredExceptionHandler(nullptr), EXCEPTION_CONTINUE_SEARCH);
    EXPECT_EQ(GetFileAttributesA(directory.c_str()), INVALID_FILE_ATTRIBUTES);

    invoke(EXCEPTION_BREAKPOINT);
    const auto dump = ReadWinCrashFile(directory + "\\crash.dump");
    EXPECT_NE(dump.find("Exception: Breakpoint"), std::string::npos);
    EXPECT_NE(dump.find("stack[0]:0x12345678"), std::string::npos);
    CleanupWinCrashPaths(directory);
}

TEST(CrashReporterTest, VectoredExceptionHandlerWritesFaultLogsAndAppends)
{
    WinCrashStateGuard guard;
    const auto directory = MakeCrashTestPath();
    InitializeWinCrashPaths(directory);
    ASSERT_NE(CreateDirectoryA(directory.c_str(), nullptr), 0);
    {
        std::ofstream existing(directory + "\\crash.dump", std::ios::app | std::ios::binary);
        existing << "existing crash data\n";
        ASSERT_TRUE(existing.good());
    }
    g_recording.store(true);
    CrashReporter::RecordMessageSize(7);
    CrashReporter::RecordCompilerEvent("PRIVATE_SOURCE_MARKER", true);
    CrashReporter::RecordCompilerEvent("PerformSema", true);
    EXCEPTION_RECORD record{};
    record.ExceptionCode = EXCEPTION_ACCESS_VIOLATION;
    record.NumberParameters = 2;
    record.ExceptionInformation[0] = 0;
    record.ExceptionInformation[1] = 0;
    CONTEXT context{};
    context.Rip = 0x12345678;
    context.Rsp = 0x87654321;
    EXCEPTION_POINTERS pointers{};
    pointers.ExceptionRecord = &record;
    pointers.ContextRecord = &context;

    EXPECT_EQ(VectoredExceptionHandler(&pointers), EXCEPTION_CONTINUE_SEARCH);
    const auto dump = ReadWinCrashFile(directory + "\\crash.dump");
    EXPECT_EQ(dump.rfind("existing crash data\n", 0), 0);
    EXPECT_NE(dump.find("Access violation"), std::string::npos);
    EXPECT_NE(dump.find("stack[0]:0x12345678"), std::string::npos);
    EXPECT_EQ(ReadWinCrashFile(directory + "\\messageInfo.txt"), "Received RPC bytes: 7\n");
    EXPECT_EQ(ReadWinCrashFile(directory + "\\kernelLog.txt"), "function: PerformSema state: start\n");
    CleanupWinCrashPaths(directory);
}

TEST(CrashReporterTest, VectoredExceptionHandlerRefusesHardLinkedReport)
{
    WinCrashStateGuard guard;
    const auto directory = MakeCrashTestPath();
    InitializeWinCrashPaths(directory);
    ASSERT_NE(CreateDirectoryA(directory.c_str(), nullptr), 0);
    const auto target = directory + "\\message-target.txt";
    {
        std::ofstream file(target, std::ios::binary);
        file << "keep message target\n";
        ASSERT_TRUE(file.good());
    }
    ASSERT_TRUE(CreateHardLinkA((directory + "\\messageInfo.txt").c_str(), target.c_str(), nullptr));
    g_recording.store(true);
    CrashReporter::RecordMessageSize(9);
    CrashReporter::RecordCompilerEvent("PerformSema", true);
    EXCEPTION_RECORD record{};
    record.ExceptionCode = EXCEPTION_ACCESS_VIOLATION;
    record.NumberParameters = 2;
    record.ExceptionInformation[0] = 0;
    record.ExceptionInformation[1] = 0x1000;
    CONTEXT context{};
    context.Rip = 0x12345678;
    context.Rsp = 0x87654321;
    EXCEPTION_POINTERS pointers{};
    pointers.ExceptionRecord = &record;
    pointers.ContextRecord = &context;

    EXPECT_EQ(VectoredExceptionHandler(&pointers), EXCEPTION_CONTINUE_SEARCH);

    EXPECT_EQ(ReadWinCrashFile(target), "keep message target\n");
    EXPECT_EQ(ReadWinCrashFile(directory + "\\messageInfo.txt"), "keep message target\n");
    EXPECT_NE(ReadWinCrashFile(directory + "\\crash.dump").find("Access violation"), std::string::npos);
    EXPECT_EQ(ReadWinCrashFile(directory + "\\kernelLog.txt"),
        "function: PerformSema state: start\n");
    (void)DeleteFileA(target.c_str());
    CleanupWinCrashPaths(directory);
}

TEST(CrashReporterTest, VectoredExceptionHandlerProtectsReportDacl)
{
    WinCrashStateGuard guard;
    const auto directory = MakeCrashTestPath();
    InitializeWinCrashPaths(directory);
    EXCEPTION_RECORD record{};
    record.ExceptionCode = EXCEPTION_ACCESS_VIOLATION;
    record.NumberParameters = 2;
    record.ExceptionInformation[0] = 0;
    record.ExceptionInformation[1] = 0x1000;
    CONTEXT context{};
    context.Rip = 0x12345678;
    context.Rsp = 0x87654321;
    EXCEPTION_POINTERS pointers{};
    pointers.ExceptionRecord = &record;
    pointers.ContextRecord = &context;

    EXPECT_EQ(VectoredExceptionHandler(&pointers), EXCEPTION_CONTINUE_SEARCH);

    ExpectPrivateWinDacl(directory);
    ExpectPrivateWinDacl(directory + "\\crash.dump");
    ExpectPrivateWinDacl(directory + "\\messageInfo.txt");
    ExpectPrivateWinDacl(directory + "\\kernelLog.txt");
    CleanupWinCrashPaths(directory);
}

TEST(CrashReporterTest, RegisterHandlersTest002)
{
    WinCrashStateGuard guard;
    CrashReporter::RegisterHandlers();
    EXPECT_EQ(1, 1);
}


#elif defined(__APPLE__)

#endif

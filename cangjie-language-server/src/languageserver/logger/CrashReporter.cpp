// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include "CrashReporter.h"
#include <atomic>
#include <cangjie/Utils/FileUtil.h>
#include <climits>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <limits>
#include <sstream>
#include "Logger.h"
#ifdef __linux__
#include <csignal>
#include <fcntl.h>
#include <link.h>
#include <pthread.h>
#include <sys/stat.h>
#include <ucontext.h>
#include <unistd.h>
#elif defined(_WIN32)
#include <windows.h>
#include <dbghelp.h>
#include <fcntl.h>
#include <io.h>
#endif

namespace {
// Only fixed-size metadata is kept. A fatal signal can interrupt a writer, so
// the reader must never wait for a lock or inspect a partially written string.
static_assert(std::atomic<size_t>::is_always_lock_free);
constexpr size_t g_historyCapacity = 50;
struct History {
    std::atomic<size_t> next{0};
    std::atomic<size_t> entries[g_historyCapacity]{};

    void Add(size_t value)
    {
        const auto index = next.fetch_add(1, std::memory_order_relaxed);
        entries[index % g_historyCapacity].store(value, std::memory_order_relaxed);
    }

    template <typename Visitor>
    void Visit(Visitor visit) const
    {
        const auto end = next.load(std::memory_order_relaxed);
        for (size_t i = end > g_historyCapacity ? end - g_historyCapacity : 0; i < end; ++i) {
            const auto value = entries[i % g_historyCapacity].load(std::memory_order_relaxed);
            if (value != 0) {
                visit(value);
            }
        }
    }
};

History g_messages;
std::atomic<bool> g_recording{false};

#if defined(__linux__) || defined(_WIN32)
History g_compilerEvents;
constexpr const char *g_compilerApis[] = {"DeleteASTLoaders", "SetSourceCodeImportStatus", "PerformMacroExpand",
    "PerformParse", "PerformConditionCompile", "PerformImportPackage", "PerformSema", "ExportAST"};

// Store the thread tag and event together so that a crash cannot observe a
// function from one thread with the state or thread ID of another.
constexpr size_t g_eventBits = 8;
constexpr size_t g_eventMask = (size_t{1} << g_eventBits) - 1;
static_assert(std::size(g_compilerApis) <= (g_eventMask >> 1));

size_t CompilerThreadTag()
{
#ifdef __linux__
    const auto thread = reinterpret_cast<uintptr_t>(pthread_self());
#else
    const auto thread = static_cast<uintptr_t>(GetCurrentThreadId());
#endif
    return thread << g_eventBits;
}

// Worker IDs can be reused. Clear this worker's entries on normal thread
// exit, without erasing a newer event that has already reused the slot.
struct CompilerThread {
    const size_t tag = CompilerThreadTag();

    ~CompilerThread()
    {
        for (auto &entry : g_compilerEvents.entries) {
            auto value = entry.load(std::memory_order_relaxed);
            if ((value & ~g_eventMask) == tag) {
                (void)entry.compare_exchange_strong(value, 0, std::memory_order_relaxed);
            }
        }
    }
};

#ifdef __linux__
using ReportHandle = int;
#else
using ReportHandle = HANDLE;
#endif

bool IsValidReport(ReportHandle handle)
{
#ifdef __linux__
    return handle >= 0;
#else
    return handle != nullptr && handle != INVALID_HANDLE_VALUE;
#endif
}

#ifdef _WIN32
constexpr size_t g_winSecurityInfoSize = 256;
struct WinSecurity {
    SECURITY_DESCRIPTOR descriptor{};
    alignas(ACL) BYTE aclBuffer[sizeof(ACL) + sizeof(ACCESS_ALLOWED_ACE) + SECURITY_MAX_SID_SIZE]{};
    alignas(TOKEN_USER) BYTE tokenUser[sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE]{};
    SECURITY_ATTRIBUTES attributes{};
    PSID sid = nullptr;
    bool ready = false;
};

WinSecurity g_security;

bool PrepareWinSecurity()
{
    g_security = WinSecurity{};
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
        return false;
    }
    DWORD needed = 0;
    const DWORD tokenSize = static_cast<DWORD>(sizeof(g_security.tokenUser));
    const BOOL gotToken = GetTokenInformation(token, TokenUser, g_security.tokenUser, tokenSize, &needed);
    (void)CloseHandle(token);
    if (!gotToken || needed > tokenSize) {
        return false;
    }
    PSID sid = reinterpret_cast<TOKEN_USER *>(g_security.tokenUser)->User.Sid;
    if (sid == nullptr || !IsValidSid(sid)) {
        return false;
    }
    auto *acl = reinterpret_cast<ACL *>(g_security.aclBuffer);
    if (!InitializeSecurityDescriptor(&g_security.descriptor, SECURITY_DESCRIPTOR_REVISION) ||
        !SetSecurityDescriptorOwner(&g_security.descriptor, sid, FALSE) ||
        !InitializeAcl(acl, static_cast<DWORD>(sizeof(g_security.aclBuffer)), ACL_REVISION) ||
        !AddAccessAllowedAce(acl, ACL_REVISION, FILE_ALL_ACCESS, sid) ||
        !SetSecurityDescriptorDacl(&g_security.descriptor, TRUE, acl, FALSE) ||
        !SetSecurityDescriptorControl(&g_security.descriptor, SE_DACL_PROTECTED, SE_DACL_PROTECTED)) {
        g_security = WinSecurity{};
        return false;
    }
    g_security.attributes.nLength = sizeof(SECURITY_ATTRIBUTES);
    g_security.attributes.lpSecurityDescriptor = &g_security.descriptor;
    g_security.attributes.bInheritHandle = FALSE;
    g_security.sid = sid;
    g_security.ready = true;
    return true;
}

bool VerifyWinOwner(HANDLE handle)
{
    if (!g_security.ready || g_security.sid == nullptr) {
        return false;
    }
    constexpr size_t securityInfoAlign = 8;
    alignas(securityInfoAlign) BYTE buffer[g_winSecurityInfoSize]{};
    DWORD needed = 0;
    if (!GetKernelObjectSecurity(handle, OWNER_SECURITY_INFORMATION, buffer, sizeof(buffer), &needed)) {
        return false;
    }
    PSID owner = nullptr;
    BOOL defaulted = FALSE;
    if (!GetSecurityDescriptorOwner(reinterpret_cast<PSECURITY_DESCRIPTOR>(buffer), &owner, &defaulted) ||
        owner == nullptr) {
        return false;
    }
    return EqualSid(owner, g_security.sid) != FALSE;
}

bool ValidateWinObject(HANDLE handle, bool expectedDirectory)
{
    if (!g_security.ready) {
        return false;
    }
    BY_HANDLE_FILE_INFORMATION info{};
    if (!GetFileInformationByHandle(handle, &info)) {
        return false;
    }
    if ((info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
        return false;
    }
    const bool isDirectory = (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    if (isDirectory != expectedDirectory) {
        return false;
    }
    if (!expectedDirectory && info.nNumberOfLinks != 1) {
        return false;
    }
    if (!VerifyWinOwner(handle)) {
        return false;
    }
    return SetKernelObjectSecurity(handle,
        DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION, &g_security.descriptor) != FALSE;
}

ReportHandle OpenReport(const char *file)
{
    if (file == nullptr || file[0] == '\0' || !g_security.ready) {
        return INVALID_HANDLE_VALUE;
    }
    const HANDLE handle = CreateFileA(file,
        FILE_APPEND_DATA | READ_CONTROL | WRITE_DAC | FILE_READ_ATTRIBUTES, FILE_SHARE_READ,
        &g_security.attributes, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        return INVALID_HANDLE_VALUE;
    }
    if (!ValidateWinObject(handle, false)) {
        (void)CloseHandle(handle);
        return INVALID_HANDLE_VALUE;
    }
    return handle;
}
#endif

void CloseReport(ReportHandle handle)
{
#ifdef __linux__
    (void)close(handle);
#else
    (void)CloseHandle(handle);
#endif
}

void WriteText(ReportHandle handle, const char *text)
{
#ifdef __linux__
    const auto written = write(handle, text, std::strlen(text));
#else
    DWORD written = 0;
    (void)WriteFile(handle, text, static_cast<DWORD>(std::strlen(text)), &written, nullptr);
#endif
    (void)written;
}

constexpr unsigned int g_decimalBase = 10;
void WriteNumber(ReportHandle handle, uintptr_t value, unsigned int radix = g_decimalBase)
{
    constexpr char digits[] = "0123456789abcdef";
    char buffer[std::numeric_limits<uintptr_t>::digits10 + 2]{};
    auto pos = sizeof(buffer) - 1;
    do {
        buffer[--pos] = digits[value % radix];
        value /= radix;
    } while (value != 0);
    WriteText(handle, buffer + pos);
}

void WriteCompanionLogs(ReportHandle messageFd, ReportHandle kernelFd)
{
    if (IsValidReport(messageFd)) {
        g_messages.Visit([messageFd](size_t bytes) {
            WriteText(messageFd, "Received RPC bytes: ");
            WriteNumber(messageFd, bytes);
            WriteText(messageFd, "\n");
        });
    }
    if (IsValidReport(kernelFd)) {
        const auto threadTag = CompilerThreadTag();
        g_compilerEvents.Visit([kernelFd, threadTag](size_t event) {
            if ((event & ~g_eventMask) != threadTag) {
                return;
            }
            // The low bit records start/end. The remaining bits hold a one-based API index.
            const auto index = ((event & g_eventMask) >> 1) - 1;
            if (index < std::size(g_compilerApis)) {
                WriteText(kernelFd, "function: ");
                WriteText(kernelFd, g_compilerApis[index]);
                WriteText(kernelFd, (event & 1) != 0 ? " state: start\n" : " state: end\n");
            }
        });
    }
}
#endif

#ifdef __linux__
// Resolve immutable paths and module names before installing the handlers.
// The files themselves must be opened at crash time to respect log rotation.
constexpr size_t PATH_SIZE = ark::LOG_PATH_MAX + sizeof("/.log");
constexpr char CRASH_DUMP_NAME[] = "crash.dump";
constexpr char MESSAGE_LOG_NAME[] = "messageInfo.txt";
constexpr char KERNEL_LOG_NAME[] = "kernelLog.txt";
struct CrashPaths {
    char directory[PATH_SIZE]{};
};

CrashPaths g_paths;

struct CodeRange {
    uintptr_t start;
    uintptr_t end;
    uintptr_t base;
    char name[NAME_MAX + 1];
};

constexpr size_t g_maxCodeRanges = 128;
CodeRange g_codeRanges[g_maxCodeRanges]{};
size_t g_rangeCount = 0;

int SaveCodeRanges(dl_phdr_info *info, size_t, void *)
{
    const std::string path = info->dlpi_name;
    const auto name = path.empty() ? "LSPServer" : path.substr(path.find_last_of('/') + 1);
    for (size_t i = 0; i < info->dlpi_phnum && g_rangeCount < g_maxCodeRanges; ++i) {
        const auto &header = info->dlpi_phdr[i];
        if (header.p_type != PT_LOAD || (header.p_flags & PF_X) == 0) {
            continue;
        }
        auto &range = g_codeRanges[g_rangeCount++];
        range.base = info->dlpi_addr;
        range.start = range.base + header.p_vaddr;
        range.end = range.start + header.p_memsz;
        (void)name.copy(range.name, NAME_MAX);
    }
    return 0;
}

bool WriteFrame(int fd, size_t index, uintptr_t pc)
{
    constexpr unsigned int hexBase = 16;
    for (size_t i = 0; i < g_rangeCount; ++i) {
        const auto &range = g_codeRanges[i];
        if (pc >= range.start && pc < range.end) {
            WriteText(fd, "stack[");
            WriteNumber(fd, index);
            WriteText(fd, "]:");
            WriteText(fd, range.name);
            WriteText(fd, "(+0x");
            WriteNumber(fd, pc - range.base, hexBase);
            WriteText(fd, ") [0x");
            WriteNumber(fd, pc, hexBase);
            WriteText(fd, "]\n");
            return true;
        }
    }
    return false;
}

void WriteStack(int fd, const ucontext_t &context)
{
#if defined(__x86_64__)
    const auto &regs = context.uc_mcontext.gregs;
    uintptr_t pc = regs[REG_RIP];
    uintptr_t frame = regs[REG_RBP];
    uintptr_t lowerBound = regs[REG_RSP];
#elif defined(__aarch64__)
    constexpr size_t frameRegister = 29;
    uintptr_t pc = context.uc_mcontext.pc;
    uintptr_t frame = context.uc_mcontext.regs[frameRegister];
    uintptr_t lowerBound = context.uc_mcontext.sp;
#else
    (void)context;
    WriteText(fd, "Stack unavailable on this architecture\n");
#endif
#if defined(__x86_64__) || defined(__aarch64__)
    // Read only frame links and return PCs. A corrupt frame must not fault the
    // handler or cause arbitrary stack contents to be printed as addresses.
    constexpr size_t maxDepth = 50;
    constexpr uintptr_t maxStackSpan = 64 * 1024 * 1024;
    const uintptr_t upperBound = lowerBound + maxStackSpan;
    const int memory = open("/proc/self/mem", O_RDONLY | O_CLOEXEC);
    for (size_t index = 0; index < maxDepth; ++index) {
        if (!WriteFrame(fd, index, pc)) {
            if (index != 0) {
                break;
            }
            WriteText(fd, "stack[0]:unknown module\n");
        }
        struct Frame {
            uintptr_t previous;
            uintptr_t returnAddress;
        } record {};
        if (memory < 0 || frame < lowerBound || frame >= upperBound || frame % alignof(Frame) != 0 ||
            lseek(memory, static_cast<off_t>(frame), SEEK_SET) < 0 ||
            read(memory, &record, sizeof(record)) != static_cast<ssize_t>(sizeof(record))) {
            break;
        }
        lowerBound = frame + sizeof(record);
        frame = record.previous;
        pc = record.returnAddress;
    }
    if (memory >= 0) {
        (void)close(memory);
    }
#endif
}

int OpenCrashDirectory()
{
    if (g_paths.directory[0] == '\0') {
        return -1;
    }
    (void)mkdir(g_paths.directory, S_IRWXU);
    const int dirFd = open(g_paths.directory, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (dirFd < 0) {
        return -1;
    }
    struct stat info {};
    if (fstat(dirFd, &info) != 0 || !S_ISDIR(info.st_mode) || info.st_uid != geteuid()) {
        (void)close(dirFd);
        return -1;
    }
    if (fchmod(dirFd, S_IRWXU) != 0) {
        (void)close(dirFd);
        return -1;
    }
    return dirFd;
}

int OpenReportAt(int dirFd, const char *name)
{
    const int fd = openat(dirFd, name,
        O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC | O_WRONLY | O_CREAT | O_APPEND, S_IRUSR | S_IWUSR);
    if (fd < 0) {
        return -1;
    }
    struct stat info {};
    if (fstat(fd, &info) != 0 || !S_ISREG(info.st_mode) || info.st_uid != geteuid() || info.st_nlink != 1) {
        (void)close(fd);
        return -1;
    }
    if (fchmod(fd, S_IRUSR | S_IWUSR) != 0) {
        (void)close(fd);
        return -1;
    }
    return fd;
}

void SignalHandler(int sig, siginfo_t *, void *context)
{
    const int dirFd = OpenCrashDirectory();
    if (dirFd >= 0) {
        const int fd = OpenReportAt(dirFd, CRASH_DUMP_NAME);
        if (fd >= 0) {
            WriteText(fd, sig == SIGSEGV ?
                            "LSPServer has received a SIGSEGV signal. The crash stack is as follows:\n" :
                            "LSPServer has received a SIGABRT signal. The crash stack is as follows:\n");
            WriteStack(fd, *static_cast<const ucontext_t *>(context));
            CloseReport(fd);
        }
        const int messageFd = OpenReportAt(dirFd, MESSAGE_LOG_NAME);
        const int kernelFd = OpenReportAt(dirFd, KERNEL_LOG_NAME);
        WriteCompanionLogs(messageFd, kernelFd);
        if (messageFd >= 0) {
            CloseReport(messageFd);
        }
        if (kernelFd >= 0) {
            CloseReport(kernelFd);
        }
        (void)close(dirFd);
    }
    _exit(EXIT_FAILURE);
}
#elif defined(_WIN32)
constexpr size_t g_winPathSize = ark::LOG_PATH_MAX + sizeof("/.log/messageInfo.txt");
constexpr char g_crashDumpName[] = "crash.dump";
constexpr char g_messageLogName[] = "messageInfo.txt";
constexpr char g_kernelLogName[] = "kernelLog.txt";
struct CrashPaths {
    char directory[g_winPathSize]{};
    char crashDump[g_winPathSize]{};
    char messageLog[g_winPathSize]{};
    char kernelLog[g_winPathSize]{};
};

CrashPaths g_paths;

HANDLE OpenCrashDirectory()
{
    if (g_paths.directory[0] == '\0' || !g_security.ready) {
        return INVALID_HANDLE_VALUE;
    }
    if (!CreateDirectoryA(g_paths.directory, &g_security.attributes) &&
        GetLastError() != ERROR_ALREADY_EXISTS) {
        return INVALID_HANDLE_VALUE;
    }
    const HANDLE handle = CreateFileA(g_paths.directory,
        FILE_READ_ATTRIBUTES | READ_CONTROL | WRITE_DAC, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
        OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        return INVALID_HANDLE_VALUE;
    }
    if (!ValidateWinObject(handle, true)) {
        (void)CloseHandle(handle);
        return INVALID_HANDLE_VALUE;
    }
    return handle;
}

bool CopyPath(char *destination, size_t capacity, const std::string &source)
{
    if (source.empty() || source.size() >= capacity || source.find('\0') != std::string::npos) {
        return false;
    }
    (void)source.copy(destination, source.size());
    destination[source.size()] = '\0';
    return true;
}

const char *ReportException(const LPEXCEPTION_POINTERS &lpExceptionInfo)
{
    if (lpExceptionInfo == nullptr || lpExceptionInfo->ExceptionRecord == nullptr) {
        return "Unknown exception";
    }
    switch (lpExceptionInfo->ExceptionRecord->ExceptionCode) {
        case EXCEPTION_ACCESS_VIOLATION:
            return "Access violation";
        case EXCEPTION_IN_PAGE_ERROR:
            return "Exception: In page error";
        case EXCEPTION_BREAKPOINT:
            return "Exception: Breakpoint";
        case EXCEPTION_ARRAY_BOUNDS_EXCEEDED:
            return "Exception: Array index out of bounds";
        case EXCEPTION_STACK_OVERFLOW:
            return "Exception: Stack overflow";
        case EXCEPTION_PRIV_INSTRUCTION:
            return "Exception: General Protection Fault";
        case EXCEPTION_ILLEGAL_INSTRUCTION:
            return "Exception: Illegal instruction in program";
        case EXCEPTION_INT_OVERFLOW:
            return "Exception: Integer overflow";
        case EXCEPTION_INT_DIVIDE_BY_ZERO:
            return "Exception: Integer division by zero";
        case EXCEPTION_FLT_UNDERFLOW:
            return "Exception: Floating point value underflow";
        default:
            return "Unknown exception";
    }
}

void InitStack(DWORD &dwImageType, STACKFRAME64 &frame, const CONTEXT &context)
{
#ifdef _M_IX86
    frame.AddrPC.Offset = context.Eip;
    frame.AddrPC.Mode = AddrModeFlat;
    frame.AddrStack.Offset = context.Esp;
    frame.AddrStack.Mode = AddrModeFlat;
    frame.AddrFrame.Offset = context.Ebp;
    frame.AddrFrame.Mode = AddrModeFlat;
#elif _M_X64
    dwImageType = IMAGE_FILE_MACHINE_AMD64;
    frame.AddrPC.Offset = context.Rip;
    frame.AddrPC.Mode = AddrModeFlat;
    frame.AddrFrame.Offset = context.Rsp;
    frame.AddrFrame.Mode = AddrModeFlat;
    frame.AddrStack.Offset = context.Rsp;
    frame.AddrStack.Mode = AddrModeFlat;
#elif _M_IA64
    dwImageType = IMAGE_FILE_MACHINE_IA64;
    frame.AddrPC.Offset = context.StIIP;
    frame.AddrPC.Mode = AddrModeFlat;
    frame.AddrFrame.Offset = context.IntSp;
    frame.AddrFrame.Mode = AddrModeFlat;
    frame.AddrBStore.Offset = context.RsBSP;
    frame.AddrBStore.Mode = AddrModeFlat;
    frame.AddrStack.Offset = context.IntSp;
    frame.AddrStack.Mode = AddrModeFlat;
#else
#error "Platform not supported!"
#endif
}

bool ShouldReportException(const EXCEPTION_RECORD *record)
{
    if (record == nullptr) {
        return false;
    }
    switch (record->ExceptionCode) {
        case EXCEPTION_BREAKPOINT:
        case EXCEPTION_ACCESS_VIOLATION:
        case EXCEPTION_IN_PAGE_ERROR:
            return true;
        case EXCEPTION_ARRAY_BOUNDS_EXCEEDED:
        case EXCEPTION_STACK_OVERFLOW:
        case EXCEPTION_PRIV_INSTRUCTION:
        case EXCEPTION_ILLEGAL_INSTRUCTION:
        case EXCEPTION_INT_OVERFLOW:
        case EXCEPTION_INT_DIVIDE_BY_ZERO:
        case EXCEPTION_FLT_UNDERFLOW:
        case EXCEPTION_FLT_OVERFLOW:
        case EXCEPTION_FLT_DIVIDE_BY_ZERO:
        case EXCEPTION_FLT_STACK_CHECK:
        case EXCEPTION_DATATYPE_MISALIGNMENT:
            return true;
        default:
            return false;
    }
}

void WriteWindowsStack(ReportHandle dump, const EXCEPTION_POINTERS *info)
{
    constexpr unsigned int hexBase = 16;
    DWORD imageType = IMAGE_FILE_MACHINE_I386;
    STACKFRAME64 frame{};
    InitStack(imageType, frame, *info->ContextRecord);
    WriteText(dump, "stack[0]:0x");
    WriteNumber(dump, static_cast<uintptr_t>(frame.AddrPC.Offset), hexBase);
    WriteText(dump, "\n");
    constexpr unsigned int maxFrames = 32;
    void *frames[maxFrames]{};
    const USHORT captured = CaptureStackBackTrace(0, maxFrames, frames, nullptr);
    for (USHORT i = 0; i < captured; ++i) {
        WriteText(dump, "stack[");
        WriteNumber(dump, static_cast<uintptr_t>(i) + 1);
        WriteText(dump, "]:0x");
        WriteNumber(dump, reinterpret_cast<uintptr_t>(frames[i]), hexBase);
        WriteText(dump, "\n");
    }
}
#endif
} // namespace

namespace ark {
void CrashReporter::RecordMessageSize(size_t bytes)
{
    if (g_recording) {
        g_messages.Add(bytes);
    }
}

void CrashReporter::RecordCompilerEvent(const std::string &name, bool started)
{
#if defined(__linux__) || defined(_WIN32)
    if (!g_recording) {
        return;
    }
    for (size_t i = 0; i < std::size(g_compilerApis); ++i) {
        if (name == g_compilerApis[i]) {
            thread_local const CompilerThread worker{};
            g_compilerEvents.Add(worker.tag | ((i + 1) << 1) | static_cast<size_t>(started));
            return;
        }
    }
#else
    (void)name;
    (void)started;
#endif
}

#ifdef __linux__
void CrashReporter::RegisterHandlers()
{
    if (g_recording.exchange(true)) {
        return;
    }
    const auto root = Logger::GetLogPath();
    g_paths.directory[0] = '\0';
    if (!root.empty() && root.find('\0') == std::string::npos) {
        const auto directory = Cangjie::FileUtil::JoinPath(root, ".log");
        if (!directory.empty() && directory.size() < PATH_SIZE && directory.find('\0') == std::string::npos) {
            (void)directory.copy(g_paths.directory, directory.size());
            g_paths.directory[directory.size()] = '\0';
        }
    }
    (void)dl_iterate_phdr(SaveCodeRanges, nullptr);
    struct sigaction pipeAction {};
    pipeAction.sa_handler = SIG_IGN;
    (void)sigemptyset(&pipeAction.sa_mask);
    (void)sigaction(SIGPIPE, &pipeAction, nullptr);

    struct sigaction action {};
    action.sa_sigaction = SignalHandler;
    (void)sigemptyset(&action.sa_mask);
    action.sa_flags = SA_SIGINFO | SA_RESETHAND;
    (void)sigaction(SIGABRT, &action, nullptr);
    (void)sigaction(SIGSEGV, &action, nullptr);
}
#elif defined(_WIN32)
LONG WINAPI VectoredExceptionHandler(PEXCEPTION_POINTERS pExceptionInfo)
{
    static std::atomic_flag handling = ATOMIC_FLAG_INIT;
    if (handling.test_and_set(std::memory_order_acquire)) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    if (pExceptionInfo == nullptr || pExceptionInfo->ExceptionRecord == nullptr ||
        pExceptionInfo->ContextRecord == nullptr || !ShouldReportException(pExceptionInfo->ExceptionRecord)) {
        handling.clear(std::memory_order_release);
        return EXCEPTION_CONTINUE_SEARCH;
    }
    const char *reason = ReportException(pExceptionInfo);
    if (g_paths.directory[0] != '\0' && g_security.ready) {
        const HANDLE directoryHandle = OpenCrashDirectory();
        if (directoryHandle != INVALID_HANDLE_VALUE) {
            const ReportHandle dump = OpenReport(g_paths.crashDump);
            if (IsValidReport(dump)) {
                WriteText(dump, "LSPServer has received ");
                WriteText(dump, reason);
                WriteText(dump, " Exception. The crash stack is as follows:\n");
                WriteWindowsStack(dump, pExceptionInfo);
                CloseReport(dump);
            }
            const ReportHandle messageFd = OpenReport(g_paths.messageLog);
            const ReportHandle kernelFd = OpenReport(g_paths.kernelLog);
            WriteCompanionLogs(messageFd, kernelFd);
            if (IsValidReport(messageFd)) {
                CloseReport(messageFd);
            }
            if (IsValidReport(kernelFd)) {
                CloseReport(kernelFd);
            }
            (void)CloseHandle(directoryHandle);
        }
    }
    handling.clear(std::memory_order_release);
    return EXCEPTION_CONTINUE_SEARCH;
}

void CrashReporter::RegisterHandlers()
{
    if (!g_recording.exchange(true)) {
        g_paths = CrashPaths{};
        (void)PrepareWinSecurity();
        const auto root = Logger::GetLogPath();
        if (!root.empty() && root.find('\0') == std::string::npos) {
            const auto directory = Cangjie::FileUtil::JoinPath(root, ".log");
            if (CopyPath(g_paths.directory, sizeof(g_paths.directory), directory)) {
                (void)CopyPath(g_paths.crashDump, sizeof(g_paths.crashDump),
                    Cangjie::FileUtil::JoinPath(directory, g_crashDumpName));
                (void)CopyPath(g_paths.messageLog, sizeof(g_paths.messageLog),
                    Cangjie::FileUtil::JoinPath(directory, g_messageLogName));
                (void)CopyPath(g_paths.kernelLog, sizeof(g_paths.kernelLog),
                    Cangjie::FileUtil::JoinPath(directory, g_kernelLogName));
            }
        }
        AddVectoredExceptionHandler(0, VectoredExceptionHandler);
    }
}
#elif defined(__APPLE__)
void CrashReporter::RegisterHandlers()
{}
#endif
} // namespace ark

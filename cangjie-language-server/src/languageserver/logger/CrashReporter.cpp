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

int OpenReport(const char *file)
{
#ifdef __linux__
    constexpr mode_t crashLogMode = S_IRUSR | S_IWUSR | S_IRGRP | S_IWGRP | S_IROTH | S_IWOTH;
    return open(file, O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC | O_NONBLOCK, crashLogMode);
#else
    return _open(file, _O_WRONLY | _O_APPEND | _O_CREAT | _O_TEXT | _O_NOINHERIT, _S_IREAD | _S_IWRITE);
#endif
}

void CloseReport(int fd)
{
#ifdef __linux__
    (void)close(fd);
#else
    (void)_close(fd);
#endif
}

void WriteText(int fd, const char *text)
{
#ifdef __linux__
    const auto written = write(fd, text, std::strlen(text));
#else
    const auto written = _write(fd, text, static_cast<unsigned int>(std::strlen(text)));
#endif
    (void)written;
}

constexpr unsigned int g_decimalBase = 10;
void WriteNumber(int fd, uintptr_t value, unsigned int radix = g_decimalBase)
{
    constexpr char digits[] = "0123456789abcdef";
    char buffer[std::numeric_limits<uintptr_t>::digits10 + 2]{};
    auto pos = sizeof(buffer) - 1;
    do {
        buffer[--pos] = digits[value % radix];
        value /= radix;
    } while (value != 0);
    WriteText(fd, buffer + pos);
}

void WriteCompanionLogs(const char *messages, const char *kernel)
{
    const int messageFd = OpenReport(messages);
    if (messageFd >= 0) {
        g_messages.Visit([messageFd](size_t bytes) {
            WriteText(messageFd, "Received RPC bytes: ");
            WriteNumber(messageFd, bytes);
            WriteText(messageFd, "\n");
        });
        CloseReport(messageFd);
    }
    const int kernelFd = OpenReport(kernel);
    if (kernelFd >= 0) {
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
        CloseReport(kernelFd);
    }
}
#endif

#ifdef __linux__
// Resolve immutable paths and module names before installing the handlers.
// The files themselves must be opened at crash time to respect log rotation.
constexpr size_t g_pathSize = ark::LOG_PATH_MAX + sizeof("/.log/messageInfo.txt");
struct CrashPaths {
    char directory[g_pathSize]{};
    char dump[g_pathSize]{};
    char messages[g_pathSize]{};
    char kernel[g_pathSize]{};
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

void SignalHandler(int sig, siginfo_t *, void *context)
{
    constexpr mode_t directoryMode = S_IRWXU | S_IRGRP | S_IXGRP | S_IROTH | S_IXOTH;
    (void)mkdir(g_paths.directory, directoryMode);
    const int fd = OpenReport(g_paths.dump);
    if (fd >= 0) {
        WriteText(fd, sig == SIGSEGV ? "LSPServer has received a SIGSEGV signal. The crash stack is as follows:\n" :
                                      "LSPServer has received a SIGABRT signal. The crash stack is as follows:\n");
        WriteStack(fd, *static_cast<const ucontext_t *>(context));
        CloseReport(fd);
    }
    WriteCompanionLogs(g_paths.messages, g_paths.kernel);
    _exit(EXIT_FAILURE);
}
#elif defined(_WIN32)
std::string ReportException(const LPEXCEPTION_POINTERS &lpExceptionInfo)
{
    std::string exceptionReason = "Exception(" + std::to_string(lpExceptionInfo->ExceptionRecord->ExceptionCode) + "):";
    switch (lpExceptionInfo->ExceptionRecord->ExceptionCode) {
        case EXCEPTION_ACCESS_VIOLATION:
            exceptionReason = "Access violation";
            break;
        case EXCEPTION_BREAKPOINT:
            exceptionReason = "Exception: Breakpoint";
            break;
        case EXCEPTION_ARRAY_BOUNDS_EXCEEDED:
            exceptionReason = "Exception: Array index out of bounds";
            break;
        case EXCEPTION_STACK_OVERFLOW:
            exceptionReason = "Exception: Stack overflow";
            break;
        case EXCEPTION_PRIV_INSTRUCTION:
            exceptionReason = "Exception: General Protection Fault";
            break;
        case EXCEPTION_ILLEGAL_INSTRUCTION:
            exceptionReason = "Exception: Illegal instruction in program";
            break;
        case EXCEPTION_INT_OVERFLOW:
            exceptionReason = "Exception: Integer overflow";
            break;
        case EXCEPTION_INT_DIVIDE_BY_ZERO:
            exceptionReason = "Exception: Integer division by zero";
            break;
        case EXCEPTION_FLT_UNDERFLOW:
            exceptionReason = "Exception: Floating point value underflow";
            break;
        default:
            exceptionReason = "Unknown exception";
    }
    return exceptionReason;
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
    const auto directory = Cangjie::FileUtil::JoinPath(Logger::GetLogPath(), ".log");
    (void)directory.copy(g_paths.directory, g_pathSize - 1);
    (void)(directory + "/crash.dump").copy(g_paths.dump, g_pathSize - 1);
    (void)(directory + "/messageInfo.txt").copy(g_paths.messages, g_pathSize - 1);
    (void)(directory + "/kernelLog.txt").copy(g_paths.kernel, g_pathSize - 1);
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
    std::string baseDir = ark::Logger::GetLogPath();
    std::string dotLogDir = Cangjie::FileUtil::JoinPath(baseDir, ".log");
    (void)Cangjie::FileUtil::CreateDirs(dotLogDir + ark::FILE_SEPARATOR);
    WriteCompanionLogs((dotLogDir + ark::FILE_SEPARATOR + "messageInfo.txt").c_str(),
        (dotLogDir + ark::FILE_SEPARATOR + "kernelLog.txt").c_str());
    std::ofstream ofs{dotLogDir + ark::FILE_SEPARATOR + "crash.dump", std::ios::app};
    std::stringstream log;
    const int maxNameLength = 500;
    auto reason = ReportException(pExceptionInfo);
    log << "LSPServer has received " + reason + " Exception. The crash stack is as follows:" << std::endl;
    HANDLE hProcess = GetCurrentProcess();
    CONTEXT context = *(pExceptionInfo->ContextRecord);
    if (!SymInitialize(hProcess, NULL, TRUE)) {
        return EXCEPTION_EXECUTE_HANDLER;
    }
    DWORD dwImageType = IMAGE_FILE_MACHINE_I386;
    STACKFRAME64 frame;
    InitStack(dwImageType, frame, context);
    int index = 0;
    while (true) {
        if (StackWalk64(dwImageType, hProcess, GetCurrentThread(), &frame, &context, NULL, SymFunctionTableAccess64,
                        SymGetModuleBase64, nullptr)) {
            std::stringstream ss;
            ss << "stack[" << index << "]:0x" << std::hex << frame.AddrPC.Offset << "  0x" << std::hex
            << frame.AddrFrame.Offset << std::endl;
            log << Logger::Instance().LogInfo(ark::MessageType::MSG_ERROR, ss.str());
            index++;
        } else {
            break;
        }
        if (frame.AddrFrame.Offset == 0) {
            break;
        }
        BYTE symbolBuffer[sizeof(IMAGEHLP_SYMBOL64) + maxNameLength];
        IMAGEHLP_SYMBOL64 *pSymbol = reinterpret_cast<IMAGEHLP_SYMBOL64 *>(symbolBuffer);
        pSymbol->SizeOfStruct = sizeof(symbolBuffer);
        pSymbol->MaxNameLength = maxNameLength;
        DWORD64 dwDisplament = 0;
        if (SymGetSymFromAddr(hProcess, frame.AddrPC.Offset, &dwDisplament, pSymbol)) {
            std::stringstream ss;
            ss << "symbol:" << pSymbol->Name << std::endl;
            log << Logger::Instance().LogInfo(ark::MessageType::MSG_ERROR, ss.str());
        }
    }
    ofs << log.str();
    ofs.close();
    SymCleanup(hProcess);
    return EXCEPTION_EXECUTE_HANDLER;
}

void CrashReporter::RegisterHandlers()
{
    if (!g_recording.exchange(true)) {
        AddVectoredExceptionHandler(0, VectoredExceptionHandler);
    }
}
#elif defined(__APPLE__)
void CrashReporter::RegisterHandlers()
{}
#endif
} // namespace ark

// Copyright (c) Huawei Technologies Co., Ltd. 2025-2026. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0 
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/user.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <sys/ptrace.h>
#include <sys/wait.h>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <limits>
#include <iostream>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <tuple>
#include <regex>
#include <ratio>
#include <thread>
#include <cxxabi.h>
#include "Demangler/CangjieDemangle.h"
#include "Symbol/Elf.h"
#include "Recorder/LinuxRecorder.h"

#ifndef PAGE_SIZE
#define PAGE_SIZE 0x1000
#endif

/*
 * Since the mmap size of the perf data should be 1+2^n pages, where the first page is a metadata page,
 * and the rest is the ring-buffer pages, so the ring-buffer size should be 2^n pages.
 */
static constexpr uint64_t RBUF_SIZE = 256 * PAGE_SIZE;
static const std::string TMP_SAMPLE_DATA_FILE_PREFIX = "cjprof-cpu-sample-data-";

static bool WaitForChildExit(pid_t pid)
{
    using Clock = std::chrono::steady_clock;
    const auto deadline = Clock::now() + std::chrono::seconds(2);
    while (Clock::now() < deadline) {
        int status = 0;
        const pid_t waited = waitpid(pid, &status, WNOHANG);
        if (waited == 0) {
            std::this_thread::sleep_until(std::min(deadline, Clock::now() + std::chrono::milliseconds(10)));
            continue;
        }
        if (waited == -1) {
            if (errno == EINTR) {
                continue;
            }
            fprintf(stderr, "error: Cannot wait for child %d (%d).\n", pid, errno);
            return false;
        }
        if (WIFEXITED(status) || WIFSIGNALED(status)) {
            return true;
        }
        const int sig = (status >> 16) != 0 ? 0 : WSTOPSIG(status);
        if (WIFSTOPPED(status) && ptrace(PTRACE_CONT, pid, nullptr, sig) == -1 && errno != ESRCH) {
            fprintf(stderr, "error: Cannot resume stopping child %d (%d).\n", pid, errno);
            return false;
        }
    }
    fprintf(stderr, "error: Timed out waiting for child %d to exit.\n", pid);
    return false;
}

static bool ContTracee(pid_t pid, int sig)
{
    if (ptrace(PTRACE_CONT, pid, nullptr, sig) == -1) {
        fprintf(stderr, "error: ptrace(PTRACE_CONT) failed for pid %d (%d).\n", pid, errno);
        return false;
    }
    return true;
}

bool LinuxRecorder::Start()
{
    if (!CreateSampleDirectory()) {
        return false;
    }
    m_stop = false;
    m_sampleFailed = false;
    m_pids.clear();
    m_mmaps.clear();
    m_symbols.clear();
    m_dylibBases.clear();
    auto tracedPids = TraceProcess();
    if (tracedPids.empty()) {
        CleanupSampleDirectory();
        return false;
    }
    bool traceFailed = false;
    for (auto pid : tracedPids) {
        ptrace(PTRACE_SETOPTIONS, pid, nullptr, PTRACE_O_TRACECLONE | PTRACE_O_TRACEEXIT);
        if (!Start(pid)) {
            traceFailed = true;
        }
    }

    const pid_t launchPid = m_cfg.mode == Cfg::LAUNCH ? tracedPids.front() : -1;
    bool launchReaped = false;
    pid_t reapedWakeup = -1;
    static std::atomic<pid_t> wakeupPid{-1};
    static_assert(std::atomic<pid_t>::is_always_lock_free);
    wakeupPid = -1;
    auto previousHandler = signal(SIGINT, [](int sig) {
        signal(sig, SIG_DFL);

        /* Create a child process that exits immediately to wake up the `wait()` system call in the following loop. */
        const pid_t child = fork();
        if (child == 0) {
            _exit(0);
        }
        wakeupPid = child;
        LinuxRecorder::GetInstance().Stop();
    });

    /* Check the stop event by status */
    auto traceEventChecker = [](uint64_t status, uint64_t event) { return (status >> 8U) == (SIGTRAP | (event << 8U)); };
    while (!m_sampleThreads.empty() && !m_stop) {
        int status = 0;
        auto pid = wait(&status);
        if (pid == -1) {
            if (errno == EINTR) {
                continue;
            }
            fprintf(stderr, "error: Cannot wait for a trace event (%d).\n", errno);
            traceFailed = true;
            break;
        }
        if (WIFEXITED(status) || WIFSIGNALED(status)) {
            if (pid == launchPid) {
                launchReaped = true;
            }
            if (std::find(m_pids.begin(), m_pids.end(), pid) == m_pids.end()) {
                reapedWakeup = pid;
            }
            Stop(pid);
        } else if (traceEventChecker(status, PTRACE_EVENT_CLONE)) {
            unsigned long eventMessage = 0;
            if (ptrace(PTRACE_GETEVENTMSG, pid, nullptr, &eventMessage) == -1) {
                fprintf(stderr, "error: ptrace(PTRACE_GETEVENTMSG) failed for pid %d (%d).\n", pid, errno);
                traceFailed = true;
                eventMessage = 0;
            }
            if (!ContTracee(pid, 0)) {
                traceFailed = true;
                break;
            }
            if (eventMessage != 0 && !Start(static_cast<pid_t>(eventMessage))) {
                traceFailed = true;
            }
        } else if (traceEventChecker(status, PTRACE_EVENT_EXIT)) {
            Stop(pid);
        } else if (WIFSTOPPED((unsigned int)status)) {
            int sig = WSTOPSIG((unsigned int)status);
            if (sig == SIGSTOP || sig == SIGTSTP || sig == SIGTTIN || sig == SIGTTOU) {
                sig = 0;
            }
            if (!ContTracee(pid, sig)) {
                traceFailed = true;
                break;
            }
        }
    }

    while (!m_sampleThreads.empty()) {
        Stop(m_sampleThreads.begin()->first);
    }

    if (previousHandler != SIG_ERR) {
        signal(SIGINT, previousHandler);
    }
    if (m_stop && launchPid > 0 && !launchReaped) {
        if (kill(launchPid, SIGTERM) == -1 && errno != ESRCH) {
            fprintf(stderr, "error: Cannot terminate child %d (%d).\n", launchPid, errno);
            traceFailed = true;
        } else if (!WaitForChildExit(launchPid)) {
            traceFailed = true;
        }
    }
    const pid_t wakeup = wakeupPid.load();
    if (wakeup > 0 && wakeup != reapedWakeup && !WaitForChildExit(wakeup)) {
        traceFailed = true;
    }

    bool merged = false;
    try {
        merged = !m_sampleFailed && MergeSampleData();
    } catch (const std::exception &error) {
        fprintf(stderr, "error: Cannot merge sampling data: %s.\n", error.what());
    }
    if (merged && !traceFailed) {
        CleanupSampleDirectory();
        return true;
    }
    if (merged) {
        fprintf(stderr, "warning: Partial sampling data written to '%s'.\n", m_cfg.output.c_str());
    }
    fprintf(stderr, "error: Sampling data retained in '%s'.\n", m_sampleDirectory.c_str());
    close(m_sampleDirectoryFd);
    m_sampleDirectoryFd = -1;
    return false;
}

bool LinuxRecorder::CreateSampleDirectory()
{
    // Use a fresh private directory in the caller's working directory.
    char path[] = "./cjprof-logs-XXXXXX";
    if (mkdtemp(path) == nullptr) {
        fprintf(stderr, "error: Cannot create private sampling directory (%d).\n", errno);
        return false;
    }
    m_sampleDirectory = path;
    m_sampleDirectoryFd = open(path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (m_sampleDirectoryFd < 0) {
        fprintf(stderr, "error: Cannot open sampling directory '%s' (%d).\n", path, errno);
        rmdir(path);
        return false;
    }
    return true;
}

void LinuxRecorder::Stop()
{
    m_stop = true;
}

void LinuxRecorder::SampleThreadEntry(pid_t pid)
{
    perf_event_attr attr = {0};
    attr.size = sizeof(perf_event_attr);
    attr.type = PERF_TYPE_SOFTWARE;
    attr.config = PERF_COUNT_SW_CPU_CLOCK;
    attr.freq = 1;
    attr.sample_freq = m_cfg.freq;
    attr.sample_type = PERF_SAMPLE_CALLCHAIN;
    attr.mmap = 1;
    attr.exclude_kernel = 1;
    attr.disabled = 1;

    int fd = static_cast<int>(syscall(__NR_perf_event_open, &attr, pid, -1, -1, 0));
    if (fd < 0) {
        m_sampleFailed = true;
        fprintf(stderr, "error: Open perf event failed (%d).\n", errno);
        return;
    }

    auto addr = mmap(0, PAGE_SIZE + RBUF_SIZE, PROT_READ, MAP_SHARED, fd, 0);
    if (addr == MAP_FAILED) {
        m_sampleFailed = true;
        fprintf(stderr, "error: No memory enough for sample data.\n");
        close(fd);
        return;
    }

    fcntl(fd, F_SETFL, O_NONBLOCK | O_ASYNC);
    fcntl(fd, F_SETSIG, SIGIO);

    f_owner_ex owner = { F_OWNER_TID, (pid_t)syscall(__NR_gettid) };
    fcntl(fd, F_SETOWN_EX, &owner);

    signal(SIGIO, [](int sig) { (void)sig; });

    if (ioctl(fd, PERF_EVENT_IOC_RESET, 0) < 0 || ioctl(fd, PERF_EVENT_IOC_ENABLE, 0) < 0) {
        fprintf(stderr, "error: Cannot enable perf event (%d).\n", errno);
        m_sampleFailed = true;
        munmap(addr, PAGE_SIZE + RBUF_SIZE);
        close(fd);
        return;
    }

    std::string name = TMP_SAMPLE_DATA_FILE_PREFIX + std::to_string(pid);
    int sampleFd = openat(m_sampleDirectoryFd, name.c_str(),
        O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
    FILE *sample = sampleFd < 0 ? nullptr : fdopen(sampleFd, "wb");
    if (sample != nullptr) {
        auto writeSample = [&](const char *data, size_t size) {
            if (size != 0 && fwrite(data, 1, size, sample) != size) {
                m_sampleFailed = true;
                return false;
            }
            return true;
        };
        auto rinfo = (const perf_event_mmap_page *)addr;
        std::string_view rbuf((const char *)addr + PAGE_SIZE, RBUF_SIZE);
        uint64_t last = 0;
        while (!IsSampleThreadStopRequested(pid)) {
            uint64_t head = rinfo->data_head % RBUF_SIZE;
            uint64_t tail = last;
            if (head >= tail) {
                if (!writeSample(rbuf.data() + tail, head - tail)) {
                    break;
                }
            } else {
                if (!writeSample(rbuf.data() + tail, RBUF_SIZE - tail) ||
                    !writeSample(rbuf.data(), head)) {
                    break;
                }
            }

            last = head;
            usleep(1);
        }

        if (fclose(sample) != 0) {
            m_sampleFailed = true;
        }
    } else {
        if (sampleFd >= 0) {
            close(sampleFd);
        }
        m_sampleFailed = true;
        fprintf(stderr, "error: Cannot create sampling file '%s' (%d).\n", name.c_str(), errno);
    }

    ioctl(fd, PERF_EVENT_IOC_DISABLE, 0);
    close(fd);

    munmap(addr, PAGE_SIZE + RBUF_SIZE);
}

static std::string GetSymNameByAddr(const std::vector<Symbol> &syms, uint64_t addr)
{
    Symbol sym = { addr, 1, "" };
    auto it = std::lower_bound(syms.begin(), syms.end(), sym);
    if (it == syms.end()) {
        return std::string();
    }

    /* 'sym' equals to '*it' */
    if (!(sym < *it) && !(*it < sym)) {
        /* Try using the demangle rule of Cangjie first. */
        auto demangle = Cangjie::Demangle((*it).name).GetFullName();
        /* If it is not a Cangjie mangled name, try using the demangle rule of C++. */
        if (demangle == (*it).name) {
            int status;
            char* demangled = abi::__cxa_demangle((*it).name.c_str(), nullptr, nullptr, &status);
            if (status == 0 && demangled) {
                std::string result(demangled);
                free(demangled);
                return result;
            }
        }

        return demangle;
    }

    return "";
}

bool LinuxRecorder::MergeSampleData()
{
    printf("Generating sampling data...\n");
    for (auto mmap : m_mmaps) {
        auto elfSyms = Elf::ParseSymbols(mmap.file);
        if (mmap.dynamic) {
            for (auto &sym : elfSyms) {
                sym.addr += m_dylibBases[mmap.file];
            }
        }

        if (elfSyms.empty()) {
            continue;
        }

        std::sort(elfSyms.begin(), elfSyms.end());
        m_symbols.insert(m_symbols.end(), elfSyms.begin(), elfSyms.end());
    }

    Hprof hprof;
    for (auto pid : m_pids) {
        std::string name = TMP_SAMPLE_DATA_FILE_PREFIX + std::to_string(pid);
        int fd = openat(m_sampleDirectoryFd, name.c_str(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
        if (fd < 0) {
            fprintf(stderr, "error: Cannot open sampling file '%s' (%d).\n", name.c_str(), errno);
            return false;
        }
        struct stat info = {};
        if (fstat(fd, &info) < 0 || !S_ISREG(info.st_mode) || info.st_uid != geteuid() ||
            info.st_nlink != 1 || (info.st_mode & 0077) != 0 || info.st_size < 0 ||
            static_cast<uintmax_t>(info.st_size) > std::numeric_limits<size_t>::max()) {
            fprintf(stderr, "error: Invalid sampling file '%s'.\n", name.c_str());
            close(fd);
            return false;
        }
        // Own the descriptor across allocations and decoding, including exceptions.
        auto closer = [](FILE *file) { fclose(file); };
        std::unique_ptr<FILE, decltype(closer)> input(fdopen(fd, "rb"), closer);
        if (!input) {
            close(fd);
            return false;
        }
        size_t size = static_cast<size_t>(info.st_size);
        auto data = std::make_unique<char[]>(size);
        if (size != 0 && fread(data.get(), 1, size, input.get()) != size) {
            fprintf(stderr, "error: Cannot read complete sampling file '%s'.\n", name.c_str());
            return false;
        }

        AnalyzeSampleData(hprof, std::move(data), size);
    }

    auto data = hprof.GenData();
    std::ofstream output(m_cfg.output, std::ios::binary);
    if (!output) {
        fprintf(stderr, "error: Create out file '%s' failed.\n", m_cfg.output.c_str());
        return false;
    }

    output.write(data.data(), data.size());
    output.close();
    if (output.fail()) {
        fprintf(stderr, "error: Cannot finish output file '%s'.\n", m_cfg.output.c_str());
        return false;
    }
    return true;
}

void LinuxRecorder::AnalyzeSampleData(Hprof &hprof, std::unique_ptr<char[]> data, size_t size)
{
    if (!data) {
        return;
    }
    auto period = std::micro::den / m_cfg.freq;
    uint64_t offset = 0;
    while (offset < size) {
        auto header = (const perf_event_header *)(data.get() + offset);
        if ((header->size == 0) || (header->size > size - offset)) {
            break;
        }

        if (header->type != PERF_RECORD_SAMPLE) {
            offset += header->size;
            continue;
        }

        auto sample = (const PerfRecordSample *)header;
        size_t expectedSampleSize = sizeof(PerfRecordSample) + sample->nr * sizeof(uint64_t);
        if (expectedSampleSize > header->size) {
            offset += header->size;
            continue;
        }

        std::vector<std::string> callChain;
        for (size_t i = 0; i < sample->nr; i++) {
            auto addr = sample->ips[i];
            if (addr == 0) {
                break;
            }
            if (addr >= PERF_CONTEXT_MAX) {
                continue;
            }

            auto mmap = std::lower_bound(m_mmaps.begin(), m_mmaps.end(), Mmap({ addr, 1, "", false }));
            if (mmap == m_mmaps.end() || addr < mmap->addr) {
                std::ostringstream frame;
                frame << "[unknown@0x" << std::hex << addr << "]";
                callChain.push_back(frame.str());
                continue;
            }

            auto name = GetSymNameByAddr(m_symbols, addr);
            if (!name.empty()) {
                callChain.push_back(name);
            } else {
                std::stringstream ss;
                ss << "[" << mmap->file.substr(mmap->file.rfind('/') + 1) << "+0x" << std::hex <<
                    (mmap->dynamic ? addr - m_dylibBases[mmap->file] : addr) << "]";
                callChain.push_back(ss.str());
            }
        }

        if (!callChain.empty()) {
            hprof.PutCpuSample(callChain, static_cast<unsigned int>(period));
        }

        offset += header->size;
    }
}

void LinuxRecorder::CleanupSampleDirectory()
{
    for (auto pid : m_pids) {
        std::string name = TMP_SAMPLE_DATA_FILE_PREFIX + std::to_string(pid);
        if (unlinkat(m_sampleDirectoryFd, name.c_str(), 0) != 0 && errno != ENOENT) {
            fprintf(stderr, "warning: Cannot remove sampling file '%s' (%d).\n", name.c_str(), errno);
        }
    }
    close(m_sampleDirectoryFd);
    m_sampleDirectoryFd = -1;
    if (rmdir(m_sampleDirectory.c_str()) != 0) {
        fprintf(stderr, "warning: Cannot remove sampling directory '%s' (%d).\n",
            m_sampleDirectory.c_str(), errno);
    }
}


bool LinuxRecorder::IsSampleThreadStopRequested(pid_t pid)
{
    std::lock_guard<std::mutex> lock(m_stopMutex);
    auto it = m_stopSampleThread.find(pid);
    return (it == m_stopSampleThread.end()) || it->second;
}

bool LinuxRecorder::Start(pid_t pid)
{
    m_pids.push_back(pid);
    {
        std::lock_guard<std::mutex> lock(m_stopMutex);
        m_stopSampleThread[pid] = false;
    }
    m_sampleThreads[pid] = std::thread(&LinuxRecorder::SampleThreadEntry, this, pid);
    if (!ContTracee(pid, 0)) {
        Stop(pid);
        return false;
    }
    return true;
}

void LinuxRecorder::Stop(pid_t pid)
{
    auto it = m_sampleThreads.find(pid);
    if (it == m_sampleThreads.end()) {
        return;
    }

    if (pid == m_pids[0] && !HandleProcessMaps(pid)) {
        fprintf(stderr, "warning: Cannot read process maps for pid %d. Unresolved frames will show raw addresses.\n",
            pid);
    }

    {
        std::lock_guard<std::mutex> lock(m_stopMutex);
        m_stopSampleThread[pid] = true;
    }
    if (it->second.joinable()) {
        it->second.join();
    }

    m_sampleThreads.erase(it);
    ptrace(PTRACE_DETACH, pid, nullptr, nullptr);
}

bool LinuxRecorder::HandleProcessMaps(pid_t pid)
{
    std::ifstream ifs("/proc/" + std::to_string(pid) + "/maps");
    if (ifs.fail()) {
        return false;
    }

    std::vector<std::string> lines;
    std::string line;
    while (std::getline(ifs, line)) {
        lines.push_back(line);
    }
    if (ifs.bad() || (ifs.fail() && !ifs.eof())) {
        return false;
    }

    ifs.close();

    /*
     * address           perms offset  dev   inode       pathname
     * 00400000-00452000 r-xp 00000000 08:02 173521      /usr/bin/dbus-daemon
     */
    std::regex ex("^([0-9a-f]+)-([0-9a-f]+) ([rwxp-]{4}) [0-9a-f]+ [0-9a-f]+:[0-9a-f]+ [0-9]+[\\s]+([\\S]+)$");
    std::smatch sm;
    for (const auto &line : lines) {
        if (!std::regex_match(line, sm, ex)) {
            continue;
        }

        auto start = std::strtoull(sm.str(1).c_str(), nullptr, 16);
        auto end = std::strtoull(sm.str(2).c_str(), nullptr, 16);
        auto perms = sm.str(3);
        auto name = sm.str(4);
        if (m_dylibBases.find(name) == m_dylibBases.end()) {
            m_dylibBases[name] = start;
        }

        if (perms == "r-xp") {
            m_mmaps.push_back({ start, end - start, name, Elf::GetType(name) == Elf::Type::DYN });
        }
    }
    return true;
}

static std::vector<pid_t> GetSubPid(pid_t pid)
{
    std::string path = "/proc/" + std::to_string(pid) + "/task";
    char *canonicalPath = realpath(path.c_str(), nullptr);
    if (canonicalPath == nullptr) {
        return {};
    }
    DIR *dir = opendir(canonicalPath);
    free(canonicalPath);
    if (!dir) {
        return {};
    }
    std::vector<pid_t> spids;
    for (auto ent = readdir(dir); ent != nullptr; ent = readdir(dir)) {
        std::string sdir(ent->d_name);
        if ((sdir == ".") || (sdir == "..")) {
            continue;
        }

        spids.push_back(std::stoi(sdir));
    }

    closedir(dir);

    return spids;
}

std::vector<pid_t> LinuxRecorder::TraceProcess()
{
    std::vector<pid_t> pids;
    pid_t pid;
    if (m_cfg.mode == LinuxRecorder::Cfg::LAUNCH) {
        pid = fork();
        if (pid == 0) {
            if ((ptrace(PTRACE_TRACEME, 0, 0, 0) < 0) || (execve(m_cfg.argv[0], m_cfg.argv, environ) < 0)) {
                exit(errno);
            }
        }
    } else {
        pid = m_cfg.pid;
        if (ptrace(PTRACE_ATTACH, pid, 0, 0) < 0) {
            fprintf(stderr, "error: Trace process (%d) failed (%d).\n", pid, errno);
            return pids;
        }
    }

    int status = 0;
    pid_t waited;
    do {
        waited = waitpid(pid, &status, 0);
    } while (waited < 0 && errno == EINTR);
    if (waited != pid || !WIFSTOPPED(status)) {
        if (m_cfg.mode == Cfg::LAUNCH) {
            fprintf(stderr, "error: Cannot start tracing command '%s'.\n", m_cfg.argv[0]);
        } else {
            fprintf(stderr, "error: Cannot start tracing process %d.\n", pid);
        }
        return pids;
    }

    pids.push_back(pid);
    if (m_cfg.mode == LinuxRecorder::Cfg::ATTACH) {
        for (auto spid : GetSubPid(pid)) {
            if (spid == pid) {
                continue;
            }

            if (ptrace(PTRACE_ATTACH, spid, 0, 0) < 0) {
                fprintf(stderr, "warning: Cannot attach thread %d (%d); skipping.\n", spid, errno);
                continue;
            }
            do {
                waited = waitpid(spid, &status, __WALL);
            } while (waited < 0 && errno == EINTR);
            if (waited != spid || !WIFSTOPPED(status)) {
                fprintf(stderr, "warning: Cannot confirm stop of thread %d; skipping.\n", spid);
                continue;
            }

            pids.push_back(spid);
        }
    }

    return pids;
}

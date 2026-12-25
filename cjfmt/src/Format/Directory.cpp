// Copyright (c) Huawei Technologies Co., Ltd. 2026. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include "Directory.h"
#include "cangjie/Basic/Print.h"
#include <algorithm>
#include <cerrno>
#include <climits>
#include <cstdint>
#include <fcntl.h>
#include <set>
#include <sys/stat.h>
#include <system_error>
#include <utility>
#ifdef _WIN32
#include <array>
#include <io.h>
#include <windows.h>
#include <winternl.h>
#else
#include <dirent.h>
#include <unistd.h>
#if defined(__linux__) && __has_include(<linux/openat2.h>)
#include <linux/openat2.h>
#include <sys/syscall.h>
#endif
#endif

namespace Cangjie::Format {
bool HasEnding(const std::string& text, const std::string& suffix)
{
    return text.size() >= suffix.size() && text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
}

#ifndef _WIN32
struct DirectoryFd {
    explicit DirectoryFd(int value) : fd(value) {}
    ~DirectoryFd() { close(fd); }
    DirectoryFd(const DirectoryFd&) = delete;
    DirectoryFd& operator=(const DirectoryFd&) = delete;
    const int fd;
};
#endif

namespace {
constexpr size_t MAX_DEPTH = 128;
constexpr size_t MAX_ENTRIES = 1000000;
enum class Entry { DIRECTORY, SOURCE, SKIP };
enum class DirectoryMode { TRAVERSE, SCAN, OUTPUT };

#ifdef _WIN32
using Identity = std::pair<ULONGLONG, std::array<BYTE, sizeof(FILE_ID_128)>>;
constexpr DWORD DIRECTORY_ACCESS = FILE_TRAVERSE | FILE_READ_ATTRIBUTES | SYNCHRONIZE;
constexpr DWORD SCAN_ACCESS = DIRECTORY_ACCESS | FILE_LIST_DIRECTORY;
constexpr DWORD SHARE = FILE_SHARE_READ | FILE_SHARE_WRITE;

// Open exactly one name relative to a held directory. Never truncate before inspecting the handle.
HANDLE OpenChild(const Directory& parent, const std::string& name, ULONG type, ACCESS_MASK access, bool create)
{
    auto wide = StringConvertor::StringToWString(name);
    if (!wide || wide->size() > USHRT_MAX / sizeof(WCHAR) || wide->find_first_of(L"\\/:") != std::wstring::npos) {
        return nullptr;
    }
    const auto size = static_cast<USHORT>(wide->size() * sizeof(WCHAR));
    UNICODE_STRING part {size, size, wide->data()};
    OBJECT_ATTRIBUTES attributes {};
    InitializeObjectAttributes(&attributes, &part, OBJ_CASE_INSENSITIVE, parent.get(), nullptr);
    IO_STATUS_BLOCK status {};
    HANDLE handle = nullptr;
    const ULONG options = FILE_OPEN_REPARSE_POINT | FILE_SYNCHRONOUS_IO_NONALERT | type;

    if (NtCreateFile(&handle, access, &attributes, &status, nullptr, FILE_ATTRIBUTE_NORMAL,
        SHARE, create ? FILE_OPEN_IF : FILE_OPEN, options, nullptr, 0) < 0) {
        return nullptr;
    }
    BY_HANDLE_FILE_INFORMATION info {};
    if (!GetFileInformationByHandle(handle, &info) || (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
        (type == FILE_NON_DIRECTORY_FILE && (GetFileType(handle) != FILE_TYPE_DISK || info.nNumberOfLinks != 1))) {
        CloseHandle(handle);
        return nullptr;
    }
    return handle;
}

Directory OpenSubdir(const Directory& parent, const std::string& name, DirectoryMode mode)
{
    const auto access = mode == DirectoryMode::SCAN ? SCAN_ACCESS : DIRECTORY_ACCESS;
    HANDLE handle = OpenChild(parent, name, FILE_DIRECTORY_FILE, access, mode == DirectoryMode::OUTPUT);
    return handle ? Directory(handle, CloseHandle) : Directory {};
}

bool Identify(const Directory& dir, Identity& id)
{
    FILE_ID_INFO info {};
    if (!GetFileInformationByHandleEx(dir.get(), FileIdInfo, &info, sizeof(info))) {
        return false;
    }
    id.first = info.VolumeSerialNumber;
    std::copy_n(info.FileId.Identifier, id.second.size(), id.second.begin());
    return true;
}

std::string ToUtf8(const WCHAR* name, int length)
{
    int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, name, length, nullptr, 0, nullptr, nullptr);
    std::string result(size, '\0');
    if (size > 0 && !WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, name, length, result.data(), size,
        nullptr, nullptr)) {
        return {};
    }
    return result;
}

template <typename Visitor> bool Enumerate(const Directory& dir, Visitor visit, std::string& entryError)
{
    constexpr size_t BUFFER_SIZE = 16384;
    alignas(FILE_ID_BOTH_DIR_INFO) unsigned char buffer[BUFFER_SIZE];
    auto query = FileIdBothDirectoryRestartInfo;
    while (GetFileInformationByHandleEx(dir.get(), query, buffer, sizeof(buffer))) {
        query = FileIdBothDirectoryInfo;
        auto* item = reinterpret_cast<FILE_ID_BOTH_DIR_INFO*>(buffer);
        for (;;) {
            const auto flags = item->FileAttributes;
            const auto type = (flags & FILE_ATTRIBUTE_REPARSE_POINT) ? Entry::SKIP :
                ((flags & FILE_ATTRIBUTE_DIRECTORY) ? Entry::DIRECTORY : Entry::SOURCE);
            auto name = ToUtf8(item->FileName, static_cast<int>(item->FileNameLength / sizeof(WCHAR)));
            if (name.empty()) {
                entryError = "Cannot convert directory entry name to UTF-8";
                return false;
            }
            if (!visit(name, type)) {
                return false;
            }
            if (!item->NextEntryOffset) {
                break;
            }
            item = reinterpret_cast<FILE_ID_BOTH_DIR_INFO*>(reinterpret_cast<BYTE*>(item) + item->NextEntryOffset);
        }
    }
    const auto error = GetLastError();
    if (error == ERROR_NO_MORE_FILES) {
        return true;
    }
    entryError = "GetFileInformationByHandleEx failed with Windows error " + std::to_string(error);
    return false;
}

int OpenRegular(const Directory& dir, const std::string& name, int flags)
{
    const bool create = (flags & O_CREAT) != 0;
    ACCESS_MASK rights = FILE_READ_ATTRIBUTES | SYNCHRONIZE;
    if (!(flags & O_WRONLY)) {
        rights |= GENERIC_READ;
    }
    if (flags & (O_RDWR | O_WRONLY)) {
        rights |= GENERIC_WRITE;
    }
    HANDLE handle = OpenChild(dir, name, FILE_NON_DIRECTORY_FILE, rights, create);
    if (!handle) {
        return -1;
    }
    int fd = _open_osfhandle(reinterpret_cast<intptr_t>(handle), _O_BINARY | (flags & ~O_CREAT));
    if (fd < 0) {
        CloseHandle(handle);
    }
    return fd;
}
#else
using Identity = std::pair<dev_t, ino_t>;

// Intermediates require search permission only. Open a readable stream only for enumeration.
#if defined(O_PATH)
constexpr int SEARCH = O_PATH;
#elif defined(O_SEARCH)
constexpr int SEARCH = O_SEARCH;
#else
constexpr int SEARCH = O_RDONLY;
#endif
constexpr int DIRECTORY_FLAGS = SEARCH | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC;

Directory OwnDirectory(int fd)
{
    return fd < 0 ? nullptr : std::make_shared<DirectoryFd>(fd);
}

Directory OpenSubdir(const Directory& parent, const std::string& name, DirectoryMode mode)
{
    int fd = openat(parent->fd, name.c_str(), DIRECTORY_FLAGS);
    if (fd < 0 && mode == DirectoryMode::OUTPUT && errno == ENOENT) {
        if (mkdirat(parent->fd, name.c_str(), S_IRWXU | S_IRWXG | S_IRWXO) != 0 && errno != EEXIST) {
            return {};
        }
        fd = openat(parent->fd, name.c_str(), DIRECTORY_FLAGS);
    }
    return OwnDirectory(fd);
}

bool Identify(const Directory& dir, Identity& id)
{
    struct stat info {};
    if (fstat(dir->fd, &info) != 0) {
        return false;
    }
    id = {info.st_dev, info.st_ino};
    return true;
}

template <typename Visitor> bool Enumerate(const Directory& dir, Visitor visit, std::string& entryError)
{
    const int fd = openat(dir->fd, ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd < 0) {
        return false;
    }
    auto closeDir = [](DIR* d) { closedir(d); };
    std::unique_ptr<DIR, decltype(closeDir)> stream(fdopendir(fd), closeDir);
    if (!stream) {
        close(fd);
        return false;
    }
    errno = 0;
    while (const auto* item = readdir(stream.get())) {
        struct stat info {};
        if (fstatat(dir->fd, item->d_name, &info, AT_SYMLINK_NOFOLLOW) != 0) {
            const std::error_code error(errno, std::generic_category());
            entryError = std::string(item->d_name) + ": " + error.message();
            return false;
        }
        const auto type = S_ISDIR(info.st_mode) ? Entry::DIRECTORY :
            (S_ISREG(info.st_mode) ? Entry::SOURCE : Entry::SKIP);
        if (!visit(item->d_name, type)) {
            return false;
        }
        errno = 0;
    }
    return errno == 0;
}

int OpenRegular(const Directory& dir, const std::string& name, int flags)
{
    flags |= O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC | O_NOCTTY;
    // A regular entry may have changed since enumeration. Check the same descriptor used for I/O.
    constexpr mode_t fileMode = S_IRUSR | S_IWUSR | S_IRGRP | S_IWGRP | S_IROTH | S_IWOTH;
    const int fd = openat(dir->fd, name.c_str(), flags, fileMode);
    if (fd < 0) {
        return -1;
    }
    struct stat info {};
    if (fstat(fd, &info) != 0 || !S_ISREG(info.st_mode) || info.st_nlink != 1) {
        close(fd);
        return -1;
    }
    return fd;
}
#endif

// Only the root and current directory are retained, even for deeply nested inputs.
Directory Walk(Directory dir, const std::string& path, DirectoryMode mode)
{
    size_t start = 0;
    const auto last = path.find_last_not_of('/');
    while (dir && start < path.size()) {
        const auto end = path.find('/', start);
        const auto name = path.substr(start, end - start);
        if (!name.empty() && name != ".") {
            // Only the directory being enumerated needs list access.
            const bool traverse = name == ".." || (mode == DirectoryMode::SCAN && end < last);
            dir = OpenSubdir(dir, name, traverse ? DirectoryMode::TRAVERSE : mode);
        }
        if (end == std::string::npos) {
            break;
        }
        start = end + 1;
    }
    return dir;
}

// Collected prefixes always end with '/'. Only user-supplied roots may contain '..'.
Directory OpenPrefix(const Directory& root, const std::string& path, DirectoryMode mode)
{
    if (!root || path.empty()) {
        return root;
    }
    if (path.front() == '/' || path.back() != '/' || path.rfind("../", 0) == 0 ||
        path.find("/../") != std::string::npos) {
        return {};
    }
#if defined(__APPLE__) && defined(O_NOFOLLOW_ANY)
    if (__builtin_available(macOS 12.0, *)) {
        // Darwin rejects O_NOFOLLOW_ANY combined with O_NOFOLLOW.
        const int fd = openat(root->fd, path.c_str(), SEARCH | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW_ANY);
        if (fd >= 0) {
            return OwnDirectory(fd);
        }
    }
#elif defined(SYS_openat2) && defined(RESOLVE_NO_SYMLINKS)
    struct open_how how {};
    how.flags = DIRECTORY_FLAGS;
    how.resolve = RESOLVE_BENEATH | RESOLVE_NO_SYMLINKS;
    const int fd = static_cast<int>(syscall(SYS_openat2, root->fd, path.c_str(), &how, sizeof(how)));
    if (fd >= 0) {
        return OwnDirectory(fd);
    }
#endif
    // Older kernels, long paths and missing output directories still get one no-follow open per component.
    return Walk(root, path, mode);
}

Directory OpenUnvisitedDirectory(const Directory& root, const std::string& path, std::set<Identity>& visited)
{
    auto dir = OpenPrefix(root, path, DirectoryMode::SCAN);
    const char* error = nullptr;
    Identity id {};
    if (!dir) {
        error = "Cannot open source directory: ";
    } else if (!Identify(dir, id)) {
        error = "Cannot determine directory identity: ";
    } else if (!visited.insert(id).second) {
        error = "Directory already visited: ";
    } else {
        return dir;
    }
    Errorln(error, path.empty() ? "." : path);
    return {};
}
} // namespace

Directory OpenRoot(const std::string& path, bool create)
{
    if (path.empty()) {
        return {};
    }
    const auto mode = create ? DirectoryMode::OUTPUT : DirectoryMode::SCAN;
#ifdef _WIN32
    auto wide = StringConvertor::StringToWString(path);
    constexpr size_t MAX_WINDOWS_PATH = 32768;
    constexpr size_t DRIVE_ROOT_LENGTH = 3;
    std::wstring full(MAX_WINDOWS_PATH, L'\0');
    DWORD size = wide ? GetFullPathNameW(wide->c_str(), static_cast<DWORD>(full.size()), full.data(), nullptr) : 0;
    if (size < DRIVE_ROOT_LENGTH || size >= full.size() || full[1] != L':' ||
        full[DRIVE_ROOT_LENGTH - 1] != L'\\') {
        return {};
    }
    const auto access = !create && size == DRIVE_ROOT_LENGTH ? SCAN_ACCESS : DIRECTORY_ACCESS;
    HANDLE handle = CreateFileW(full.substr(0, DRIVE_ROOT_LENGTH).c_str(), access, SHARE,
        nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        return {};
    }
    Directory root(handle, CloseHandle);
    auto relative = ToUtf8(full.data() + DRIVE_ROOT_LENGTH, static_cast<int>(size - DRIVE_ROOT_LENGTH));
    if (size > DRIVE_ROOT_LENGTH && relative.empty()) {
        return {};
    }
    std::replace(relative.begin(), relative.end(), '\\', '/');
    return Walk(root, relative, mode);
#else
    auto root = OwnDirectory(open(path.front() == '/' ? "/" : ".", DIRECTORY_FLAGS));
    return Walk(root, path, mode);
#endif
}

bool CollectSources(const Directory& root, std::vector<std::string>& files)
{
    std::set<Identity> visited;
    // Paths are relative to the held root. Each nonempty directory prefix ends in a slash.
    std::vector<std::string> pending {""};
    size_t remaining = MAX_ENTRIES;
    std::string path;
    size_t depth = 0;
    std::string scanError = "Cannot read source directory: ";
    std::string entryError;
    auto collect = [&remaining, &depth, &scanError, &pending, &path, &files](
        const std::string& name, Entry type) {
        if (name == "." || name == "..") {
            return true;
        }
        if (remaining == 0 || (type == Entry::DIRECTORY && depth >= MAX_DEPTH)) {
            scanError = "Directory traversal limit exceeded. Source directory: ";
            return false;
        }
        --remaining;
        if (type == Entry::DIRECTORY) {
            pending.emplace_back(path + name + "/");
        } else if (type == Entry::SKIP) {
            Warningln("Skipping linked or non-regular entry: " + path + name);
        } else if (HasEnding(name, ".cj")) {
            files.emplace_back(path + name);
        }
        return true;
    };
    while (!pending.empty()) {
        path = std::move(pending.back());
        pending.pop_back();
        auto dir = OpenUnvisitedDirectory(root, path, visited);
        if (!dir) {
            return false;
        }
        depth = static_cast<size_t>(std::count(path.begin(), path.end(), '/'));
        if (!Enumerate(dir, collect, entryError)) {
            if (entryError.empty()) {
                Errorln(scanError + (path.empty() ? "." : path));
            } else {
                Errorln("Cannot query directory entry: ", path, entryError);
            }
            return false;
        }
    }
    std::sort(files.begin(), files.end());
    return true;
}

FileStream OpenDirectoryFile(const Directory& root, const std::string& relative, FileAccess access)
{
    const auto slash = relative.rfind('/');
    const auto start = slash == std::string::npos ? 0 : slash + 1;
    const bool output = access == FileAccess::OUTPUT;
    const auto dirMode = output ? DirectoryMode::OUTPUT : DirectoryMode::TRAVERSE;
    auto dir = OpenPrefix(root, relative.substr(0, start), dirMode);
    const auto [flags, mode] = output ? std::pair{O_WRONLY | O_CREAT, "wb"} :
        (access == FileAccess::READ ? std::pair{O_RDONLY, "rb"} : std::pair{O_RDWR, "r+b"});
    const int fd = dir ? OpenRegular(dir, relative.substr(start), flags) : -1;
    if (fd < 0) {
        return {nullptr, &std::fclose};
    }
#ifdef _WIN32
    auto* file = _fdopen(fd, mode);
    if (!file) {
        _close(fd);
    }
#else
    auto* file = fdopen(fd, mode);
    if (!file) {
        close(fd);
    }
#endif
    return {file, &std::fclose};
}
} // namespace Cangjie::Format

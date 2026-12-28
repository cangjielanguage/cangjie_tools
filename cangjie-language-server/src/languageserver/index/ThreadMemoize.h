// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#ifndef LSPSERVER_INDEX_THREAD_MEMOIZE_H
#define LSPSERVER_INDEX_THREAD_MEMOIZE_H

#include <map>
#include <memory>
#include <mutex>
#include <utility>

namespace ark {
namespace lsp {
bool ShutdownRequested();

/**
 * Checks whether notifyShutdown() or requestShutdown() was called.
 * This function is threadsafe and signal-safe.
 */
bool ShutdownPending();

/**
 * Variation of Memoize which maintains a set of thread local caches.
 */
template <typename container> class ThreadMemoize {
public:
    template <typename F> container &Get(F &&compute)
    {
        std::lock_guard<std::mutex> lock(threadsMu);
        auto it = threadsCache.find(ThreadKey());
        if (it != threadsCache.end()) {
            return it->second;
        }
        // A live thread can still be using its reference outside this lock.
        for (auto entry = threadsCache.begin(); entry != threadsCache.end();) {
            if (entry->first.expired()) {
                entry = threadsCache.erase(entry);
            } else {
                ++entry;
            }
        }
        return threadsCache.try_emplace(ThreadKey(), std::forward<F>(compute)()).first->second;
    }

    void EraseThreadCache()
    {
        std::lock_guard<std::mutex> lock(threadsMu);
        threadsCache.erase(ThreadKey());
    }

private:
    struct ThreadToken {};
    using Key = std::weak_ptr<ThreadToken>;

    static Key ThreadKey()
    {
        // Thread IDs can be recycled after exit. Use a distinct owner per thread.
        static thread_local const auto token = std::make_shared<ThreadToken>();
        return token;
    }

    std::mutex threadsMu;
    std::map<Key, container, std::owner_less<Key>> threadsCache;
};

} // namespace lsp
} // namespace ark
#endif // LSPSERVER_INDEX_THREAD_MEMOIZE_H

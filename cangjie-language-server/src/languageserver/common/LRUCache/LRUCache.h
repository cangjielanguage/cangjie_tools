// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#ifndef LSPSERVER_LRUCACHE_H
#define LSPSERVER_LRUCACHE_H

#include <list>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <unordered_map>
#include <vector>
#include "../../LSPCompilerInstance.h"
#ifdef __linux__
#include <malloc.h>
#endif
#if __APPLE__
#include <malloc/malloc.h>
#endif

namespace ark {
using namespace Cangjie;
using CacheListIter = std::list<std::pair<std::string, std::shared_ptr<LSPCompilerInstance>>>::iterator;

class LRUCache {
public:
    explicit LRUCache(size_t capacity) : size(capacity) {};

    ~LRUCache() = default;

    bool HasCache(const std::string &key)
    {
        std::shared_lock<std::shared_mutex> lock(mtx);
        return lruHashMap.find(key) != lruHashMap.end();
    }

    std::vector<std::string> GetMpKey()
    {
        std::shared_lock<std::shared_mutex> lock(mtx);
        std::vector<std::string> mapKey = {};
        for (const auto &item : lruHashMap) {
            mapKey.push_back(item.first);
        }
        return mapKey;
    }

    using Instance = std::shared_ptr<Cangjie::LSPCompilerInstance>;

    void EraseCache(const std::string &key)
    {
        Instance retired;
        std::unique_lock<std::shared_mutex> lock(mtx);
        auto it = lruHashMap.find(key);
        if (it == lruHashMap.end()) { return; }
        retired = std::move(it->second->second);
        lruList.erase(it->second);
        lruHashMap.erase(it);
    }

    Instance Get(const std::string &key)
    {
        std::unique_lock<std::shared_mutex> lock(mtx);
        auto it = lruHashMap.find(key);
        if (it == lruHashMap.end()) { return {}; }
        lruList.splice(lruList.begin(), lruList, it->second);
        return it->second->second;
    }

    std::string Set(const std::string &key, std::unique_ptr<Cangjie::LSPCompilerInstance> &value)
    {
        return Set(key, Instance(std::move(value)));
    }

    std::string Set(const std::string &key, Instance value)
    {
        if (!value) { return {}; }
        // Release the last reference after unlocking, even on replacement.
        Instance retired;
        std::unique_lock<std::shared_mutex> lock(mtx);
        auto it = lruHashMap.find(key);
        if (it != lruHashMap.end()) {
            it->second->second.swap(value);
            lruList.splice(lruList.begin(), lruList, it->second);
            return {};
        }
        if (size == 0) { return key; }
        std::string evicted;
        if (lruList.size() >= size) {
            evicted = lruList.back().first;
            retired = std::move(lruList.back().second);
            lruHashMap.erase(evicted);
            lruList.pop_back();
        }
        lruList.emplace_front(key, std::move(value));
        lruHashMap[key] = lruList.begin();
        return evicted;
    }

    bool SetIfExists(const std::string &key, std::unique_ptr<Cangjie::LSPCompilerInstance> &value)
    {
        Instance retired;
        std::unique_lock<std::shared_mutex> lock(mtx);
        auto it = lruHashMap.find(key);
        if (!value || it == lruHashMap.end()) { return false; }
        retired = std::move(it->second->second);
        it->second->second = std::move(value);
        lruList.splice(lruList.begin(), lruList, it->second);
        return true;
    }

    void SetForFullCompiler(const std::string &key, std::unique_ptr<Cangjie::LSPCompilerInstance> &value)
    {
        Instance instance(std::move(value));
        std::unique_lock<std::shared_mutex> lock(mtx);
        if (instance && lruHashMap.size() < size && !lruHashMap.count(key)) {
            lruList.emplace_front(key, std::move(instance));
            lruHashMap[key] = lruList.begin();
        }
    }

private:
    size_t size;
    std::unordered_map<std::string, CacheListIter> lruHashMap{};
    std::list<std::pair<std::string, Instance>> lruList{};
    std::shared_mutex mtx;
};
} // namespace ark

#endif // LSPSERVER_LRUCACHE_H

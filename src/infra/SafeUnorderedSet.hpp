#pragma once
#include <cstdint>
#include <unordered_set>
#include "spinlock.hpp"

template<typename K, bool flag = true>
class SafeUnorderedSet : public std::conditional_t<flag, SpinLock, EmptyLock> {
private:
    std::unordered_set<K> s;

public:
    // 查找是否存在
    bool contains(const K& key) {
        if constexpr (flag) {
            std::lock_guard<SpinLock> guard(*this);
        }
        return s.count(key);
    }

    // 插入
    void insert(const K& key) {
        if constexpr (flag) {
            std::lock_guard<SpinLock> guard(*this);
        }
        s.insert(key);
    }

    // 删除
    void erase(const K& key) {
        if constexpr (flag) {
            std::lock_guard<SpinLock> guard(*this);
        }
        s.erase(key);
    }

    // 数量
    std::size_t size() {
        if constexpr (flag) {
            std::lock_guard<SpinLock> guard(*this);
        }
        return s.size();
    }

    // 是否为空
    bool empty() {
        if constexpr (flag) {
            std::lock_guard<SpinLock> guard(*this);
        }
        return s.empty();
    }

    // 清空
    void clear() {
        if constexpr (flag) {
            std::lock_guard<SpinLock> guard(*this);
        }
        s.clear();
    }

    template<typename Func>
    void for_each(Func&& func) {
        if constexpr (flag) {
            std::lock_guard<SpinLock> guard(*this);
        }
        for (const auto& val : s) {
            func(val);
        }
    }
};

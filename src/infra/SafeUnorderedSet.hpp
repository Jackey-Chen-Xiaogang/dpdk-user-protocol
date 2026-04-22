#pragma once
#include <cstdint>
#include <unordered_set>
#include "spinlock.hpp"

struct EmptyLock;

template<typename K, bool flag>
class SafeUnorderedSet : public std::conditional_t<flag, SpinLock, EmptyLock> {
private:
    std::unordered_set<K> s;
    using LockType = std::conditional_t<flag, SpinLock, EmptyLock>;
public:
    // 查找是否存在
    bool contains(const K& key) {
        std::lock_guard<LockType> guard(*this);
        return s.count(key);
    }

    // 插入
    void insert(const K& key) {
        std::lock_guard<LockType> guard(*this);
        s.insert(key);
    }

    // 删除
    void erase(const K& key) {
        std::lock_guard<LockType> guard(*this);
        s.erase(key);
    }

    // 数量
    std::size_t size() {
        std::lock_guard<LockType> guard(*this);
        return s.size();
    }

    // 是否为空
    bool empty() {
         std::lock_guard<LockType> guard(*this);
        return s.empty();
    }

    // 清空
    void clear() {
        std::lock_guard<LockType> guard(*this);
        s.clear();
    }

    template<typename Func>
    void for_each(Func&& func) {
        std::lock_guard<LockType> guard(*this);
        for (const auto& val : s) {
            func(val);
        }
    }
    K take_one() {
        std::lock_guard<LockType> guard(*this);

        auto it = s.begin();
        K val = *it;
        return val;
    }
};

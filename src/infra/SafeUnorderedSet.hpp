#pragma once
#include <cstdint>
#include <unordered_set>
#include <folly/container/F14Set.h>
#include "spinlock.hpp"

template<typename K>
class SafeUnorderedSet{
private:
    folly::F14FastSet<K> s;
public:
    // 查找是否存在
    bool contains(const K& key) {
        return s.count(key);
    }

    // 插入
    void insert(const K& key) {
        s.insert(key);
    }

    // 删除
    void erase(const K& key) {
        s.erase(key);
    }

    // 数量
    std::size_t size() {
        return s.size();
    }

    // 是否为空
    bool empty() {
        return s.empty();
    }

    // 清空
    void clear() {
        s.clear();
    }

    template<typename Func>
    void for_each(Func&& func) {
        for (const auto& val : s) {
            func(val);
        }
    }
    K take_one() {
        auto it = s.begin();
        K val = *it;
        return val;
    }
};

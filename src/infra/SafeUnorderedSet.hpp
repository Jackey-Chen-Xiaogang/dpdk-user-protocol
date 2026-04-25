#pragma once
#include <cstdint>
#include <stdexcept>
#include <folly/concurrency/ConcurrentHashMap.h>

template<typename K>
class SafeUnorderedSet {
private:
    folly::ConcurrentHashMap<K, bool> s;

public:
    // 必须提供构造函数，并在初始化列表中初始化 s
    // 默认给一个容量，例如 1024
    SafeUnorderedSet(size_t capacity = 1024) : s(capacity) {}

    // 查找是否存在
    bool contains(const K& key) const {
        auto it = s.find(key);
        return it != s.end();
    }

    // 插入
    void insert(const K& key) {
        // AtomicHashMap 的插入是线程安全的
        s.insert(key, 0);
    }

    // 删除：AtomicHashMap 不支持删除操作
    void erase(const K& key) {
        s.erase(key);
    }

    // 数量
    std::size_t size() const {
        return s.size();
    }

    // 是否为空
    bool empty() const {
        return s.size() == 0;
    }

    // 清空：AtomicHashMap 不支持清空
    void clear() {
        // 接口保留
    }

    template<typename Func>
    void for_each(Func&& func) {
        // AtomicHashMap 的迭代器在并发下是安全的（弱一致性）
        for (auto& pair : s) {
            func(pair.first);
        }
    }

    // 随便访问一个存在的元素，不移除
    // 这里返回 K 的副本，需确保 K 是可拷贝的
    K take_one() const {
        auto it = s.begin();
        if (it == s.end()) {
            return {};
        }
        return it->first;
    }
};
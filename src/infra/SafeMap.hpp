#pragma once
#include <folly/concurrency/ConcurrentHashMap.h>
#include <memory>

template<typename K, typename V>
class SafeMap {
private:
    // 注意：AtomicHashMap 的 Value 类型应该是 V，而不是你写的 uint8_t
    folly::ConcurrentHashMap<K, V> m;

public:
    // 必须在初始化列表中初始化 m
    // AtomicHashMap 必须知道最大容量 (numCells)
    SafeMap() : m() {}

    V get(const K& key) {
        auto it = m.find(key);
        // 如果 V 是指针类型，返回 nullptr；否则建议返回 std::optional<V> 或抛异常
        return (it == m.end()) ? V{} : it->second;
    }



    void insert(const K& key, const V& value) {
        // AtomicHashMap 使用 insert 而非 operator[]
        m.insert(key, value);
    }

    std::size_t count(const K& key) const {
        auto it = m.find(key);
        return (it == m.end()) ? 0 : 1;
    }

     void erase(K k) {
        m.erase(k);
     }

    std::size_t size() const {
        return m.size();
    }
};
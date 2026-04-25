#pragma once
#include <cstdint>
#include <unordered_map>
#include <mutex>
#include <folly/container/F14Map.h>
#include "spinlock.hpp"

template<typename K, typename V>
class SafeMap{
private:
    folly::F14FastMap<K, V> m;
public:
    V get(const K& key) {
        auto it = m.find(key);
        return (it == m.end()) ? nullptr : it->second;
    }

    void insert(const K& key, const V& value) {
        m[key] = value;
    }

    std::size_t count(const K& key){
        return m.count(key);
    }

    V& operator[](const K& key) {
        return m[key];
    }

    void erase(K k){
        m.erase(k);
        return;
    }

    std::size_t size(){
        return m.size();
    }
};

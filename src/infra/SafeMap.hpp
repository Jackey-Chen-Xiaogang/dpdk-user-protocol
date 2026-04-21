#pragma once
#include <cstdint>
#include <unordered_map>
#include <mutex>
#include "spinlock.hpp"

struct EmptyLock {};

template<typename K, typename V, bool flag = true>
class SafeMap : public std::conditional_t<flag, SpinLock, EmptyLock>{
private:
    std::unordered_map<K, V> m;
public:

    V get(const K& key) {
        if constexpr (flag) {
            std::lock_guard<SpinLock> guard(*this);
        }

        auto it = m.find(key);
        return (it == m.end()) ? nullptr : it->second;
    }

    void insert(const K& key, const V& value) {
        if constexpr (flag) {
            std::lock_guard<SpinLock> guard(*this);
        }
        m[key] = value;
    }

    std::size_t count(const K& key){
        if constexpr (flag) {
            std::lock_guard<SpinLock> guard(*this);
        }
        return m.count(key);
    }

    V& operator[](const K& key) {
        if constexpr (flag) {
            std::lock_guard<SpinLock> guard(*this);
        }
        return m[key];
    }

    void erase(K k){
        if constexpr (flag) {
            std::lock_guard<SpinLock> guard(*this);
        }
        m.erase(k);
        return;
    }

    std::size_t size(){
        if constexpr (flag) {
            std::lock_guard<SpinLock> guard(*this);
        }
        return m.size();
    }
};

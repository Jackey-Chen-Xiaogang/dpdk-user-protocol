#pragma once
#include <cstdint>
#include <unordered_map>
#include <mutex>
#include "spinlock.hpp"

struct EmptyLock {
    void lock() {}
    void unlock() {}
};

template<typename K, typename V, bool flag = true>
class SafeMap : public std::conditional_t<flag, SpinLock, EmptyLock>{
private:
    std::unordered_map<K, V> m;
public:
    using LockType = std::conditional_t<flag, SpinLock, EmptyLock>;
    V get(const K& key) {
        std::lock_guard<LockType> guard(*this);

        auto it = m.find(key);
        return (it == m.end()) ? nullptr : it->second;
    }

    void insert(const K& key, const V& value) {
        std::lock_guard<LockType> guard(*this);
        m[key] = value;
    }

    std::size_t count(const K& key){
        std::lock_guard<LockType> guard(*this);
        return m.count(key);
    }

    V& operator[](const K& key) {
        std::lock_guard<LockType> guard(*this);
        return m[key];
    }

    void erase(K k){
        std::lock_guard<LockType> guard(*this);
        m.erase(k);
        return;
    }

    std::size_t size(){
        std::lock_guard<LockType> guard(*this);
        return m.size();
    }
};

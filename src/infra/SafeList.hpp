#pragma once

#include <list>
#include <mutex>

template<typename T, bool flag>
class SafeList : public std::conditional_t<flag, SpinLock, EmptyLock> {
public:
    using List = std::list<T>;
    List l;

    void push_back(const T& val) {
        if constexpr (flag) {
            std::lock_guard<SpinLock> guard(*this);
        }
        l.push_back(val);
    }

    T pop_front() {
        if constexpr (flag) {
            std::lock_guard<SpinLock> guard(*this);
        }
        auto res = std::move(l.front());
        l.pop_front();
        return res;
    }

    void remove(const T& val) {
        if constexpr (flag) {
            std::lock_guard<SpinLock> guard(*this);
        }
        l.remove(val);
    }

    bool empty() const {
        if constexpr (flag) {
            std::lock_guard<SpinLock> guard(*this);
        }
        return l.empty();
    }

    void clear() {
        if constexpr (flag) {
            std::lock_guard<SpinLock> guard(*this);
        }
        l.clear();
    }

    T& front() {
        if constexpr (flag) {
            std::lock_guard<SpinLock> guard(*this);
        }
        return l.front();
    }

    template<typename F>
    void for_each(F&& f) {
        if constexpr (flag) {
            std::lock_guard<SpinLock> guard(*this);
        }
        for (auto& v : l) f(v);
    }

    int size(){
        if constexpr (flag) {
            std::lock_guard<SpinLock> guard(*this);
        }
        return l.size();
    }
};

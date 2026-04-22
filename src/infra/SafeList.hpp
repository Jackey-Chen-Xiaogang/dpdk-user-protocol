#pragma once

#include <list>
#include <mutex>

struct EmptyLock;

template<typename T, bool flag>
class SafeList : public std::conditional_t<flag, SpinLock, EmptyLock> {
public:
    using List = std::list<T>;
    List l;
    using LockType = std::conditional_t<flag, SpinLock, EmptyLock>;

    void push_back(const T& val) {
        std::lock_guard<LockType> guard(*this);
        l.push_back(val);
    }

    T pop_front() {
        std::lock_guard<LockType> guard(*this);
        auto res = std::move(l.front());
        l.pop_front();
        return res;
    }

    void remove(const T& val) {
        std::lock_guard<LockType> guard(*this);
        l.remove(val);
    }

    bool empty() const {
        std::lock_guard<LockType> guard(*this);
        return l.empty();
    }

    void clear() {
        std::lock_guard<LockType> guard(*this);
        l.clear();
    }

    T& front() {
        std::lock_guard<LockType> guard(*this);
        return l.front();
    }

    template<typename F>
    void for_each(F&& f) {
        std::lock_guard<LockType> guard(*this);
        for (auto& v : l) f(v);
    }

    int size(){
        std::lock_guard<LockType> guard(*this);
        return l.size();
    }

};

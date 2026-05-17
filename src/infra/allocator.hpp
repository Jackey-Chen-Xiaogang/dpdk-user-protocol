#pragma once

#include <rte_malloc.h>
#include <cstddef>
#include <new>
#include <type_traits>

template <typename T>
struct DpdkAllocator {
    using value_type = T;

    DpdkAllocator() = default;
    template <typename U>
    constexpr DpdkAllocator(const DpdkAllocator<U>&) noexcept {}

    // 分配内存：n 个 T 对象
    T* allocate(std::size_t n) {
        if (n > static_cast<std::size_t>(-1) / sizeof(T))
            throw std::bad_alloc();
        void* p = rte_malloc("dpdk_string", n * sizeof(T), 0);
        if (!p) throw std::bad_alloc();
        return static_cast<T*>(p);
    }

    // 释放内存
    void deallocate(T* p, std::size_t) noexcept {
        rte_free(p);
    }

    // 以下为 C++ 分配器要求的类型别名和比较操作
    template <typename U>
    struct rebind {
        using other = DpdkAllocator<U>;
    };

    using propagate_on_container_move_assignment = std::true_type;
    using is_always_equal = std::true_type;
};

// 比较运算符（所有 DpdkAllocator 实例都等价）
template <typename T, typename U>
bool operator==(const DpdkAllocator<T>&, const DpdkAllocator<U>&) { return true; }
template <typename T, typename U>
bool operator!=(const DpdkAllocator<T>&, const DpdkAllocator<U>&) { return false; }

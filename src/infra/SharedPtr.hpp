// dpdk_shared_ptr.hpp
#pragma once
#include <rte_malloc.h>
#include <rte_atomic.h>
#include <utility>
#include <type_traits>

struct ControlBlock {
    rte_atomic32_t refcnt;

    ControlBlock() {
        rte_atomic32_set(&refcnt, 1);
    }

    void add_ref() {
        rte_atomic32_inc(&refcnt);
    }

    bool remove_ref() {
        return rte_atomic32_dec_and_test(&refcnt);
    }

    static void* operator new(std::size_t size) {
        void* p = rte_malloc("shared_ctrl", size, 0);
        if (!p) assert(!"rte_malloc failed in shared ptr");
        return p;
    }

    static void operator delete(void* p) noexcept {
        if (p) rte_free(p);
    }
};

template <typename T>
class SharedPtr {
public:
    SharedPtr() noexcept : ptr_(nullptr), ctrl_(nullptr) {}

    explicit SharedPtr(T* p) : ptr_(p), ctrl_(nullptr) {
        if (p) {
            ctrl_ = new ControlBlock();  // 使用重载的 operator new
        }
    }

    SharedPtr(const SharedPtr& other) noexcept
        : ptr_(other.ptr_), ctrl_(other.ctrl_) {
        if (ctrl_) ctrl_->add_ref();
    }

    SharedPtr(SharedPtr&& other) noexcept
        : ptr_(other.ptr_), ctrl_(other.ctrl_) {
        other.ptr_ = nullptr;
        other.ctrl_ = nullptr;
    }

    ~SharedPtr() { release(); }

    SharedPtr& operator=(const SharedPtr& other) noexcept {
        if (this != &other) {
            release();
            ptr_ = other.ptr_;
            ctrl_ = other.ctrl_;
            if (ctrl_) ctrl_->add_ref();
        }
        return *this;
    }

    SharedPtr& operator=(SharedPtr&& other) noexcept {
        if (this != &other) {
            release();
            ptr_ = other.ptr_;
            ctrl_ = other.ctrl_;
            other.ptr_ = nullptr;
            other.ctrl_ = nullptr;
        }
        return *this;
    }
    SharedPtr& operator=(std::nullptr_t) noexcept {
        reset();
        return *this;
    }

    void reset() noexcept {
        release();
        ptr_ = nullptr;
        ctrl_ = nullptr;
    }

    void reset(T* p) {
        release();
        ptr_ = p;
        if (p) {
            ctrl_ = new ControlBlock();
        } else {
            ctrl_ = nullptr;
        }
    }

    T* get() const noexcept { return ptr_; }
    template <typename U = T, typename = std::enable_if_t<!std::is_void_v<U>>>
    U& operator*() const noexcept {
        return *ptr_;
    }
    template <typename U = T, typename = std::enable_if_t<!std::is_void_v<U>>>
    U* operator->() const noexcept {
        return ptr_;
    }
    explicit operator bool() const noexcept { return ptr_ != nullptr; }

    unsigned use_count() const noexcept {
        if (ctrl_) return rte_atomic32_read(&ctrl_->refcnt);
        return 0;
    }

    void swap(SharedPtr& other) noexcept {
        std::swap(ptr_, other.ptr_);
        std::swap(ctrl_, other.ctrl_);
    }

private:
    T* ptr_;
    ControlBlock* ctrl_;

    void release() {
        if (ctrl_ && ctrl_->remove_ref()) {
            if (ptr_) {
                rte_free(ptr_); 
            }
            delete ctrl_;
        }
        ptr_ = nullptr;
        ctrl_ = nullptr;
    }
};

template <typename T, typename... Args>
SharedPtr<T> dpdk_make_shared(Args&&... args) {
    void* mem = rte_malloc("shared_obj", sizeof(T), 0);
    if (!mem) throw std::bad_alloc();
    T* obj = new (mem) T(std::forward<Args>(args)...);
    return SharedPtr<T>(obj);
}
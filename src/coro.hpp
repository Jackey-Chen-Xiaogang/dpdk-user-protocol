#pragma once
#include <optional>
#include <coroutine>
#include "fd.hpp"
#include "./infra/SafeMap.hpp"
#include "./infra/SafeList.hpp"
#include "./infra/SafeUnorderedSet.hpp"
#include "posix/socket.hpp"
#include <coroutine>
#include "interface.hpp"
#include "posix/sch.hpp"

template<typename T>
class Task{
public:
    struct promise_type{
        std::optional<T> value;
        std::coroutine_handle<> continuation;

        Task get_return_object() {
            return Task{std::coroutine_handle<promise_type>::from_promise(*this)};
        }
        void return_value(T v) { value = std::move(v); }

        std::suspend_never initial_suspend() noexcept {return{};}
        struct FinalAwaiter{
            bool await_ready() noexcept {return false;}
            void await_resume() noexcept {}
            std::coroutine_handle<> await_suspend(std::coroutine_handle<promise_type> h) noexcept {
                if (h.promise().continuation) return {continuation};
                return std::noop_coroutine();
            }
        };
        FinalAwaiter final_suspend() noexcept {
            return {};
        }
        void unhandled_exception() {}
    };
    std::coroutine_handle<promise_type> handle;

    explicit Task(std::coroutine_handle<promise_type> h) : handle(h){}
    Task(Task&&) = default;
    Task(const Task&) = delete;
    ~Task() {
        if (handle && handle.done()){
            handle.destroy();
        }
    }
    bool await_ready() const noexcept {
        return handle.done();
    }
    T await_resume(){
        return *handle.promise().value;
    }
    void await_suspend(std::coroutine_handle<> h){
        handle.promise().continuation = h;
    }
};


template <>
struct Task<void> {
    struct promise_type {
        std::coroutine_handle<> continuation;

        Task get_return_object() {
            return Task{std::coroutine_handle<promise_type>::from_promise(*this)};
        }
        std::suspend_never initial_suspend() noexcept { return {}; }
        struct FinalAwaiter {
            bool await_ready() noexcept { return false; }
            void await_resume() noexcept {}
            std::coroutine_handle<> await_suspend(
                    std::coroutine_handle<promise_type> h) noexcept {
                if (h.promise().continuation) return h.promise().continuation;
                return std::noop_coroutine();
            }
        };
        FinalAwaiter final_suspend() noexcept { return {}; }
        void return_void() {}
    };
    using handle_type = std::coroutine_handle<promise_type>;
    handle_type handle;
    explicit Task(handle_type h) : handle(h) {}
    Task(Task&&) = default;
    Task(const Task&) = delete;
    ~Task() { if (handle && handle.done()) handle.destroy(); }
    bool await_ready() const noexcept { return handle.done(); }
    void await_resume() {}
    void await_suspend(std::coroutine_handle<> c) noexcept {
        handle.promise().continuation = c;
    }
};

struct IoAwaitable{
    CoroScheduler& sch;
    int fd;
    bool await_ready() const noexcept { return false; }
    void await_resume() const noexcept {}
    void await_suspend(std::coroutine_handle<> h) const noexcept {
        sch.watch(fd, h);
    }
};

inline IoAwaitable wait_ready(CoroScheduler& sch, int fd){
    return {sch, fd};
}

Task<std::optional<std::string>>
async_recv(CoroScheduler& sch, int fd, int len){
    std::shared_ptr<void> ptr = FileDescriptor::get_instance().get_info(fd);
    TcpSocket* socket = (TcpSocket*)ptr.get();
    std::string res;
    res.reserve(len);
    while (res.size() < len){
        if (socket->status == Fd::READY){
            std::string str = Api::recv(fd, len - res.size());
            res += str;
        }else {
            co_await wait_ready(sch, fd);
        }
    }
    
    co_return res;
}

Task<std::optional<int>>
async_accept(CoroScheduler& sch, int listen_fd);

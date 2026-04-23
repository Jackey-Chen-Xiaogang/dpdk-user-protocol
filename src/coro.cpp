#include "coro.hpp"
#include "./protocol/tcp.hpp"

Task<std::optional<int>>
async_accept(CoroScheduler& sch, int listen_fd){
    std::shared_ptr<void> ptr = FileDescriptor::get_instance().get_info(listen_fd);
    TcpSocket* socket = (TcpSocket*)ptr.get();
    if (socket->status == Fd::READY){
        co_return Api::accept(listen_fd);
    }
    co_await wait_ready(sch, listen_fd);

    co_return Api::accept(listen_fd);
}

Task<std::optional<std::string>>
async_recv(CoroScheduler& sch, int fd, uint32_t len){
    std::shared_ptr<void> ptr = FileDescriptor::get_instance().get_info(fd);
    TcpSocket* socket = (TcpSocket*)ptr.get();
    std::string res;
    res.reserve(len);
    while ((uint32_t)res.size() == 0){
        if (socket->status == Fd::READY){
            std::string str = Api::recv(fd, len - (uint32_t)res.size());
            res += str;
        }else {
            co_await wait_ready(sch, fd);
        }
    }
    co_return res;
}


Task<void>
echo_loop(CoroScheduler& sch, int fd){
    while (1){
        std::string res = (co_await async_recv(sch, fd, 1000)).value_or(std::string{});
        if (res.empty()){
            break;
        }
        std::cout << res;
        Api::send(fd, res);
    }
    co_return;
}

Task<void>
accept_loop(CoroScheduler& sch, int listen_fd){
    while(1){
        int fd = (co_await async_accept(sch, listen_fd)).value_or(-1);
        if (fd == -1){
            break;
        }
        echo_loop(sch, fd);
    }
    co_return;
}


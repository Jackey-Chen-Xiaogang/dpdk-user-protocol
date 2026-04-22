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
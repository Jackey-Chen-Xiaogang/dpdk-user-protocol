#include "epoll.hpp"
#include "../protocol/tcp.hpp"
#include "fd.hpp"

void Epoll::add(int fd){
    TCP::get_callback_map().insert(fd, epfd);
    callback(fd);
    return;
}

void Epoll::callback(int fd){
    std::shared_ptr<void> ptr = FileDescriptor::get_instance().get_info(fd);
    TcpSocket* socket = (TcpSocket*)ptr.get();
    if (socket->status != Fd::UNREADY){
        readyset.insert(fd);
    }
}

int Epoll::wait(int arr[], int len){
    uint32_t n = 0;
    while (1){
        n = readyset.count();
        n = std::min((int)len, (int)n);
        if (n == 0u){
            continue;
        }
        readyset.out(arr, n);
        break;
    }
    return (int)n;
}
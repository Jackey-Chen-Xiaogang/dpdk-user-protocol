#pragma once
#include "../infra/SafeMap.hpp"
#include "../infra/SafeUnorderedSet.hpp"
#include <optional>
#include "fd.hpp"

class Epoll{
public:
    SafeUnorderedSet<int> readyset;
    int epfd;
    Epoll(){}
    static std::shared_ptr<Epoll> create_epoll(){
        int epfd = FileDescriptor::get_instance().get_fd();
        Epoll* epoll = new Epoll();
        epoll->epfd = epfd;
        FileDescriptor::get_instance().insert(epfd, epoll);
        return std::shared_ptr<Epoll>(epoll);
    }
    void add(int fd);
    void callback(int fd);
    int wait(int arr[], int len);
};

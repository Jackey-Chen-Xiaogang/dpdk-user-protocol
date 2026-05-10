#pragma once
#include "../infra/SafeMap.hpp"
#include "../infra/SafeUnorderedSet.hpp"
#include <optional>
#include "fd.hpp"
#include <unordered_map>
#include <sys/epoll.h>

class Epoll{
public:
    SafeUnorderedSet<int> readyset;
    std::unordered_map<int, struct epoll_event> ev;
    int epfd;
    Epoll(){}
    static std::shared_ptr<Epoll> create_epoll(){
        int epfd = FileDescriptor::get_instance().get_fd();
        Epoll* epoll = (Epoll*)rte_malloc("EPOLL", sizeof(Epoll), 0);
        new (epoll) Epoll();
        epoll->epfd = epfd;
        FileDescriptor::get_instance().insert(epfd, epoll);
        std::shared_ptr<void> ptr = FileDescriptor::get_instance().get_info(epfd);
        return std::static_pointer_cast<Epoll>(ptr);;//这里要返回filedescriptor里面的引用否则会少一次fd的引用导致释放
    }
    static std::shared_ptr<Epoll> create_epoll(int fd){
        if (FileDescriptor::get_instance().get_fd(fd)){
            assert(!"epfd hasnt be mapped");
        }
        Epoll* epoll = (Epoll*)rte_malloc("EPOLL", sizeof(Epoll), 0);
        new (epoll) Epoll();
        epoll->epfd = fd;
        FileDescriptor::get_instance().insert(fd, epoll);
        std::shared_ptr<void> ptr = FileDescriptor::get_instance().get_info(fd);
        return std::static_pointer_cast<Epoll>(ptr);;//这里要返回filedescriptor里面的引用否则会少一次fd的引用导致释放
    }
    void add(int fd);
    void callback(int fd);
    int wait(int arr[], int len);
};

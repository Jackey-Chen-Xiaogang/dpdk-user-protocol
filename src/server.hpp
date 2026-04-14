#pragma once
#include "utils.hpp"
#include "interface.hpp"

int echo(void* arg){
    std::cout << "Echo lunch\n";
    int fd = Api::socket("192.168.56.101", 2000, "192.168.56.1", 8888, IPPROTO_UDP);
    while (!Utils::EchoLoop.get_token().stop_requested()){
        struct rte_mbuf* m = Api::recvfrom(fd);
        Api::sendto(m);
    }
    std::cout << "echo quit\n";
    Utils::UDPLoop.request_stop();
    return 0;
}

int tcp_accept(void* arg){
    std::cout << "tcp accept launch\n";
    int fd = Api::socket("192.168.56.101", 2000);
    Api::listen(fd);
    int new_fd = Api::accept(fd);
    char* msg = Api::recv(new_fd);
    Api::send(new_fd, {"hello from dpdk server"});
    Api::close(new_fd);
    sleep(5);
    std::cout << "tcp accept quit";
    Utils::UDPLoop.request_stop();
    return 0;
}

int tcp_server(void* arg){
    std::cout << "tcp accept launch\n";
    int fd = Api::socket("192.168.56.101", 2000);
    Api::listen(fd);
    int new_fd = Api::accept(fd);
    char* msg = Api::recv(new_fd);
    Api::send(new_fd, {"hello from dpdk server"});
    Api::send(new_fd, {"hello from dpdk server"});
    Api::send(new_fd, {"hello from dpdk server"});
    Api::send(new_fd, {"hello from dpdk server"});

    Api::close(new_fd);
    return 0;
}
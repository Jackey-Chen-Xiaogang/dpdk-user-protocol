#pragma once
#include "utils.hpp"

int echo(void* arg){
    std::cout << "Echo lunch\n";
    int fd = Api::socket("192.168.56.101", 8888, IPPROTO_UDP);
    while (!Utils::EchoLoop.get_token().stop_requested()){
        struct rte_mbuf* m = Api::recvfrom(fd);
        Api::sendto(m);
    }
    std::cout << "echo quit\n";
    Utils::UDPLoop.request_stop();
    return 0;
}


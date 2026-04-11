#include "interface.hpp"
#include "protocol.hpp"

TcpSocket::TcpSocket(    
uint32_t srcip_,
uint16_t srcport_,
uint32_t tarip_,
uint16_t tarport_,
int protocol_):Socket(srcip_, srcport_, tarip_, tarport_, protocol_){
    rcvbuf = new(&rcvbuf_mem)Utils::RingBuffer("rcv buf");
    tcp_status = TCP::CLOSED;
}

void Api::listen(int fd){
    TcpSocket* socket = (TcpSocket*)get_host_info_from_fd(fd);
    if (socket->protocol != IPPROTO_TCP || socket->tcp_status != TCP::TcpStatus::CLOSED){
        std::cerr << "listen failed\n";
    }
    Utils::get_tcp_map()[{socket->srcip, socket->srcport, 0, 0}] = fd;
    TCP::get_connected_list().emplace(fd, "connected list");
    socket->tcp_status = TCP::TcpStatus::LISTEN;
}
int Api::accept(int fd){
    int n = 0;
    int* new_fd;
    do{ 
        n = TCP::get_connected_list()[fd].sc_dequeue((void**)&new_fd, 1, nullptr);
    }while(n == 0 && !Utils::UDPLoop.get_token().stop_requested());
    std::cout << "Client accepted\n";
    Utils::print_fd(*new_fd);
    n = *new_fd;
    rte_free(new_fd);
    return n;
} 
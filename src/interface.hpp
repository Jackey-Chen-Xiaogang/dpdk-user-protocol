#pragma once
#include <sys/socket.h>
#include <stdint.h>
#include <rte_eal.h>
#include <rte_mempool.h>
#include <rte_mbuf.h>
#include <rte_ethdev.h>
#include <stop_token>
#include <iostream>
#include <rte_malloc.h>
#include <new>
#include <memory>
#include <unordered_map>
#include <tuple>
#include "mempool.hpp"
#include "utils.hpp"

class Socket{
public:
    int fd;
    uint32_t srcip;
    uint16_t srcport;
    uint32_t tarip;
    uint16_t tarport;
    int protocol;
    std::byte rcvbuf_mem[sizeof(Utils::RingBuffer)];
    Utils::RingBuffer* rcvbuf;

    Socket(    
    uint32_t srcip_,
    uint16_t srcport_,
    uint32_t tarip_,
    uint16_t tarport_,
    int protocol_):srcip(srcip_) , srcport(srcport_), tarip(tarip_), tarport(tarport_), protocol(protocol_){
        rcvbuf = new(&rcvbuf_mem)Utils::RingBuffer("rcv buf");
    }
    Socket(){
        rcvbuf = new(&rcvbuf_mem)Utils::RingBuffer("rcv buf");
    }
    ~Socket(){
        printf("Socket destrot, fd:%d", fd);
        rcvbuf->~RingBuffer();
    }
    static Socket* get_socket(    
        uint32_t srcip,
        uint16_t srcport,
        uint32_t tarip,
        uint16_t tarport,
        int protocol){
        Socket* socket = (Socket*)rte_malloc("socket", sizeof(Socket), 0);
        return new(socket) Socket(srcip, srcport, tarip, tarport, protocol);
    }
    static Socket* get_socket(){
        Socket* socket = (Socket*)rte_malloc("socket", sizeof(Socket), 0);
        return new(socket) Socket();
    }
};

class TcpSocket : public Socket{
public:
    uint8_t tcp_status;

    uint32_t sent_seq;  
    uint32_t snd_nxt;  
    uint32_t recv_ack; 
    uint32_t rcv_nxt;
    uint16_t rx_win;   
    uint16_t peer_rx_win;
    uint16_t listen_fd;
    uint16_t packet_id;


    TcpSocket(    
    uint32_t srcip_,
    uint16_t srcport_,
    uint32_t tarip_,
    uint16_t tarport_,
    int protocol_);

    static TcpSocket* get_tcp_socket(uint32_t sip, uint16_t srcport, uint32_t tip, uint16_t tarport){
        TcpSocket* socket = (TcpSocket*)rte_malloc("socket", sizeof(Socket), 0);
        return new(socket) TcpSocket(sip, srcport, tip, tarport, IPPROTO_TCP);
    }
};


class FileDescriptor{
static constexpr int FdMax = 1024;
private:
    std::array<void*, FdMax> FdArray;
    std::array<bool, FdMax> BitMap;
public:
    FileDescriptor(){
        BitMap[0] = true;
    }

    int get_fd(){
        for (int i = 0; i < FdMax; ++i){
            if (BitMap[i] == false){
                BitMap[i] = true;
                return i;
            }
        }
        return -1;
    }
    void*& get_info(int fd){
        return FdArray[fd];
    }
    void erase(int fd){
        rte_free(FdArray[fd]);
        FdArray[fd] = nullptr;
        BitMap[fd] = false;
    }
    void insert(int fd, void* ptr){
        FdArray[fd] = ptr;
    }

    static FileDescriptor& get_instance(){
        static FileDescriptor FD;
        return FD;
    }
};

class Api{
private:
public:

    static void*& get_host_info_from_fd(int fd){
        return FileDescriptor::get_instance().get_info(fd);
    }

    static int socket(const char* srcip, int srcport, const char* tarip, int tarport, int protocol){
        uint32_t tip = Utils::ip_to_uint32(tarip);
        uint32_t sip = Utils::ip_to_uint32(srcip);
        int fd = FileDescriptor::get_instance().get_fd();

        if (protocol == IPPROTO_TCP){
            TcpSocket* socket = TcpSocket::get_tcp_socket(sip, srcport, tip, tarport);
            FileDescriptor::get_instance().insert(fd, (void*)socket);
            Utils::get_tcp_map()[{socket->srcip, socket->srcport, socket->tarip, socket->tarport}] = fd;
        }else if (protocol == IPPROTO_UDP){
            Socket* socket = Socket::get_socket(sip, srcport, tip, tarport, protocol);
            FileDescriptor::get_instance().insert(fd, (void*)socket);
            Utils::get_udp_map()[socket->srcport] = fd;
        }
        return fd;
    }

    static int socket(const char* srcip, int srcport){
        uint32_t sip = Utils::ip_to_uint32(srcip);
        TcpSocket* socket = TcpSocket::get_tcp_socket(sip, srcport, 0, 0);
        int fd = FileDescriptor::get_instance().get_fd();
        FileDescriptor::get_instance().insert(fd, (void*)socket);
        return fd;
    }

    static struct rte_mbuf* recvfrom(int sockfd){
        int n = 0;
        struct rte_mbuf* m;
        while (n == 0 && !Utils::EchoLoop.get_token().stop_requested()){
            n = ((Socket*)FileDescriptor::get_instance().get_info(sockfd))->rcvbuf->sc_dequeue((void**)&m, 1, nullptr);
        }
        return m;
    }

    static void sendto(struct rte_mbuf* mbuf){
        Utils::ProtocolToBurst->sp_enqueue((void**)&mbuf, 1, NULL);
    }

    static void close(int fd){
        Socket* socket = (Socket*)FileDescriptor::get_instance().get_info(fd);
        Utils::get_udp_map().erase(socket->srcport);
        Utils::get_tcp_map().erase({socket->srcip, socket->srcport, socket->tarip, socket->tarport});
        FileDescriptor::get_instance().erase(fd);
    }
    static void listen(int fd);

    static int accept(int fd);

    static char* recv(int fd);
    // static void send(struct rte_mbuf* mbuf){
    //     Utils::ProtocolToBurst->mp_enqueue((void**)&mbuf, 1, NULL);
    // }
    static int send(int fd, std::string str);
};

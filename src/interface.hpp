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
#include "processor.hpp"
#include "mempool.hpp"
#include "utils.hpp"

using IpAndPort = std::tuple<uint32_t, uint16_t>;
namespace std {
    template <>
    struct hash<IpAndPort> {
        size_t operator()(const IpAndPort& t) const {
            // 获取 tuple 中的元素
            auto [a, b] = t;
            
            // 组合它们的哈希值
            // 这是一种常见的哈希组合方法，你也可以用其他方式
            size_t hash_a = std::hash<uint32_t>{}(a);
            size_t hash_b = std::hash<uint16_t>{}(b);
            
            // 使用位运算混合两个哈希值
            return hash_a ^ (hash_b << 1);
        }
    };
}

class Socket{
public:
    int fd;
    uint32_t tarip;
    uint16_t tarport;
    int protocol;
    std::byte rcvbuf_mem[sizeof(Utils::RingBuffer)];
    Utils::RingBuffer* sndbuf;
    Utils::RingBuffer* rcvbuf;

    Socket(    
    uint32_t tarip_,
    uint16_t tarport_,
    int protocol_): tarip(tarip_), tarport(tarport_), protocol(protocol_){
        rcvbuf = new(&rcvbuf_mem)Utils::RingBuffer("rcv buf");
    }
    Socket(){
        rcvbuf = new(&rcvbuf_mem)Utils::RingBuffer("rcv buf");
    }
    ~Socket(){
        printf("Socket destrot, fd:%d", fd);
        sndbuf->~RingBuffer();
        rcvbuf->~RingBuffer();
    }
    static Socket* get_socket(    
        uint32_t tarip,
        uint16_t tarport,
        int protocol){
        Socket* socket = (Socket*)rte_malloc("socket", sizeof(Socket), 0);
        return new(socket) Socket(tarip, tarport, protocol);
    }
    static Socket* get_socket(){
        Socket* socket = (Socket*)rte_malloc("socket", sizeof(Socket), 0);
        return new(socket) Socket();
    }
};


class FileDescriptor{
static constexpr int FdMax = 1024;
private:
    std::array<Socket*, FdMax> FdArray;
    std::array<bool, FdMax> BitMap;
public:
    int get_fd(){
        for (int i = 0; i < FdMax; ++i){
            if (BitMap[i] == false){
                BitMap[i] = true;
                return i;
            }
        }
        return -1;
    }
    Socket* get_info(int fd){
        return FdArray[fd];
    }
    void erase(int fd){
        get_map().erase({FdArray[fd]->tarip, FdArray[fd]->tarport});
        FdArray[fd] = nullptr;
        BitMap[fd] = false;
    }
    void insert(int fd, Socket* ptr){
        FdArray[fd] = ptr;
        get_map()[{ptr->tarip, ptr->tarport}] = fd;
    }
    static FileDescriptor& get_instance(){
        static FileDescriptor FD;
        return FD;
    }
    static std::unordered_map<IpAndPort, int>& get_map(){
        static std::unordered_map<IpAndPort, int> m;
        return m;
    }
};

class Api{
private:
public:
    static Socket* get_host_info_from_fd(int fd){
        return FileDescriptor::get_instance().get_info(fd);
    }

    static int socket(const char* tarip, int tarport, int protocol){
        uint32_t tip = Utils::ip_to_uint32(tarip);
        int fd = FileDescriptor::get_instance().get_fd();
        Socket* socket = Socket::get_socket(tip, tarport, protocol);
        if (socket == NULL){
            return -1;
        }
        FileDescriptor::get_instance().insert(fd, socket);
        return fd;
    }

    static struct rte_mbuf* recvfrom(int sockfd){
        int n = 0;
        struct rte_mbuf* m;
        while (n == 0 && !Utils::EchoLoop.get_token().stop_requested()){
            n = FileDescriptor::get_instance().get_info(sockfd)->rcvbuf->sc_dequeue((void**)&m, 1, nullptr);
        }
        return m;
    }

    static void sendto(struct rte_mbuf* mbuf){
        Utils::ProtocolToBurst->sp_enqueue((void**)&mbuf, 1, NULL);
    }

    static void close(int fd){
        FileDescriptor::get_instance().erase(fd);
    }
};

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

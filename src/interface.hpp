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

class Option{
public:
enum tcp_option_kind {
    TCP_OPT_END       = 0,  // EOL     选项结束
    TCP_OPT_NOP       = 1,  // NOP     填充对齐
    TCP_OPT_MSS       = 2,  // MSS     最大分段大小
    TCP_OPT_WS        = 3,  // Window Scale 窗口缩放
    TCP_OPT_SACK_PERM = 4,  // SACK Permitted 协商SACK
    TCP_OPT_SACK      = 5,  // SACK    选择性确认
    TCP_OPT_TIMESTAMP = 8   // Timestamp 时间戳
};

    static uint32_t get_time() {
        auto now = std::chrono::steady_clock::now();
        auto duration = now.time_since_epoch();
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(duration);
        return static_cast<uint32_t>(ms.count());
    }

    Option():sack(false), mss(0),timestamp(false), windowscale(0){}

    bool sack;
    uint16_t mss;
    bool timestamp;
    uint8_t windowscale;

    bool add_option(char* op, int len); 

    bool add_timestamp(char* st);

    void encode_timestamp(char* st);
};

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

class TcpResendTimer:public Utils::Timer<>{
public:
    Utils::RingBuffer ring;
    struct rte_mbuf* head;

    void tcp_resend();

    void ack(uint32_t nums){
        if (head == nullptr){
            int n = ring.sc_dequeue((void**)&head, 1, nullptr);
            if (n == 0){
                return;
            }
        }
        struct rte_ether_hdr* ethdr = rte_pktmbuf_mtod(head, struct rte_ether_hdr*);
        struct rte_ipv4_hdr* iphdr = (struct rte_ipv4_hdr*)(ethdr + 1);
        struct rte_tcp_hdr* tcphdr = (struct rte_tcp_hdr*)(iphdr + 1);
        while (head && tcphdr->sent_seq < nums){
            rte_pktmbuf_free(head);
            head = nullptr;
            if (ring.sc_dequeue((void**)&head, 1, nullptr) <= 0){
                break;
            }
            struct rte_ether_hdr* ethdr = rte_pktmbuf_mtod(head, struct rte_ether_hdr*);
            struct rte_ipv4_hdr* iphdr = (struct rte_ipv4_hdr*)(ethdr + 1);
            struct rte_tcp_hdr* tcphdr = (struct rte_tcp_hdr*)(iphdr + 1);
        }
        uint64_t hz = rte_get_timer_hz();
        unsigned lcore_id = rte_lcore_id();
        while (rte_timer_reset(&timer, hz, PERIODICAL, lcore_id, dpdk_timer_cb, this) < 0);
    }

    void add(struct rte_mbuf* m){
        // std::cout << "add \n";
        rte_pktmbuf_refcnt_update(m, 1);
        int ret = ring.sp_enqueue((void**)&m, 1, nullptr);
        if (ret < 0){
            std::cerr << "tcp timer enqueue failed\n";
        }
    }
    TcpResendTimer():Timer((uint8_t)PERIODICAL,  std::bind(&TcpResendTimer::tcp_resend, this)), head(nullptr){}
};

class TcpAliveTimer : public Utils::Timer<>{
public:
    void alive_cb(TcpSocket* socket);

    void reset();

    TcpAliveTimer(TcpSocket* socket):Timer<>(PERIODICAL, std::bind(&TcpAliveTimer::alive_cb, this, socket)){
        reset();
    }
    ~TcpAliveTimer();
};

class TcpSocket : public Socket{
public:
    uint8_t tcp_status;

    uint32_t sent_seq;  
    uint32_t recv_ack; 
    uint16_t rx_win;   
    uint16_t peer_rx_win;
    uint16_t listen_fd;
    uint16_t packet_id;
    u_int8_t unreply_cnt;

    TcpResendTimer ResendTimer;
    TcpAliveTimer AliveTimer;

    Option op;

    TcpSocket(    
    uint32_t srcip_,
    uint16_t srcport_,
    uint32_t tarip_,
    uint16_t tarport_,
    int protocol_);

    static TcpSocket* get_tcp_socket(uint32_t sip, uint16_t srcport, uint32_t tip, uint16_t tarport){
        TcpSocket* socket = (TcpSocket*)rte_malloc("socket", sizeof(TcpSocket), 0);
        return new(socket) TcpSocket(sip, srcport, tip, tarport, IPPROTO_TCP);
    }
};


class FileDescriptor{
static constexpr int FdMax = 1024;
private:
    std::array<std::shared_ptr<void>, FdMax> FdArray;
    std::array<std::atomic<bool>, FdMax> BitMap;
public:
    FileDescriptor(){
        BitMap[0] = true;
    }

    int get_fd(){
        bool expected = false;
        bool target = true;
        for (int i = 0; i < FdMax; ++i){
            if (BitMap[i].compare_exchange_weak(expected, true, std::memory_order_acq_rel, std::memory_order_relaxed) == true){
                return i;
            }
        }
        return -1;
    }
    std::shared_ptr<void> get_info(int fd){
        return FdArray[fd];
    }
    void erase(int fd){
        FdArray[fd] = nullptr;
        BitMap[fd] = false;
    }
    void insert(int fd, void* ptr){
        FdArray[fd] = std::shared_ptr<void>(ptr, [](void* p){
            rte_free(p);
        });
    }

    static FileDescriptor& get_instance(){
        static FileDescriptor FD;
        return FD;
    }
};

class Api{
private:
public:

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
            std::shared_ptr<void> ptr = FileDescriptor::get_instance().get_info(sockfd);
            Socket* socket = (Socket*)ptr.get();
            n = socket->rcvbuf->sc_dequeue((void**)&m, 1, nullptr);
        }
        return m;
    }

    static void sendto(struct rte_mbuf* mbuf){
        Utils::ProtocolToBurst->sp_enqueue((void**)&mbuf, 1, NULL);
    }

    static void close(int fd);

    static void listen(int fd);

    static int accept(int fd);

    static char* recv(int fd);
    // static void send(struct rte_mbuf* mbuf){
    //     Utils::ProtocolToBurst->mp_enqueue((void**)&mbuf, 1, NULL);
    // }
    static int send(int fd, std::string&& str);

    static int connect(int fd);
};

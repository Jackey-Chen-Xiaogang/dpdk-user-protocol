#pragma once

#include "../utils.hpp"
#include <rte_malloc.h>
#include "../infra/ringbuffer.hpp"
#include "../infra/timer.hpp"
#include "../infra/SafeMap.hpp"
#include "../infra/comm.hpp"
#include "fd.hpp"
#include <chrono> 
#include "../infra/SharedString.hpp"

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

    Option():sack(false), mss(0), timestamp(false), windowscale(1){}

    bool sack;
    uint16_t mss;
    bool timestamp;
    uint8_t windowscale;
    uint32_t peer_time;

    int add_option(char* op, int len); 

    void add_timestamp(char* st);

    void encode_timestamp(char* st);
};

class Socket : public Fd{
public:
    uint32_t srcip;
    uint16_t srcport;
    uint32_t tarip;
    uint16_t tarport;
    int protocol;
    RingBuffer* rcvbuf;
    Socket(    
    uint32_t srcip_,
    uint16_t srcport_,
    uint32_t tarip_,
    uint16_t tarport_,
    int protocol_):srcip(srcip_) , srcport(srcport_), tarip(tarip_), tarport(tarport_), protocol(protocol_){
        rcvbuf = RingBuffer::get("socket rcfbuf ring" + std::to_string(Utils::get_cnt()));
        if (rcvbuf == nullptr){
            assert(0);
        }
    }
    Socket(){
        rcvbuf = RingBuffer::get("socket rcfbuf ring" + std::to_string(Utils::get_cnt()));
        if (rcvbuf->ring == nullptr){
            assert(!"rcvbuf get failed");
        }
        if (rcvbuf == nullptr){
            assert(!"rcvbuf get failed");
        }
    }
    ~Socket(){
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
    std::atomic<uint8_t> tcp_status;

    uint32_t sent_seq;
    uint32_t recv_ack;
    uint16_t rx_win;
    std::atomic<uint16_t> peer_rx_win;
    int listen_fd;
    uint16_t packet_id;
    uint8_t unreply_cnt;

    TcpResendTimer ResendTimer;
    TcpAliveTimer AliveTimer;
    TcpClosingTimer ClosingTimer;
    TcpWindowTimer WindowTimer;

    Option op;
    SafeMap<uint32_t, TcpMsg*> recdmap;

    SharedString recv_buffer;

    TcpSocket(    
    uint32_t srcip_,
    uint16_t srcport_,
    uint32_t tarip_,
    uint16_t tarport_,
    int protocol_);

    static TcpSocket* get_tcp_socket(uint32_t sip, uint16_t srcport, uint32_t tip, uint16_t tarport){
        TcpSocket* socket = (TcpSocket*)rte_malloc("socket", sizeof(TcpSocket), 0);
        // 2. 检查是否分配成功
        if (socket == NULL) {
            // 打印 DPDK 的错误码
            fprintf(stderr, "!!! rte_malloc failed: %s (rte_errno=%d)\n", 
                    strerror(rte_errno), rte_errno);
            assert(0);
        }
        return new(socket) TcpSocket(sip, srcport, tip, tarport, IPPROTO_TCP);
    }
    static TcpSocket* get_tcp_socket(uint8_t* ip, uint16_t port){
        uint32_t iip = Utils::ip_to_uint32((char*)ip);
        TcpSocket* socket = (TcpSocket*)rte_malloc("socket", sizeof(TcpSocket), 0);
        return new(socket) TcpSocket(iip, port, 0, 0, IPPROTO_TCP);
    }
};

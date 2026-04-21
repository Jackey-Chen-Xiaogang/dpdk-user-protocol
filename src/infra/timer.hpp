#pragma once 

#include "ringbuffer.hpp"
#include "../utils.hpp"

class TcpSocket;

template<uint64_t Cycle = 200000000>
class Timer{
public:
    struct rte_timer timer;
    std::function<void()> user_callback;

    void internal_callback(void* arg) {
        (void)arg;
        if (user_callback) {
            user_callback();
        }
    }

    static void dpdk_timer_cb(struct rte_timer *tim, void* arg) {
        (void)tim;
        Timer* self = static_cast<Timer*>(arg);
        self->internal_callback(arg);
    }

    Timer(std::function<void()> func=nullptr):user_callback(func){
        rte_timer_init(&timer);
    }

    void stop(){
        rte_timer_stop_sync(&timer);
    }

    void tick(){
        static uint64_t prev = 0, cur;
        uint64_t diff = 0;
        cur = rte_rdtsc();
        diff = cur - prev;
        if (diff > Cycle){
            int n = rte_timer_manage();
            if (n != 0){
                rte_exit(EXIT_FAILURE, "Timer subsystem hasnt been initialized\n");
            }
            prev = cur;
        }
    }

    struct rte_timer& data(){
        return timer;
    }
};

class TcpResendTimer:public Timer<>{
public:
    RingBuffer ring;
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
            (void)tcphdr;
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

    void reset(){
        uint64_t hz = rte_get_timer_hz();
        unsigned lcore_id = rte_lcore_id();
        if (rte_timer_reset(&timer, hz, SINGLE, lcore_id, dpdk_timer_cb, this) < 0){
            std::cout << "reset failed\n";
        }
    }

    TcpResendTimer():Timer(std::bind(&TcpResendTimer::tcp_resend, this)), head(nullptr){
        reset();
    }
};

class TcpAliveTimer : public Timer<>{
public:
    void alive_cb(TcpSocket* socket);

    void reset();

    TcpAliveTimer(TcpSocket* socket):Timer<>(std::bind(&TcpAliveTimer::alive_cb, this, socket)){}
    ~TcpAliveTimer();
};

class TcpClosingTimer: public Timer<>{
public:
    void closed_cb(TcpSocket* socket);

    void reset();

    TcpClosingTimer(TcpSocket* socket) : Timer<>(std::bind(&TcpClosingTimer::closed_cb, this, socket)){}
};

class TcpWindowTimer: public Timer<>{
public:
    void window_cb(TcpSocket* socket);

    void reset();

    void stop();

    TcpWindowTimer(TcpSocket* socket) : Timer<>(std::bind(&TcpWindowTimer::window_cb, this, socket)){}
};
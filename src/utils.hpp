#pragma once
#include <rte_eal.h>
#include <rte_mempool.h>
#include <rte_mbuf.h>
#include <rte_ethdev.h>
#include <stop_token>
#include <rte_ether.h>
#include <rte_timer.h>
#include <functional>
#include <iostream>
#include <iomanip>
#include <stop_token>
#include <cstring>

using IpAndPort = std::tuple<uint32_t, uint16_t, uint32_t, uint16_t>;

namespace std {
    template<>
    struct hash<IpAndPort> {
        size_t operator()(const IpAndPort& t) const noexcept {
            // 正确取出 4 个元素
            uint32_t ip1 = std::get<0>(t);
            uint16_t port1 = std::get<1>(t);
            uint32_t ip2 = std::get<2>(t);
            uint16_t port2 = std::get<3>(t);

            // 工业级哈希组合（不会冲突、均匀、高效）
            size_t h1 = std::hash<uint32_t>{}(ip1);
            size_t h2 = std::hash<uint16_t>{}(port1);
            size_t h3 = std::hash<uint32_t>{}(ip2);
            size_t h4 = std::hash<uint16_t>{}(port2);

            // 推荐哈希混合算法（Boost 风格）
            size_t seed = 0;
            seed ^= h1 + 0x9e3779b9 + (seed << 6) + (seed >> 2);
            seed ^= h2 + 0x9e3779b9 + (seed << 6) + (seed >> 2);
            seed ^= h3 + 0x9e3779b9 + (seed << 6) + (seed >> 2);
            seed ^= h4 + 0x9e3779b9 + (seed << 6) + (seed >> 2);

            return seed;
        }
    };
}

class Socket;
class TcpSocket;

class Utils{
public:
    static int portid;
    static int burst_size;
    static uint16_t rx_nums;
    static uint16_t tx_nums;
    static uint16_t nb_rx_desc;
    static uint16_t nb_tx_desc;
    static uint16_t rx_queue_id;
    static uint16_t tx_queue_id;

    static std::stop_source BurstLoop;
    static std::stop_source ProtocolLoop;
    static std::stop_source UDPLoop;
    static std::stop_source EchoLoop;

    /**
     * @brief swap memory safely
     * @tparam <target type, target len = 1> find out what kind of memory is being swapped, a single struct or an array
     * @param a target pointer1
     * @param b target pointer12
     */
    template<typename T, std::size_t len = 1>
    static void swap(T* a, T* b) noexcept {
        if (!a || !b || len == 0) return;

        T tmp[len];
        std::memcpy(tmp, a, sizeof(T) * len);
        std::memcpy(a, b, sizeof(T) * len);
        std::memcpy(b, tmp, sizeof(T) * len);
    }


    static void uint32_to_ip(uint32_t ip, char* buffer) {
        sprintf(buffer, "%d.%d.%d.%d",
                (ip >> 24) & 0xFF, // 提取第一个字节
                (ip >> 16) & 0xFF, // 提取第二个字节
                (ip >> 8)  & 0xFF, // 提取第三个字节
                ip & 0xFF);        // 提取第四个字节
    }

    static uint32_t ip_to_uint32(const char* ip_str) {
        uint32_t a, b, c, d;
        sscanf(ip_str, "%u.%u.%u.%u", &a, &b, &c, &d);

        // 必须和你的 uint32_to_ip 顺序完全一致！
        return (a << 24) | (b << 16) | (c << 8) | d;
    }


    static void print_ip(uint32_t ip){
        char ip_str[16];
        Utils::uint32_to_ip(ip, ip_str);
        std::cout << ip_str;
        std::cout << std::endl;
    }

    static void print_mac(uint8_t* mac){
        for (int i = 0; i < RTE_ETHER_ADDR_LEN; ++i){
            std::cout << std::hex << std::setfill('0') << std::setw(2) << static_cast<int>(mac[i]);
            
            if (i != RTE_ETHER_ADDR_LEN - 1) {
                std::cout << ":"; 
            }
        }
        std::cout << std::dec << '\n'; 
    }

    static void print_mbuf(struct rte_mbuf* m){
        struct rte_ether_hdr* ehdr = rte_pktmbuf_mtod(m, struct rte_ether_hdr*);
        std::cout << "Eth src mac:\n";
        Utils::print_mac(ehdr->src_addr.addr_bytes);
        std::cout << "Eth tar mac:\n";
        Utils::print_mac(ehdr->dst_addr.addr_bytes);
        struct rte_arp_hdr* ahdr = (struct rte_arp_hdr*)(ehdr + 1);
        std::cout << "Arp src ip:\n";
        Utils::print_ip(ntohl(ahdr->arp_data.arp_sip));
        std::cout << "Arp src mac:\n";
        Utils::print_mac(ahdr->arp_data.arp_sha.addr_bytes);
        std::cout << "Arp tar ip:\n";
        Utils::print_ip(ntohl(ahdr->arp_data.arp_tip));
        std::cout << "Arp tar mac:\n";
        Utils::print_mac(ahdr->arp_data.arp_tha.addr_bytes);
    }

    static void print_fd(int fd);

    static inline constexpr uint32_t local_ip = RTE_IPV4(192, 168, 56, 101);
    static inline constexpr uint8_t local_mac[6] = {0x08, 0x00, 0x27, 0xa0, 0x0e, 0x30};
    static inline constexpr uint8_t BroadCastMac[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

    class RingBuffer;
    static inline RingBuffer* ProtocolToBurst;
    static void SendPkg(struct rte_mbuf* m){
        // std::cout << "1\n";
        // print_mbuf(m);
        uint16_t sent = Utils::ProtocolToBurst->mp_enqueue((void**)&m, 1, NULL);
        // printf("Ring name: %s\n", ring->name());
        // std::cout << sent << "\n";
        if (sent == 0) {
            std::cout << "failed to send\n";
            rte_pktmbuf_free(m);
        }
    }
    static std::unordered_map<IpAndPort, int>& get_tcp_map(){
        static std::unordered_map<IpAndPort, int> m;
        return m;
    }
    static std::unordered_map<uint16_t, int>& get_udp_map(){
        static std::unordered_map<uint16_t, int> m;
        return m;
    }

class RingBuffer{
private:
    struct rte_ring* ring;
public:
    static std::atomic<int>& get_cnt(){
        static std::atomic<int> cnt;
        return cnt;
    }

    RingBuffer(std::string name, unsigned flags = RING_F_SC_DEQ | RING_F_SP_ENQ, unsigned length = 1024){
        // std::cout << name << '\n';
        // if (strcmp(name.data(), "rcv buf") == 0){
        //     assert(0);
        // }
        name += std::to_string(get_cnt().load());
        ++get_cnt();
        ring = rte_ring_create(name.data(), length, rte_socket_id(), flags);
        if (ring == nullptr){
            rte_exit(EXIT_FAILURE, "name duplicated: %s\n", name.data());
        }
    }

    RingBuffer(){
        std::string name("default construct");
        name += std::to_string(get_cnt().load());
        ++get_cnt();
        ring = rte_ring_create(name.data(), 1024, rte_socket_id(), RING_F_SC_DEQ | RING_F_SP_ENQ);
        if (ring == nullptr){
            rte_exit(EXIT_FAILURE, "name duplicated: default construct\n");
        }
    }

    // ~RingBuffer(){
    //     if (ring != nullptr){
    //         rte_ring_free(ring);
    //         ring = nullptr;
    //     }
    // }

    // void destroy(){
    //     if (ring != nullptr){
    //         rte_ring_free(ring);
    //         ring = nullptr;
    //     }
    // }

    char* name(){
        return ring->name;
    }

    unsigned sp_enqueue(void** ptrs, unsigned nums, unsigned* free_entries){
        return rte_ring_sp_enqueue_burst(ring, ptrs, nums, free_entries);
    }
    unsigned mp_enqueue(void** ptrs, unsigned nums, unsigned* free_entries){
        return rte_ring_mp_enqueue_burst(ring, ptrs, nums, free_entries);
    }
    unsigned sc_dequeue(void** ptrs, unsigned nums, unsigned* free_entries){
        return rte_ring_sc_dequeue_burst(ring, ptrs, nums, free_entries);
    }
    unsigned mc_dequeue(void** ptrs, unsigned nums, unsigned* free_entries){
        return rte_ring_mc_dequeue_burst(ring, ptrs, nums, free_entries);
    }
};

template<uint64_t Cycle = 20000000000*6>
class Timer{
public:
    struct rte_timer timer;
    std::function<void()> user_callback;

    void internal_callback(void* arg) {
        if (user_callback) {
            user_callback();
        }
    }

    static void dpdk_timer_cb(struct rte_timer *tim, void* arg) {
        Timer* self = static_cast<Timer*>(arg);
        self->internal_callback(arg);
    }

    Timer(uint8_t type, std::function<void()> func):user_callback(func){
        rte_timer_init(&timer);
        uint64_t hz = rte_get_timer_hz();
        unsigned lcore_id = rte_lcore_id();
        rte_timer_reset(&timer, hz, (rte_timer_type)type, lcore_id, dpdk_timer_cb, this);
    }

    void destroy(){
        rte_timer_stop_sync(&timer);
    }

    void reset(){
        uint64_t hz = rte_get_timer_hz();
        unsigned lcore_id = rte_lcore_id();
        rte_timer_reset(&timer, hz, PERIODICAL, lcore_id, dpdk_timer_cb, this);
        
    }

    void tick(){
        static uint64_t prev = 0, cur;
        uint64_t diff = 0;
        static unsigned lcore_id = rte_lcore_id();
        cur = rte_rdtsc();
        diff = cur - prev;
        if (diff > Cycle){
            // std::cout << "Timer trigers\n";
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

class SpinLock {
    std::atomic_flag flag_ = ATOMIC_FLAG_INIT;
public:
    void lock() {
        while (flag_.test_and_set(std::memory_order_acquire)) {}
    }
    void unlock() {
        flag_.clear(std::memory_order_release);
    }
};


template<std::size_t default_size = 16000>
class Window{
private:

public:

};
};

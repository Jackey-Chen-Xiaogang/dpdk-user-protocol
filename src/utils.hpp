#pragma once
#include <rte_eal.h>
#include <rte_mempool.h>
#include <rte_mbuf.h>
#include <rte_ethdev.h>
#include <rte_ether.h>
#include <rte_timer.h>
#include <functional>
#include <iostream>
#include <iomanip>
#include <cstring>
#include "infra/ringbuffer.hpp"
#include "infra/allocator.hpp"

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


class Utils{
public:
    static uint16_t portid;
    static uint16_t burst_size;
    static uint16_t rx_nums;
    static uint16_t tx_nums;
    static uint16_t nb_rx_desc;
    static uint16_t nb_tx_desc;
    static uint16_t rx_queue_id;
    static uint16_t tx_queue_id;
    static unsigned tcpcore;

    static inline constexpr uint32_t local_ip = RTE_IPV4(192, 168, 56, 103);
    static inline constexpr uint8_t local_mac[6] = {0x08, 0x00, 0x27, 0xa0, 0x0e, 0x30};
    static inline constexpr uint8_t BroadCastMac[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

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

    static inline RingBuffer* ProtocolToBurst;
    static void SendPkg(struct rte_mbuf* m){
        // std::cout << "1\n";
        // print_mbuf(m);
        unsigned sent = Utils::ProtocolToBurst->mp_enqueue((void**)&m, 1u, NULL);
        // printf("Ring name: %s\n", ring->name());
        // std::cout << sent << "\n";
        if (sent == 0u) {
            std::cout << "failed to send\n";
            rte_pktmbuf_free(m);
        }
    }

    using SharedTcpMap = std::unordered_map<
        IpAndPort,
        int,
        std::hash<IpAndPort>,
        std::equal_to<IpAndPort>,
        DpdkAllocator<std::pair<const IpAndPort, int>>
    >;

    static void init_shared_tcp_map() {
        if (rte_eal_process_type() != RTE_PROC_PRIMARY){
            assert(!"tcp map init failed");
        }
        const rte_memzone *mz = rte_memzone_reserve("tcp_map_instance",
                                                    sizeof(SharedTcpMap),
                                                    rte_socket_id(), 0);
        if (mz == nullptr) assert(!"Cannot reserve memzone for TCP map");
        new (mz->addr) SharedTcpMap();
    }

    static SharedTcpMap& get_tcp_map() {           //用户线程只有listen的时候会调用，不需要处理并发
        static SharedTcpMap* map = []() -> SharedTcpMap* {
            const rte_memzone *mz = rte_memzone_lookup("tcp_map_instance");
            if (mz == nullptr) {
                assert(!"TCP map memzone not found.Call init_shared_tcp_map() in primary first.");
            }
            return static_cast<SharedTcpMap*>(mz->addr);
        }();
        return *map;
    }

    static std::unordered_map<uint16_t, int>& get_udp_map(){
        static std::unordered_map<uint16_t, int> m;
        return m;
    }
    static inline void init_cnt() {
        if (rte_eal_process_type() != RTE_PROC_PRIMARY) {
            assert(!"init_cnt should only be called by primary process");
        }
        const rte_memzone *mz = rte_memzone_reserve("shared_cnt",
                                                    sizeof(std::atomic<int>),
                                                    rte_socket_id(), 0);
        if (mz == nullptr) {
            assert(!"init_cnt: rte_memzone_reserve failed");
        }
        new (mz->addr) std::atomic<int>(0);
    }

    static inline std::atomic<int>& get_cnt() {
        static std::atomic<int>* cnt = []() -> std::atomic<int>* {
            const rte_memzone *mz = rte_memzone_lookup("shared_cnt");
            if (mz == nullptr) {
                assert(!"shared_cnt memzone not found. Call init_cnt() in primary first.");
            }
            return static_cast<std::atomic<int>*>(mz->addr);
        }();
        ++(*cnt);   // 原子递增
        return *cnt;
    }
};

#include <rte_eal.h>
#include <rte_mempool.h>
#include <rte_mbuf.h>
#include <rte_ethdev.h>
#include <stop_token>
#include <rte_ether.h>
#include "utils.hpp"

class UDPEcho{
private:

void create_eth_ip_udp(uint8_t* msg) {
    struct rte_ether_hdr* eth = (struct rte_ether_hdr*)msg;
    Utils::swap<uint8_t, RTE_ETHER_ADDR_LEN>(eth->src_addr.addr_bytes, eth->dst_addr.addr_bytes);

    struct rte_ipv4_hdr* iphdr = (struct rte_ipv4_hdr*)(eth + 1);
    Utils::swap(&iphdr->src_addr, &iphdr->dst_addr);

    iphdr->hdr_checksum = 0;
    iphdr->hdr_checksum = rte_ipv4_cksum(iphdr);

    struct rte_udp_hdr* udphdr = (struct rte_udp_hdr*)(iphdr + 1);
    Utils::swap(&udphdr->src_port, &udphdr->dst_port);

    udphdr->dgram_cksum = 0;
    udphdr->dgram_cksum = rte_ipv4_udptcp_cksum(iphdr, udphdr);
}

public:
    void process(struct rte_mbuf** mbufs, unsigned cnt, uint16_t tar_port = 0){
        for (int i = 0; i < cnt; ++i){
            struct rte_ether_hdr* ehdr = rte_pktmbuf_mtod(mbufs[i], struct rte_ether_hdr*);
            if (ehdr->ether_type != rte_cpu_to_be_16(RTE_ETHER_TYPE_IPV4)){
                continue;
            }
            struct rte_ipv4_hdr* iphdr = rte_pktmbuf_mtod_offset(mbufs[i], rte_ipv4_hdr*, sizeof(struct rte_ether_hdr));
            if (iphdr->next_proto_id == IPPROTO_UDP){
                struct rte_udp_hdr* udphdr = (struct rte_udp_hdr*)(iphdr + 1);
                if (tar_port == 0 || tar_port == ntohs(udphdr->dst_port)){
                    uint16_t length = ntohs(udphdr->dgram_len);
                    *((char*)udphdr + length) = 0;
                    struct in_addr addr;
                    addr.s_addr = iphdr->src_addr;
                }
            }

        }
    }
};
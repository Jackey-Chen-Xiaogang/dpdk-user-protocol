#include <rte_eal.h>
#include <rte_mempool.h>
#include <rte_mbuf.h>
#include <rte_ethdev.h>
#include <stop_token>
#include <rte_ether.h>


class UDPEcho{
private:

public:
    void process(struct rte_mbuf** mbufs, int cnt){
        for (int i = 0; i < cnt; ++i){
            struct rte_ether_hdr* ehdr = rte_pktmbuf_mtod(mbufs[i], struct rte_ether_hdr*);
            if (ehdr->ether_type != rte_cpu_to_be_16(RTE_ETHER_TYPE_IPV4)){
                continue;
            }

            struct rte_ipv4_hdr* iphdr = rte_pktmbuf_mtod_offset(mbufs[i], rte_ipv4_hdr*, sizeof(struct rte_ether_hdr));
            if (iphdr->next_proto_id == IPPROTO_UDP){
                struct rte_udp_hdr* udphdr = (struct rte_udp_hdr*)(iphdr + sizeof(struct rte_ipv4_hdr));
                uint16_t length = ntohs(udphdr->dgram_cksum);
                *((char*)udphdr + length) = 0;
                struct in_addr addr;
                addr.s_addr = iphdr->src_addr;
            }

        }
    }
};
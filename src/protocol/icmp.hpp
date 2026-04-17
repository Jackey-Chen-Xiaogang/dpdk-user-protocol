#pragma once
#include "../utils.hpp"

class ICMP{
private:
    /**
     * 计算 ICMP 校验和
     * @param addr: 指向 ICMP 报文（包含首部和数据）的指针
     * @param len: 报文的总长度（字节）
     * @return: 计算出的 16 位校验和
     */
    static uint16_t icmp_checksum(uint16_t *addr, int len)
    {
        uint32_t sum = 0;  // 用 uint32_t 最安全，不会报任何警告

        // 16 位累加
        while (len > 1) {
            sum += *addr++;
            len -= 2;
        }

        // 处理奇数字节
        if (len > 0) {
            sum += *(uint8_t *)addr;
        }

        // 回卷进位（修复后无警告版本）
        sum = (uint16_t)(sum & 0xFFFF) + (uint16_t)(sum >> 16);
        sum += sum >> 16;

        // 取反
        return (uint16_t)~sum;
    }

public:
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Waddress-of-packed-member"
    static void create_icmp_ping_reply(struct rte_mbuf* m){
        // std::cout << "reply icmp\n";
        struct rte_ether_hdr* ehdr = rte_pktmbuf_mtod(m, struct rte_ether_hdr*);
        Utils::swap<uint8_t, RTE_ETHER_ADDR_LEN>(ehdr->src_addr.addr_bytes, ehdr->dst_addr.addr_bytes);

        struct rte_ipv4_hdr* iphdr = (struct rte_ipv4_hdr*)(ehdr + 1);
        Utils::swap(&iphdr->src_addr, &iphdr->dst_addr);
        iphdr->version_ihl = 0x45;
        iphdr->type_of_service = 0;
        // iphdr->total_length;
        iphdr->packet_id = 0;
        iphdr->fragment_offset = 0;
        iphdr->time_to_live = 64;
        iphdr->next_proto_id = IPPROTO_ICMP;
        iphdr->hdr_checksum = 0;
        iphdr->hdr_checksum = rte_ipv4_cksum(iphdr);

        struct rte_icmp_hdr* icmp = (struct rte_icmp_hdr*)(iphdr + 1);
        icmp->icmp_type = RTE_ICMP_TYPE_ECHO_REPLY;
        icmp->icmp_code = 0;
        icmp->icmp_cksum = 0;
        icmp->icmp_cksum =  icmp_checksum((uint16_t*)icmp, rte_cpu_to_le_16(iphdr->total_length) - static_cast<uint16_t>(sizeof(struct rte_ipv4_hdr)));
    }
    #pragma GCC diagnostic pop
};

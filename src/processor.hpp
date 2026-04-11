#pragma once
#include <rte_eal.h>
#include <rte_mempool.h>
#include <rte_mbuf.h>
#include <rte_ethdev.h>
#include <stop_token>
#include <rte_ether.h>
#include <unordered_map>
#include <array>
#include "mempool.hpp"
#include "utils.hpp"
#include "interface.hpp"

class ICMP{
private:
    /**
     * 计算 ICMP 校验和
     * @param addr: 指向 ICMP 报文（包含首部和数据）的指针
     * @param len: 报文的总长度（字节）
     * @return: 计算出的 16 位校验和
     */
    static uint16_t icmp_checksum(uint16_t *addr, int len){
        long sum = 0;  // 使用 long (32位) 来防止累加溢出

        // 1. 以 16 位 (2字节) 为单位进行累加
        while (len > 1) {
            sum += *(unsigned short*)addr++;
            len -= 2;
        }

        // 2. 如果长度是奇数，处理剩下的最后 1 个字节
        if (len > 0) {
            // 将最后一个字节放在高 8 位，低 8 位补 0
            // 注意：这里取决于大小端，但在网络字节序处理中通常这样处理
            sum += *(uint8_t *)addr;
        }

        // 3. 回卷：将高 16 位的进位加回到低 16 位
        while (sum >> 16) {
            sum = (sum & 0xffff) + (sum >> 16);
        }

        // 4. 取反
        return ~sum;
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
        icmp->icmp_cksum =  icmp_checksum((uint16_t*)icmp, ntohs(iphdr->total_length) - sizeof(struct rte_ipv4_hdr));
    }
    #pragma GCC diagnostic pop
};

class ARP{
private:
    static void request_timer_cb(){
        // std::cout << "arp request call back\n";
        for (int i = 1; i <= 254; ++i){
            uint32_t dstip = (Utils::local_ip & 0xFFFFFF00) | i;
            if (dstip == Utils::local_ip){
                continue;
            }
            struct rte_mbuf* m = rte_pktmbuf_alloc(DPDKMempool::get_instance().data());
            if (ARP::get_table_instance().count(dstip) == 0){
                create_arp_broadcast_request(m, Utils::local_ip, dstip);
            }else{
                create_arp_alive_request(m, ARP::get_table_instance()[dstip].hwaddr.data(), Utils::local_ip, dstip);
            }
            Utils::SendPkg(m);
        }
    }

public:
    static Utils::Timer<>& get_timer(){
        static Utils::Timer arp_timer{PERIODICAL, std::function(request_timer_cb)};
        return arp_timer;
    }

    typedef struct ArpTableValue_s{
        std::array<uint8_t, RTE_ETHER_ADDR_LEN> hwaddr;
        uint8_t type;
    }ArpTableValue;
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Waddress-of-packed-member"

    static void create_arp_broadcast_request(struct rte_mbuf* m, const uint32_t sip, const uint32_t tip){
        m->buf_len = sizeof(struct rte_ether_hdr) + sizeof(struct rte_arp_hdr);
        m->data_len = sizeof(struct rte_ether_hdr) + sizeof(struct rte_arp_hdr);
        struct rte_ether_hdr* eth = rte_pktmbuf_mtod(m, struct rte_ether_hdr*); 

        rte_memcpy(eth->src_addr.addr_bytes, Utils::local_mac, RTE_ETHER_ADDR_LEN);
        rte_memcpy(eth->dst_addr.addr_bytes, Utils::BroadCastMac, RTE_ETHER_ADDR_LEN);
        eth->ether_type = htons(RTE_ETHER_TYPE_ARP);

        struct rte_arp_hdr* arp = (struct rte_arp_hdr*)(eth + 1);
        arp->arp_hardware = htons(1);
        arp->arp_protocol = htons(RTE_ETHER_TYPE_IPV4);
        arp->arp_hlen = RTE_ETHER_ADDR_LEN;
        arp->arp_plen = sizeof(uint32_t);
        arp->arp_opcode = htons(RTE_ARP_OP_REQUEST);

        arp->arp_data.arp_sip = htonl(sip);
        arp->arp_data.arp_tip = htonl(tip);
    }

    static void create_arp_alive_request(struct rte_mbuf* m, const uint8_t* dstm, const uint32_t sip, const uint32_t tip){
        m->buf_len = sizeof(struct rte_ether_hdr) + sizeof(struct rte_arp_hdr);
        m->data_len = sizeof(struct rte_ether_hdr) + sizeof(struct rte_arp_hdr);
        struct rte_ether_hdr* eth = rte_pktmbuf_mtod(m, struct rte_ether_hdr*); 

        rte_memcpy(eth->src_addr.addr_bytes, Utils::local_mac, RTE_ETHER_ADDR_LEN);
        rte_memcpy(eth->dst_addr.addr_bytes, dstm, RTE_ETHER_ADDR_LEN);
        eth->ether_type = htons(RTE_ETHER_TYPE_ARP);

        struct rte_arp_hdr* arp = (struct rte_arp_hdr*)(eth + 1);
        arp->arp_hardware = htons(1);
        arp->arp_protocol = htons(RTE_ETHER_TYPE_IPV4);
        arp->arp_hlen = RTE_ETHER_ADDR_LEN;
        arp->arp_plen = sizeof(uint32_t);
        arp->arp_opcode = htons(RTE_ARP_OP_REQUEST);

        arp->arp_data.arp_sip = htonl(sip);
        arp->arp_data.arp_tip = htonl(tip);
    }

    static void create_arp_reply(struct rte_mbuf* m){
        // Utils::print_mbuf(m);
        struct rte_ether_hdr* ehdr = rte_pktmbuf_mtod(m, struct rte_ether_hdr*);
        rte_memcpy(ehdr->dst_addr.addr_bytes, Utils::local_mac, RTE_ETHER_ADDR_LEN);
        Utils::swap<uint8_t, RTE_ETHER_ADDR_LEN>(ehdr->src_addr.addr_bytes, ehdr->dst_addr.addr_bytes);
        ehdr->ether_type = htons(RTE_ETHER_TYPE_ARP);

        // std::cout << "After swap\n";
        // std::cout << "Eth src mac:\n";
        // Utils::print_mac(ehdr->src_addr.addr_bytes);
        // std::cout << "Eth tar mac:\n";
        // Utils::print_mac(ehdr->dst_addr.addr_bytes);

        struct rte_arp_hdr* ahdr = (struct rte_arp_hdr*)(ehdr + 1);
        ahdr->arp_hardware = htons(1);
        ahdr->arp_protocol = htons(RTE_ETHER_TYPE_IPV4);
        ahdr->arp_hlen = RTE_ETHER_ADDR_LEN;
        ahdr->arp_plen = sizeof(uint32_t);
        ahdr->arp_opcode = htons(2);
        rte_memcpy(ahdr->arp_data.arp_sha.addr_bytes, Utils::local_mac, RTE_ETHER_ADDR_LEN);
        rte_memcpy(ahdr->arp_data.arp_tha.addr_bytes, ehdr->dst_addr.addr_bytes, RTE_ETHER_ADDR_LEN);
        Utils::swap(&ahdr->arp_data.arp_sip, &ahdr->arp_data.arp_tip);

        // std::cout << "Arp src ip:\n";
        // Utils::print_ip(ntohl(ahdr->arp_data.arp_sip));
        // std::cout << "Arp src mac:\n";
        // Utils::print_mac(ahdr->arp_data.arp_sha.addr_bytes);
        // std::cout << "Arp tar ip:\n";
        // Utils::print_ip(ntohl(ahdr->arp_data.arp_tip));
        // std::cout << "Arp tar mac:\n";
        // Utils::print_mac(ahdr->arp_data.arp_tha.addr_bytes);
    }

    #pragma GCC diagnostic pop
    static std::unordered_map<uint32_t, ArpTableValue>& get_table_instance(){
        static std::unordered_map<uint32_t, ArpTableValue> ArpTable;
        return ArpTable;
    }
    inline static constexpr uint8_t Dynamic = 0;
    inline static constexpr uint8_t Static = 1;
};

class EthIp{
private:

public:
    static void process(
        struct rte_mbuf** mbufs,
        unsigned int cnt,
        Utils::RingBuffer* ring,
        uint16_t tar_port = 0
    ){
        for (int i = 0; i < cnt; ++i) {
            struct rte_mbuf *m = mbufs[i];
            struct rte_ether_hdr* ehdr = rte_pktmbuf_mtod(m, struct rte_ether_hdr*);
            // printf("555\n");
            if (ehdr->ether_type == rte_cpu_to_be_16(RTE_ETHER_TYPE_ARP)){
                struct rte_arp_hdr* ahdr = (struct rte_arp_hdr*)(ehdr + 1);
                if (ahdr->arp_data.arp_tip == rte_cpu_to_be_32(Utils::local_ip)){
                    // std::cout << "11\n";
                    if (ahdr->arp_opcode == rte_cpu_to_be_16(RTE_ARP_OP_REQUEST)){
                        // std::cout << "22\n";
                        ARP::create_arp_reply(m);
                        Utils::SendPkg(m);
                    }else if(ahdr->arp_opcode == rte_cpu_to_be_16(RTE_ARP_OP_REPLY)){
                        // std::cout << "33\n";
                        uint32_t RecdIp = ntohl(ahdr->arp_data.arp_sip);
                        if (ARP::get_table_instance().count(RecdIp) == 0){
                            // std::cout << "44\n";
                            ARP::ArpTableValue& entry = ARP::get_table_instance()[RecdIp];
                            rte_memcpy(entry.hwaddr.data(), ahdr->arp_data.arp_sha.addr_bytes, RTE_ETHER_ADDR_LEN);
                            entry.type = ARP::Dynamic;
                            // Utils::print_ip(RecdIp);
                            // Utils::print_mac(entry.hwaddr.data());
                        }
                        rte_pktmbuf_free(m);
                    }
                } 
                continue;
            }
            // printf("444\n");
            if (ehdr->ether_type != rte_cpu_to_be_16(RTE_ETHER_TYPE_IPV4)) {
                rte_pktmbuf_free(m);
                continue;
            }
            // printf("333\n");
            const static uint8_t bcast_mac[6] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
            if (memcmp(ehdr->dst_addr.addr_bytes, bcast_mac, 6) == 0) {
                rte_pktmbuf_free(m);
                continue;
            }
            if ((ehdr->dst_addr.addr_bytes[0] & 0x01) == 1) {  //过滤两种广播
                rte_pktmbuf_free(m);
                continue;
            }
            // printf("222\n");
            struct rte_ipv4_hdr* iphdr = rte_pktmbuf_mtod_offset(m, rte_ipv4_hdr*, sizeof(struct rte_ether_hdr));
            if (iphdr->next_proto_id != IPPROTO_UDP) {
                if (iphdr->next_proto_id == IPPROTO_ICMP){
                    struct rte_icmp_hdr* icmphdr = (struct rte_icmp_hdr*)(iphdr + 1);
                    if (icmphdr->icmp_type == RTE_ICMP_TYPE_ECHO_REQUEST){
                        ICMP::create_icmp_ping_reply(m);
                        Utils::SendPkg(m);
                        continue;
                    }
                }
                rte_pktmbuf_free(m);
                continue;
            }



            // printf("111\n");
            struct rte_udp_hdr* udphdr = (struct rte_udp_hdr*)(iphdr + 1);
            if (tar_port != 0 && tar_port != ntohs(udphdr->dst_port)) {
                rte_pktmbuf_free(m);
                continue;
            }

            // uint16_t length = ntohs(udphdr->dgram_len);
            // printf("m:%s\n", (char*)(udphdr + 1));

            // // create_eth_ip_udp(m);
            // Utils::SendPkg(m, ring);
        }
    }
};

class UDP{
private:
    Utils::RingBuffer*& ProtocolToUdp;
    Utils::RingBuffer*& UdpToProtocol;

    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Waddress-of-packed-member"
    void swap_eth_ip_udp(struct rte_mbuf* m) {
        struct rte_ether_hdr* ehdr = rte_pktmbuf_mtod(m, struct rte_ether_hdr*);
        Utils::swap<uint8_t, RTE_ETHER_ADDR_LEN>(ehdr->src_addr.addr_bytes, ehdr->dst_addr.addr_bytes);

        struct rte_ipv4_hdr* iphdr = (struct rte_ipv4_hdr*)(ehdr + 1);
        Utils::swap(&iphdr->src_addr, &iphdr->dst_addr);

        iphdr->hdr_checksum = 0;
        iphdr->hdr_checksum = rte_ipv4_cksum(iphdr);

        struct rte_udp_hdr* udphdr = (struct rte_udp_hdr*)(iphdr + 1);
        Utils::swap(&udphdr->src_port, &udphdr->dst_port);
        // printf("dst_port:%d\n", ntohs(udphdr->dst_port));
        // printf("src_port:%d\n", ntohs(udphdr->src_port));

        udphdr->dgram_cksum = 0;
        udphdr->dgram_cksum = rte_ipv4_udptcp_cksum(iphdr, udphdr);
    }
    #pragma GCC diagnostic pop


public:
    UDP(Utils::RingBuffer*& ptoudp, Utils::RingBuffer*& udptop) : ProtocolToUdp(ptoudp), UdpToProtocol(udptop){}
    static int launch(void* arg){
        std::cout << "UDP launch\n";
        UDP* self = static_cast<UDP*>(arg);
        struct rte_mbuf* mbufs[Utils::burst_size];
        while (!Utils::UDPLoop.get_token().stop_requested()){
            int rcvd = self->ProtocolToUdp->sc_dequeue((void**)mbufs, Utils::burst_size, NULL);
            for (int i = 0; i < rcvd; ++i){
                struct rte_mbuf* m = mbufs[i];
                self->swap_eth_ip_udp(m);
                struct rte_ipv4_hdr* iphdr = rte_pktmbuf_mtod_offset(m, struct rte_ipv4_hdr*, sizeof(rte_ether_hdr));
                struct rte_udp_hdr* uhdr = rte_pktmbuf_mtod_offset(m, struct rte_udp_hdr*, sizeof(rte_ether_hdr) + sizeof(rte_ipv4_hdr));
                uint16_t port = uhdr->dst_port;
                uint32_t ip = iphdr->dst_addr;
                int fd = FileDescriptor::get_map()[{ip, port}];
                if (fd == -1){
                    rte_pktmbuf_free(m);
                    continue;
                }
                FileDescriptor::get_instance().get_info(fd)->rcvbuf->sp_enqueue((void**)&m, 1, NULL);
            }
        }
        std::cout << "UDP quit\n";
        Utils::ProtocolLoop.request_stop();
        return 0;
    }
};

class Protocol{
private:
    Utils::RingBuffer*& ProtocolToBurst;
    Utils::RingBuffer*& BurstToPotocol;
    std::byte ptoudp[sizeof(Utils::RingBuffer)];
    std::byte udptop[sizeof(Utils::RingBuffer)];
    Utils::RingBuffer* ProtocolToUdp;
    Utils::RingBuffer* UdpToProtocol;
public:
    Protocol(Utils::RingBuffer*& ptob, Utils::RingBuffer*& btop) : ProtocolToBurst(ptob), BurstToPotocol(btop){
        ProtocolToUdp = new (&ptoudp) Utils::RingBuffer("Protocol to udp");
        UdpToProtocol = new (&udptop) Utils::RingBuffer("Udp to Protocol");
    }
    Utils::RingBuffer*& get_ptou(){
        return ProtocolToUdp;
    }
    Utils::RingBuffer*& get_utop(){
        return UdpToProtocol;
    }
    static int process(void* arg){
        Protocol* self = static_cast<Protocol*>(arg);
        struct rte_mbuf* mbufs[Utils::burst_size];
        while (!Utils::ProtocolLoop.get_token().stop_requested()){
            // std::cout << "Protocol thread running \n";
            Protocol* self = static_cast<Protocol*>(arg);
            unsigned rcvd = self->BurstToPotocol->sc_dequeue((void**)mbufs, Utils::burst_size, NULL);
            
            for (int i = 0; i < rcvd; ++i) {
                    struct rte_mbuf *m = mbufs[i];
                    struct rte_ether_hdr* ehdr = rte_pktmbuf_mtod(m, struct rte_ether_hdr*);
                    // std::cout << "555\n";
                    if (ehdr->ether_type == rte_cpu_to_be_16(RTE_ETHER_TYPE_ARP)){
                        struct rte_arp_hdr* ahdr = (struct rte_arp_hdr*)(ehdr + 1);
                        if (ahdr->arp_data.arp_tip == rte_cpu_to_be_32(Utils::local_ip)){
                            // std::cout << "11\n";
                            if (ahdr->arp_opcode == rte_cpu_to_be_16(RTE_ARP_OP_REQUEST)){
                                // std::cout << "22\n";
                                ARP::create_arp_reply(m);
                                Utils::SendPkg(m);
                            }else if(ahdr->arp_opcode == rte_cpu_to_be_16(RTE_ARP_OP_REPLY)){
                                // std::cout << "33\n";
                                uint32_t RecdIp = ntohl(ahdr->arp_data.arp_sip);
                                if (ARP::get_table_instance().count(RecdIp) == 0){
                                    // std::cout << "44\n";
                                    ARP::ArpTableValue& entry = ARP::get_table_instance()[RecdIp];
                                    rte_memcpy(entry.hwaddr.data(), ahdr->arp_data.arp_sha.addr_bytes, RTE_ETHER_ADDR_LEN);
                                    entry.type = ARP::Dynamic;
                                    // Utils::print_ip(RecdIp);
                                    // Utils::print_mac(entry.hwaddr.data());
                                }
                                rte_pktmbuf_free(m);
                            }
                        } 
                        continue;
                    }
                    // printf("444\n");
                    if (ehdr->ether_type != rte_cpu_to_be_16(RTE_ETHER_TYPE_IPV4)) {
                        rte_pktmbuf_free(m);
                        continue;
                    }

                    // printf("222\n");
                    struct rte_ipv4_hdr* iphdr = rte_pktmbuf_mtod_offset(m, rte_ipv4_hdr*, sizeof(struct rte_ether_hdr));
                    if (iphdr->next_proto_id == IPPROTO_UDP) {
                        self->ProtocolToUdp->sp_enqueue((void**)&m, 1, NULL);
                    }else if (iphdr->next_proto_id == IPPROTO_TCP){
                        rte_pktmbuf_free(m);
                        continue;
                    }else if (iphdr->next_proto_id == IPPROTO_ICMP){
                        struct rte_icmp_hdr* icmphdr = (struct rte_icmp_hdr*)(iphdr + 1);
                        if (icmphdr->icmp_type == RTE_ICMP_TYPE_ECHO_REQUEST){
                            // std::cout << '\n';
                            ICMP::create_icmp_ping_reply(m);
                            Utils::SendPkg(m);
                            continue;
                        }
                    }
                }
        }
        std::cout << "Protocol quit\n";
        Utils::BurstLoop.request_stop();
        return 0;
    }
};

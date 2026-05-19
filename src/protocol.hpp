#pragma once
#include <rte_eal.h>
#include <rte_mempool.h>
#include <rte_mbuf.h>
#include <rte_ethdev.h>
#include <stop_token>
#include <rte_ether.h>
#include <unordered_map>
#include <array>
#include "infra/mempool.hpp"
#include "utils.hpp"
#include "protocol/arp.hpp"
#include "protocol/udp.hpp"
#include "protocol/tcp.hpp"
#include "protocol/icmp.hpp"

class Protocol{
private:
    RingBuffer*& ProtocolToBurst;
    RingBuffer*& BurstToPotocol;
    // std::byte ptoudp[sizeof(RingBuffer)];
    std::byte ptot[sizeof(RingBuffer)];
    // RingBuffer* ProtocolToUdp;
    RingBuffer* ProtocolToTcp;
public:

    Protocol(RingBuffer*& ptob, RingBuffer*& btop) : ProtocolToBurst(ptob), BurstToPotocol(btop){
        // ProtocolToUdp = new (&ptoudp) RingBuffer("Protocol to udp");
        ProtocolToTcp = new (&ptot) RingBuffer("protocol to tcp");
    }
    void destroy(){
        // ProtocolToUdp->~RingBuffer();
        ProtocolToTcp->~RingBuffer();
        std::cout << "Protocol destroy\n";
    }
    // RingBuffer*& get_ptou(){
    //     return ProtocolToUdp;
    // }
    RingBuffer*& get_ptot(){
        return ProtocolToTcp;
    }

    static int process(void* arg){
        // Protocol* self = static_cast<Protocol*>(arg);
        struct rte_mbuf* mbufs[Utils::burst_size];
        std::cout << "Protocol thread running \n";
        while (1){
            // uint64_t p1 = 0, p2 = 0;
            // uint64_t t_cur = rte_rdtsc();   

            Protocol* self = static_cast<Protocol*>(arg);
            unsigned rcvd = self->BurstToPotocol->sc_dequeue((void**)mbufs, Utils::burst_size, NULL);
            for (unsigned i = 0; i < rcvd; ++i) {
                // uint64_t t_prev = t_cur;          
                // t_cur = rte_rdtsc();
                struct rte_mbuf *m = mbufs[i];
                struct rte_ether_hdr* ehdr = rte_pktmbuf_mtod(m, struct rte_ether_hdr*);
                if (ehdr->ether_type == rte_cpu_to_be_16(RTE_ETHER_TYPE_ARP)){
                    struct rte_arp_hdr* ahdr = (struct rte_arp_hdr*)(ehdr + 1);
                    // Utils::print_ip(Utils::local_ip);
                    // Utils::print_ip(rte_be_to_cpu_32(ahdr->arp_data.arp_tip));
                    if (ahdr->arp_data.arp_tip == rte_cpu_to_be_32(Utils::local_ip)){
                        if (ahdr->arp_opcode == rte_cpu_to_be_16(RTE_ARP_OP_REQUEST)){
                            ARP::create_arp_reply(m);
                            Utils::SendPkg(m);
                        }else if(ahdr->arp_opcode == rte_cpu_to_be_16(RTE_ARP_OP_REPLY)){
                            uint32_t RecdIp = rte_cpu_to_le_32(ahdr->arp_data.arp_sip);
                            if (ARP::get_table_instance().count(RecdIp) == 0){
                                ARP::ArpTableValue entry{};
                                rte_memcpy(entry.hwaddr.data(), ahdr->arp_data.arp_sha.addr_bytes, RTE_ETHER_ADDR_LEN);
                                entry.type = ARP::Dynamic;
                                ARP::get_table_instance().insert(RecdIp, entry);
                                // Utils::print_ip(RecdIp);
                                // Utils::print_mac(entry.hwaddr.data());
                            }
                            rte_pktmbuf_free(m);
                        }
                    } 
                    continue;
                }
                
                // t_prev = t_cur;
                // t_cur = rte_rdtsc();
                // p1 += t_cur - t_prev; 

                if (ehdr->ether_type != rte_cpu_to_be_16(RTE_ETHER_TYPE_IPV4)) {
                    rte_pktmbuf_free(m);
                    continue;
                }
                struct rte_ipv4_hdr* iphdr = rte_pktmbuf_mtod_offset(m, rte_ipv4_hdr*, sizeof(struct rte_ether_hdr));
                if (iphdr->next_proto_id == IPPROTO_UDP) {
                    // self->ProtocolToUdp->sp_enqueue((void**)&m, 1, NULL);
                    continue;
                }else if (iphdr->next_proto_id == IPPROTO_TCP){
                    unsigned ret = self->ProtocolToTcp->sp_enqueue((void**)&m, 1, NULL);
                    if (ret == 0){
                        std::cout << "ProtocolToTcp enqueue failed\n";
                    }
                    continue;
                }else if (iphdr->next_proto_id == IPPROTO_ICMP){
                    struct rte_icmp_hdr* icmphdr = (struct rte_icmp_hdr*)(iphdr + 1);
                    if (icmphdr->icmp_type == RTE_ICMP_TYPE_ECHO_REQUEST){
                        ICMP::create_icmp_ping_reply(m);
                        Utils::SendPkg(m);
                        continue;
                    }
                }
                // t_prev = t_cur;
                // t_cur = rte_rdtsc();
                // p2 += t_cur - t_prev; 
            }
            // if (p1 != 0 || p2 != 0){
            //     std::cout << "p1: " << p1 << "\n";
            //     std::cout << "p2: " << p2 << "\n";
            // }
        }
        std::cout << "Protocol quit\n";
        return 0;
    }
};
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
    std::byte ptoudp[sizeof(RingBuffer)];
    std::byte ptot[sizeof(RingBuffer)];
    RingBuffer* ProtocolToUdp;
    RingBuffer* ProtocolToTcp;
public:
    Protocol(RingBuffer*& ptob, RingBuffer*& btop) : ProtocolToBurst(ptob), BurstToPotocol(btop){
        ProtocolToUdp = new (&ptoudp) RingBuffer("Protocol to udp");
        ProtocolToTcp = new (&ptot) RingBuffer("protocol to udp");
    }
    void destroy(){
        ProtocolToUdp->~RingBuffer();
        ProtocolToTcp->~RingBuffer();
        std::cout << "Protocol destroy\n";
    }
    RingBuffer*& get_ptou(){
        return ProtocolToUdp;
    }
    RingBuffer*& get_ptot(){
        return ProtocolToTcp;
    }

    static int process(void* arg){
        // Protocol* self = static_cast<Protocol*>(arg);
        struct rte_mbuf* mbufs[Utils::burst_size];
        std::cout << "Protocol thread running \n";
        while (!Utils::ProtocolLoop.get_token().stop_requested()){
            // std::cout << "Protocol thread running \n";
            Protocol* self = static_cast<Protocol*>(arg);
            unsigned rcvd = self->BurstToPotocol->sc_dequeue((void**)mbufs, Utils::burst_size, NULL);
            
            for (unsigned i = 0; i < rcvd; ++i) {
                    struct rte_mbuf *m = mbufs[i];
                    struct rte_ether_hdr* ehdr = rte_pktmbuf_mtod(m, struct rte_ether_hdr*);
                    if (ehdr->ether_type == rte_cpu_to_be_16(RTE_ETHER_TYPE_ARP)){
                        struct rte_arp_hdr* ahdr = (struct rte_arp_hdr*)(ehdr + 1);
                        if (ahdr->arp_data.arp_tip == rte_cpu_to_be_32(Utils::local_ip)){
                            if (ahdr->arp_opcode == rte_cpu_to_be_16(RTE_ARP_OP_REQUEST)){
                                ARP::create_arp_reply(m);
                                Utils::SendPkg(m);
                            }else if(ahdr->arp_opcode == rte_cpu_to_be_16(RTE_ARP_OP_REPLY)){
                                uint32_t RecdIp = rte_cpu_to_le_32(ahdr->arp_data.arp_sip);
                                ARP::get_spin().lock();
                                if (ARP::get_table_instance().count(RecdIp) == 0){
                                    ARP::ArpTableValue& entry = ARP::get_table_instance()[RecdIp];
                                    rte_memcpy(entry.hwaddr.data(), ahdr->arp_data.arp_sha.addr_bytes, RTE_ETHER_ADDR_LEN);
                                    entry.type = ARP::Dynamic;
                                    // Utils::print_ip(RecdIp);
                                    // Utils::print_mac(entry.hwaddr.data());
                                }
                                ARP::get_spin().unlock();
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
                        continue;
                    }else if (iphdr->next_proto_id == IPPROTO_TCP){
                        // std::cout << "222\n";
                        self->ProtocolToTcp->sp_enqueue((void**)&m, 1, NULL);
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

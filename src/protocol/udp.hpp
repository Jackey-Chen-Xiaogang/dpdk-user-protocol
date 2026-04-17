#pragma once
#include "../utils.hpp"
#include "../infra/ringbuffer.hpp"
#include "../posix/fd.hpp"
#include "../posix/socket.hpp"
#include <memory>

class UDP{
private:
    RingBuffer*& ProtocolToUdp;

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
        // printf("dst_port:%d\n", rte_cpu_to_le_16(udphdr->dst_port));
        // printf("src_port:%d\n", rte_cpu_to_le_16(udphdr->src_port));

        udphdr->dgram_cksum = 0;
        udphdr->dgram_cksum = rte_ipv4_udptcp_cksum(iphdr, udphdr);
    }
    #pragma GCC diagnostic pop


public:
    UDP(RingBuffer*& ptoudp) : ProtocolToUdp(ptoudp){}
    static int launch(void* arg){
        std::cout << "UDP launch\n";
        UDP* self = static_cast<UDP*>(arg);
        struct rte_mbuf* mbufs[Utils::burst_size];
        while (!Utils::UDPLoop.get_token().stop_requested()){
            int rcvd = self->ProtocolToUdp->sc_dequeue((void**)mbufs, Utils::burst_size, NULL);
            for (int i = 0; i < rcvd; ++i){
                struct rte_mbuf* m = mbufs[i];
                self->swap_eth_ip_udp(m);
                struct rte_udp_hdr* uhdr = rte_pktmbuf_mtod_offset(m, struct rte_udp_hdr*, sizeof(rte_ether_hdr) + sizeof(rte_ipv4_hdr));
                // uint16_t tarport = rte_cpu_to_le_16(uhdr->dst_port);
                // uint32_t tarip = rte_cpu_to_le_32(iphdr->dst_addr);
                uint16_t srcport = rte_cpu_to_le_16(uhdr->src_port);
                // uint32_t srcip = rte_cpu_to_le_32(uhdr->src_port);
                int fd;
                if (Utils::get_udp_map().count(srcport)){
                    fd = Utils::get_udp_map()[srcport];
                }else{
                    rte_pktmbuf_free(m);
                    continue;
                }
                std::shared_ptr<void> ptr = FileDescriptor::get_instance().get_info(fd);
                TcpSocket* socket = (TcpSocket*)ptr.get();
                socket->rcvbuf->sp_enqueue((void**)&m, 1, NULL);
            }
        }
        std::cout << "UDP quit\n";
        Utils::ProtocolLoop.request_stop();
        return 0;
    }
};
#include "timer.hpp"
#include "../posix/fd.hpp"
#include "../posix/socket.hpp"
#include "../protocol/tcp.hpp"
#include <memory>

void TcpResendTimer::tcp_resend(){
    if (head == nullptr){
        int n = ring.sc_dequeue((void**)&head, 1, nullptr);
        if (n == 0){
            return;
        }
    }
    struct rte_ether_hdr* ethdr = rte_pktmbuf_mtod(head, struct rte_ether_hdr*);
    struct rte_ipv4_hdr* iphdr = (struct rte_ipv4_hdr*)(ethdr + 1);
    struct rte_tcp_hdr* tcphdr = (struct rte_tcp_hdr*)(iphdr + 1);
    uint16_t tarport = ntohs(tcphdr->dst_port);
    uint32_t tarip = ntohl(iphdr->dst_addr);
    uint16_t srcport = ntohs(tcphdr->src_port);
    uint32_t srcip = ntohl(iphdr->src_addr);

    uint16_t payloadlen = (uint16_t)(rte_be_to_cpu_16(iphdr->total_length) - (uint16_t)((tcphdr->data_off >> 4) * 4u));

    int fd = Utils::get_tcp_map()[{srcip, srcport, tarip, tarport}];
    if (fd <= 0){
        rte_pktmbuf_free(head);
        return;
    }
    std::shared_ptr<void> ptr = FileDescriptor::get_instance().get_info(fd);
    TcpSocket* socket = (TcpSocket*)ptr.get();

    if (++socket->unreply_cnt == 5){
        socket->AliveTimer.stop();
        socket->ResendTimer.stop();
        FileDescriptor::get_instance().erase(fd);
        return;
    }

    if (socket->peer_rx_win << socket->op.windowscale < payloadlen){
        return;
    }
    socket->WindowTimer.stop();

    Utils::SendPkg(head);
}

void TcpAliveTimer::alive_cb(TcpSocket* socket){
    if (socket->tarip == 0){
        return;
    }
    if (++socket->unreply_cnt == 5){
        Utils::get_tcp_map().erase({socket->srcip, socket->srcip, socket->tarip, socket->tarport});
        FileDescriptor::get_instance().erase(socket->fd);
        stop();
        return;
    }
    struct rte_mbuf* m = TCP::encode_packet(socket, RTE_TCP_ACK_FLAG, -1);
    Utils::SendPkg(m);
}

void TcpAliveTimer::reset(){
    uint64_t hz = rte_get_timer_hz();
    unsigned lcore_id = rte_lcore_id();
    if (rte_timer_reset(&timer, hz*30, PERIODICAL, lcore_id, dpdk_timer_cb, this) < 0){
        std::cout << "reset failed\n";
    }
}

TcpAliveTimer::~TcpAliveTimer(){
    stop();
}

void TcpClosingTimer::closed_cb(TcpSocket* socket){
    Utils::get_tcp_map().erase({socket->srcip, socket->srcport, socket->tarip, socket->tarport});
    FileDescriptor::get_instance().erase(socket->fd);
    return;
}

void TcpClosingTimer::reset(){
    // std::cout << "call closing reset\n";
    uint64_t hz = rte_get_timer_hz();
    unsigned lcore_id = rte_lcore_id();
    if (rte_timer_reset(&timer, hz, SINGLE, lcore_id, dpdk_timer_cb, this) < 0){
        std::cout << "reset failed\n";
    }
}

void TcpWindowTimer::window_cb(TcpSocket* socket){
    if (socket->tarip == 0){
        return;
    }
    struct rte_mbuf* m = TCP::encode_packet(socket, RTE_TCP_ACK_FLAG, 0);
    Utils::SendPkg(m);
    return;
}

void TcpWindowTimer::reset(){
    uint64_t hz = rte_get_timer_hz();
    if (rte_timer_reset(&timer, hz, PERIODICAL, Utils::tcpcore, dpdk_timer_cb, this) < 0){
        std::cout << "reset failed\n";
    }
}

void TcpWindowTimer::stop(){
    rte_timer_stop_sync(&timer);
}
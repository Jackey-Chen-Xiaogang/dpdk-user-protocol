#pragma once
#include "../utils.hpp"
#include "arp.hpp"
#include "../infra/timer.hpp"
#include "../posix/socket.hpp"
#include "../posix/fd.hpp"
#include "../posix/epoll.hpp"
#include <memory>

class TCP{
private:
    uint16_t get_ipid(){
        static uint16_t ipid = 32231;
        return ipid++;
    }

    RingBuffer*& ProtocolToTcp;
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Waddress-of-packed-member"
    void swap_eth_ip_tcp(struct rte_mbuf* m) {
        struct rte_ether_hdr* ehdr = rte_pktmbuf_mtod(m, struct rte_ether_hdr*);
        Utils::swap<uint8_t, RTE_ETHER_ADDR_LEN>(ehdr->src_addr.addr_bytes, ehdr->dst_addr.addr_bytes);

        struct rte_ipv4_hdr* iphdr = (struct rte_ipv4_hdr*)(ehdr + 1);
        Utils::swap(&iphdr->src_addr, &iphdr->dst_addr);

        iphdr->hdr_checksum = 0;
        iphdr->hdr_checksum = rte_ipv4_cksum(iphdr);

        struct rte_tcp_hdr* tcphdr = (struct rte_tcp_hdr*)(iphdr + 1);
        Utils::swap(&tcphdr->src_port, &tcphdr->dst_port);
        // iphdr->packet_id = rte_cpu_to_be_16(get_ipid());
        // printf("dst_port:%d\n", rte_be_to_cpu_16(udphdr->dst_port));
        // printf("src_port:%d\n", rte_be_to_cpu_16(udphdr->src_port));

        // tcphdr-> = 0;
        // tcphdr->dgram_cksum = rte_ipv4_udptcp_cksum(iphdr, udphdr);
    }
    #pragma GCC diagnostic pop

    int new_connection(int listen_fd, struct rte_mbuf* m){

        struct rte_ether_hdr* ethdr = rte_pktmbuf_mtod(m, struct rte_ether_hdr*);
        struct rte_ipv4_hdr* iphdr = (struct rte_ipv4_hdr*)(ethdr + 1);
        struct rte_tcp_hdr* tcphdr = (struct rte_tcp_hdr*)(iphdr + 1);

        uint32_t src_ip = rte_be_to_cpu_32(iphdr->src_addr);
        uint32_t dst_ip = rte_be_to_cpu_32(iphdr->dst_addr);
        uint16_t src_port = rte_be_to_cpu_16(tcphdr->src_port);
        uint16_t dst_port = rte_be_to_cpu_16(tcphdr->dst_port);

        if (!(tcphdr->tcp_flags & RTE_TCP_SYN_FLAG)) return -1;

        TcpSocket* new_sock = TcpSocket::get_tcp_socket(src_ip, src_port, dst_ip, dst_port);
        int fd = FileDescriptor::get_instance().get_fd();
        new_sock->fd = fd;
        new_sock->srcip = src_ip;    
        new_sock->srcport = src_port;
        new_sock->tarip = dst_ip;   
        new_sock->tarport = dst_port;
        new_sock->protocol = IPPROTO_TCP;
        new_sock->sent_seq = 0;  
        new_sock->recv_ack = rte_be_to_cpu_32(tcphdr->sent_seq) + 1;
        new_sock->peer_rx_win = rte_be_to_cpu_16(tcphdr->rx_win); 
        new_sock->tcp_status = SYN_SENT;
        new_sock->listen_fd = listen_fd;
        new_sock->packet_id = rte_be_to_cpu_16(iphdr->packet_id);

        if (new_sock->op.add_option((char*)(tcphdr + 1), tcphdr->data_off*4 - 20) < 0){
            std::cout << "unqualified op\n";
            return -1;
        }
        new_sock->rx_win = (uint16_t)(65500 / (1 << new_sock->op.windowscale)); 

        tcphdr->sent_seq = rte_cpu_to_be_32(new_sock->sent_seq);  
        tcphdr->recv_ack = rte_cpu_to_be_32(new_sock->recv_ack);    
        tcphdr->tcp_flags = RTE_TCP_SYN_FLAG | RTE_TCP_ACK_FLAG; 
        tcphdr->rx_win = rte_cpu_to_be_16(new_sock->rx_win); 
        tcphdr->cksum = 0;
        tcphdr->tcp_urp = 0;
        ++new_sock->sent_seq;

        FileDescriptor::get_instance().insert(fd, (void*)new_sock);           
        Utils::get_tcp_map()[{src_ip, src_port, dst_ip, dst_port}] = fd;

        new_sock->ResendTimer.add(m);
        return fd;
    }

    void handle_sent(int fd){
        int *newfd = (int*)rte_malloc("listen fd", sizeof(int), 0);
        *newfd = fd;
        SharedPtr<void> ptr = FileDescriptor::get_instance().get_info(fd);
        TcpSocket* socket = (TcpSocket*)ptr.get();

        int listenfd = socket->listen_fd;
        socket->tcp_status = ESTABLISHED;
        get_connected_list()[listenfd].sp_enqueue((void**)&newfd, 1, nullptr);
        // std::cout << listenfd << "\n";
        std::atomic_thread_fence(std::memory_order_seq_cst);  
        callback(listenfd, Fd::READY);
    }

    int handle_established(int fd, struct rte_mbuf* m){
        struct rte_ipv4_hdr* iphdr = rte_pktmbuf_mtod_offset(m, struct rte_ipv4_hdr*, sizeof(rte_ether_hdr));
        struct rte_tcp_hdr* tcphdr = rte_pktmbuf_mtod_offset(m, struct rte_tcp_hdr*, sizeof(rte_ether_hdr) + sizeof(rte_ipv4_hdr));
        SharedPtr<void> ptr = FileDescriptor::get_instance().get_info(fd);
        TcpSocket* socket = (TcpSocket*)ptr.get();
        uint16_t tcplen = (uint16_t)(rte_be_to_cpu_16(iphdr->total_length) - sizeof(struct rte_ipv4_hdr));
        uint8_t hdrlen = tcphdr->data_off >> 4u;
        uint16_t payloadlen = (uint16_t)(tcplen - hdrlen * 4u);
        
        if (tcphdr->tcp_flags == (uint8_t)16){
            // std::cout << "recv ack\n";
            return -1;
        }

        if (tcphdr->tcp_flags & RTE_TCP_SYN_FLAG){
            std::cout << "SYN Flag in established status\n";
            return -1;
        }
        if (tcphdr->tcp_flags & RTE_TCP_PSH_FLAG){
            if (payloadlen > 0){
                if(socket->recv_ack < rte_be_to_cpu_32(tcphdr->sent_seq)){
                    uint8_t* payload = (uint8_t*)tcphdr + hdrlen * 4;
                    TcpMsg* msg = (TcpMsg*)rte_malloc("tcpmsg", sizeof(TcpMsg), 0);
                    new (msg) TcpMsg((char*)payload, payloadlen);
                    socket->recdmap.insert(rte_be_to_cpu_32(tcphdr->sent_seq), msg);
                }else if(socket->recv_ack == rte_be_to_cpu_32(tcphdr->sent_seq)){
                    uint8_t* payload = (uint8_t*)tcphdr + hdrlen * 4;
                    TcpMsg* msg = (TcpMsg*)rte_malloc("tcpmsg", sizeof(TcpMsg), 0);
                    new (msg) TcpMsg((char*)payload, payloadlen);
                    if (msg == nullptr){
                        assert(0);
                    }
                    if (socket->rcvbuf->ring == nullptr){
                        assert(0);
                    }
                    socket->rcvbuf->sp_enqueue((void**)&msg, 1, nullptr);
                    socket->recv_ack += payloadlen;
                    // std::cout << msg->msg << "\n";
                    msg = nullptr;
                    while ((msg = socket->recdmap.get(socket->recv_ack).value_or(nullptr)) != nullptr){
                        socket->rcvbuf->sp_enqueue((void**)&msg, 1, nullptr);
                        socket->recdmap.erase(socket->recv_ack);
                        socket->recv_ack += msg->len;
                    }
                    // std::atomic_thread_fence(std::memory_order_seq_cst);
                    callback(fd, Fd::READY);
                }else if (socket->recv_ack > rte_be_to_cpu_32(tcphdr->sent_seq)){
                    
                }
                tcphdr->tcp_flags = RTE_TCP_ACK_FLAG;
                iphdr->total_length = rte_cpu_to_be_16((uint16_t)(rte_be_to_cpu_16(iphdr->total_length) - payloadlen));
                m->buf_len -= payloadlen;
                m->data_len -= payloadlen;
            }else{
                std::cout << "PUSH flag with no payload\n";
                return -1;
            }
        }
        socket->peer_rx_win = static_cast<uint16_t>(rte_be_to_cpu_16(tcphdr->rx_win) << socket->op.windowscale);

        if (tcphdr->tcp_flags & RTE_TCP_FIN_FLAG){
            std::cout << "recv fin flag " << socket->fd << "\n";
            socket->tcp_status = CLOSE_WAIT;
            ++socket->recv_ack;
            tcphdr->tcp_flags = RTE_TCP_ACK_FLAG;
        }
        tcphdr->recv_ack = rte_cpu_to_be_32(socket->recv_ack);
        // std::cout << socket->recv_ack << "\n";
        tcphdr->sent_seq = rte_cpu_to_be_32(socket->sent_seq);
        iphdr->packet_id = rte_cpu_to_be_16(++socket->packet_id);
        // std::cout << socket->rx_win << "\n";
        tcphdr->rx_win = rte_cpu_to_be_16(socket->rx_win);
        if (socket->op.timestamp == true){
            socket->op.add_timestamp((char*)(tcphdr + 1));
        }

        iphdr->hdr_checksum = 0;
        iphdr->hdr_checksum = rte_ipv4_cksum(iphdr);
        tcphdr->cksum = 0;
        tcphdr->cksum = rte_ipv4_udptcp_cksum(iphdr, tcphdr);
        return 0;
    }

    int handle_finwait1(int fd, struct rte_mbuf* m){
        struct rte_ipv4_hdr* iphdr = rte_pktmbuf_mtod_offset(m, struct rte_ipv4_hdr*, sizeof(rte_ether_hdr));
        struct rte_tcp_hdr* tcphdr = rte_pktmbuf_mtod_offset(m, struct rte_tcp_hdr*, sizeof(rte_ether_hdr) + sizeof(rte_ipv4_hdr));
        SharedPtr<void> ptr = FileDescriptor::get_instance().get_info(fd);
        TcpSocket* socket = (TcpSocket*)ptr.get();
        std::cout << (int)tcphdr->tcp_flags << "\n";
        if (socket->recv_ack != rte_be_to_cpu_32(tcphdr->sent_seq)){
            // std::cout << socket->recv_ack << " " << rte_be_to_cpu_32(tcphdr->sent_seq) << "\n";
            std::cout << "duplicated pak in fnwait1\n";
            return -1;
        }

        if (tcphdr->tcp_flags & RTE_TCP_FIN_FLAG){
            ++socket->recv_ack;
            std::cout << "recv fin in fnwait1\n";
            socket->tcp_status = CLOSE_WAIT;
            socket->ClosingTimer.reset();
            tcphdr->tcp_flags = RTE_TCP_ACK_FLAG;
            tcphdr->recv_ack = rte_cpu_to_be_32(socket->recv_ack);
            tcphdr->sent_seq = rte_cpu_to_be_32(socket->sent_seq);
            if (socket->op.timestamp == true){
                socket->op.add_timestamp((char*)(tcphdr + 1));
            }
            ++socket->sent_seq;
            socket->ClosingTimer.reset();

            iphdr->hdr_checksum = 0;
            iphdr->hdr_checksum = rte_ipv4_cksum(iphdr);

            tcphdr->cksum = 0;
            tcphdr->cksum = rte_ipv4_udptcp_cksum(iphdr, tcphdr);
            return 0;
        }
        if (tcphdr->tcp_flags & RTE_TCP_ACK_FLAG){
            socket->tcp_status = FIN_WAIT_2;
            return -1;
        }
        return -1;
    }

    void handle_closing(int fd, struct rte_mbuf* m){
        struct rte_tcp_hdr* tcphdr = rte_pktmbuf_mtod_offset(m, struct rte_tcp_hdr*, sizeof(rte_ether_hdr) + sizeof(rte_ipv4_hdr));
        SharedPtr<void> ptr = FileDescriptor::get_instance().get_info(fd);
        TcpSocket* socket = (TcpSocket*)ptr.get();

        if (socket->recv_ack != rte_be_to_cpu_32(tcphdr->sent_seq)){
            std::cout << "duplicated pak in closing\n";
            return;
        }

        if (tcphdr->tcp_flags & RTE_TCP_ACK_FLAG){
            Utils::get_tcp_map().erase({socket->srcip, socket->srcport, socket->tarip, socket->tarport});
            return;
        }
    }

    int handle_finwait2(int fd, struct rte_mbuf* m){
        struct rte_ipv4_hdr* iphdr = rte_pktmbuf_mtod_offset(m, struct rte_ipv4_hdr*, sizeof(rte_ether_hdr));
        struct rte_tcp_hdr* tcphdr = rte_pktmbuf_mtod_offset(m, struct rte_tcp_hdr*, sizeof(rte_ether_hdr) + sizeof(rte_ipv4_hdr));
        SharedPtr<void> ptr = FileDescriptor::get_instance().get_info(fd);
        TcpSocket* socket = (TcpSocket*)ptr.get();

        if (socket->recv_ack != rte_be_to_cpu_32(tcphdr->sent_seq)){
            std::cout << "duplicated pak in fnwait2\n";
            return -1;
        }

        if (tcphdr->tcp_flags & RTE_TCP_FIN_FLAG){
            ++socket->recv_ack;
            socket->tcp_status = CLOSE_WAIT;
            socket->ClosingTimer.reset();

            tcphdr->sent_seq = rte_cpu_to_be_32(socket->sent_seq);
            tcphdr->recv_ack = rte_cpu_to_be_32(socket->recv_ack);
            tcphdr->tcp_flags = RTE_TCP_ACK_FLAG;

            if (socket->op.timestamp == true){
                socket->op.add_timestamp((char*)(tcphdr + 1));
            }

            iphdr->hdr_checksum = 0;
            iphdr->hdr_checksum = rte_ipv4_cksum(iphdr);

            tcphdr->cksum = 0;
            tcphdr->cksum = rte_ipv4_udptcp_cksum(iphdr, tcphdr);

        }
        return 0;
    }

    int handle_rcvd(int fd, struct rte_mbuf* m){
        struct rte_ipv4_hdr* iphdr = rte_pktmbuf_mtod_offset(m, struct rte_ipv4_hdr*, sizeof(rte_ether_hdr));
        struct rte_tcp_hdr* tcphdr = rte_pktmbuf_mtod_offset(m, struct rte_tcp_hdr*, sizeof(rte_ether_hdr) + sizeof(rte_ipv4_hdr));
        SharedPtr<void> ptr = FileDescriptor::get_instance().get_info(fd);
        TcpSocket* socket = (TcpSocket*)ptr.get();

        if (!(tcphdr->tcp_flags & RTE_TCP_SYN_FLAG)){
            std::cout << "drop at rcvd\n";
            return -1;
        }

        socket->recv_ack = rte_be_to_cpu_32(tcphdr->sent_seq) + 1;
        tcphdr->tcp_flags = RTE_TCP_ACK_FLAG;

        tcphdr->sent_seq = rte_cpu_to_be_32(socket->sent_seq);
        tcphdr->recv_ack = rte_cpu_to_be_32(socket->recv_ack);
        iphdr->hdr_checksum = 0;
        iphdr->hdr_checksum = rte_ipv4_cksum(iphdr);

        tcphdr->cksum = 0;
        tcphdr->cksum = rte_ipv4_udptcp_cksum(iphdr, tcphdr);


        return 0;
    }

    int handle_closewait(int fd, struct rte_mbuf* m){
        struct rte_ipv4_hdr* iphdr = rte_pktmbuf_mtod_offset(m, struct rte_ipv4_hdr*, sizeof(rte_ether_hdr));
        struct rte_tcp_hdr* tcphdr = rte_pktmbuf_mtod_offset(m, struct rte_tcp_hdr*, sizeof(rte_ether_hdr) + sizeof(rte_ipv4_hdr));
        SharedPtr<void> ptr = FileDescriptor::get_instance().get_info(fd);
        TcpSocket* socket = (TcpSocket*)ptr.get();
        if (!(tcphdr->tcp_flags & RTE_TCP_FIN_FLAG) || rte_be_to_cpu_32(tcphdr->sent_seq) != socket->recv_ack - 1){
            // std::cout << "drop at closewait\n";
            return -1;
        }
        tcphdr->tcp_flags = RTE_TCP_ACK_FLAG;

        tcphdr->sent_seq = rte_cpu_to_be_32(socket->sent_seq);
        tcphdr->recv_ack = rte_cpu_to_be_32(socket->recv_ack);
        iphdr->hdr_checksum = 0;
        iphdr->hdr_checksum = rte_ipv4_cksum(iphdr);

        tcphdr->cksum = 0;
        tcphdr->cksum = rte_ipv4_udptcp_cksum(iphdr, tcphdr);
        return 0;
    }

    Timer<200000000> timer;
public:
    static void init_callback_map() {
        if (rte_eal_process_type() != RTE_PROC_PRIMARY) {
            assert(!"init_callback_map should only be called by primary process");
        }
        const rte_memzone *mz = rte_memzone_reserve("callback_map",
                                                    sizeof(SafeMap<int, int>),
                                                    rte_socket_id(), 0);
        if (mz == nullptr) {
            assert(!"init_callback_map: rte_memzone_reserve failed");
        }
        new (mz->addr) SafeMap<int, int>("call back map");
        // std::cout << mz->addr << "\n";
    }

    static SafeMap<int, int>& get_callback_map() {
        static SafeMap<int, int>* map = []() -> SafeMap<int, int>* {
            const rte_memzone *mz = rte_memzone_lookup("callback_map");
            if (mz == nullptr) {
                assert(!"callback_map memzone not found. Call init_callback_map() in primary first.");
            }
            return static_cast<SafeMap<int, int>*>(mz->addr);
        }();
        // std::cout << map << "\n";
        return *map;
    }
    void callback(int fd, uint8_t status){
        SharedPtr<void> ptr = FileDescriptor::get_instance().get_info(fd);
        TcpSocket* socket = (TcpSocket*)ptr.get();
        socket->status = status;
        auto epfd = get_callback_map().get(fd);
        if (epfd.has_value()){
            SharedPtr<void> ptr = FileDescriptor::get_instance().get_info(epfd.value());
            Epoll* epl = (Epoll*)ptr.get();
            if (epl == nullptr){
                assert(!"get null epoll");
            }
            epl->callback(fd);
        }else{
            // SharedPtr<void> ptr sock = FileDescriptor::get_instance().get_info(fd);
            // TcpSocket* socket = (TcpSocket*)sock.get();
            // std::cout << "fail callback: " << fd << " status: " << (int)socket->status << "\n";
        }
    }

    static struct rte_mbuf* encode_packet(TcpSocket* sock){
        struct rte_mbuf* m = DPDKMempool::get_instance().alloc();

        m->data_len = sizeof(struct rte_ether_hdr) + sizeof(struct rte_ipv4_hdr) + sizeof(struct rte_tcp_hdr);
        m->buf_len = sizeof(struct rte_ether_hdr) + sizeof(struct rte_ipv4_hdr) + sizeof(struct rte_tcp_hdr);

        struct rte_ether_hdr* ethdr = rte_pktmbuf_mtod(m, struct rte_ether_hdr*);
        struct rte_ipv4_hdr* iphdr = (struct rte_ipv4_hdr*)(ethdr + 1);
        struct rte_tcp_hdr* tcphdr = (struct rte_tcp_hdr*)(iphdr + 1);
        ethdr->ether_type = rte_cpu_to_be_16(RTE_ETHER_TYPE_IPV4);
        rte_memcpy(ethdr->src_addr.addr_bytes, Utils::local_mac, RTE_ETHER_ADDR_LEN);

        auto value = ARP::get_table_instance().get(sock->tarip);
        while (value == std::nullopt){
            sleep(0);
            value = ARP::get_table_instance().get(sock->tarip);
        }
        uint8_t* dst = value.value().hwaddr.data();
        rte_memcpy(ethdr->dst_addr.addr_bytes, dst, RTE_ETHER_ADDR_LEN);
        iphdr->packet_id = rte_cpu_to_be_16(++sock->packet_id);
        iphdr->dst_addr = rte_cpu_to_be_32(sock->tarip);
        iphdr->src_addr = rte_cpu_to_be_32(sock->srcip);
        iphdr->next_proto_id = IPPROTO_TCP;
        iphdr->time_to_live = 64;
        iphdr->ihl = 5;
        iphdr->total_length = rte_cpu_to_be_16(sizeof(struct rte_ipv4_hdr) + sizeof(struct rte_tcp_hdr) + 12);
        iphdr->version = 4;
        iphdr->type_of_service = 0;
        iphdr->fragment_offset = rte_cpu_to_be_16(0x4000);

        tcphdr->dst_port = rte_cpu_to_be_16(sock->tarport);
        tcphdr->src_port = rte_cpu_to_be_16(sock->srcport);
        tcphdr->rx_win = rte_cpu_to_be_16(sock->rx_win);
        tcphdr->sent_seq = rte_cpu_to_be_32(sock->sent_seq);
        tcphdr->recv_ack = rte_cpu_to_be_32(sock->recv_ack);
        tcphdr->tcp_flags = RTE_TCP_FIN_FLAG | RTE_TCP_ACK_FLAG;
        tcphdr->tcp_urp = 0;
        tcphdr->data_off = 0X50;
        
        if (sock->op.timestamp == true){
            sock->op.encode_timestamp((char*)(tcphdr + 1));
            tcphdr->data_off += 0x30;
            m->data_len += 12;
            m->buf_len += 12;
        }

        iphdr->hdr_checksum = 0;
        iphdr->hdr_checksum = rte_ipv4_cksum(iphdr);
        tcphdr->cksum = 0;
        tcphdr->cksum = rte_ipv4_udptcp_cksum(iphdr, tcphdr);

        return m;
    }

    static struct rte_mbuf* encode_packet(TcpSocket* sock, uint8_t flag, int offset = 0){
        struct rte_mbuf* m = DPDKMempool::get_instance().alloc();
        struct rte_ether_hdr* ethdr = rte_pktmbuf_mtod(m, struct rte_ether_hdr*);
        struct rte_ipv4_hdr* iphdr = (struct rte_ipv4_hdr*)(ethdr + 1);
        struct rte_tcp_hdr* tcphdr = (struct rte_tcp_hdr*)(iphdr + 1);
        ethdr->ether_type = rte_cpu_to_be_16(RTE_ETHER_TYPE_IPV4);
        rte_memcpy(ethdr->src_addr.addr_bytes, Utils::local_mac, RTE_ETHER_ADDR_LEN);
        if (ARP::get_table_instance().count(sock->tarip) == 0){
            struct rte_mbuf* m = DPDKMempool::get_instance().alloc();
            ARP::create_arp_broadcast_request(m, sock->srcip, sock->tarip);
            Utils::SendPkg(m);
        }
        // std::cout << "222\n";
        // std::cout << sock->srcip << " " << sock->tarip << "\n";
        while(1){
            if (ARP::get_table_instance().count(sock->tarip) == 0){
                sleep(0);
            }else{
                break;
            }
        }
        auto value = ARP::get_table_instance().get(sock->tarip);
        while (value == std::nullopt){
            value = ARP::get_table_instance().get(sock->tarip);
        }
        uint8_t* dst = value.value().hwaddr.data();

        rte_memcpy(ethdr->dst_addr.addr_bytes, dst, RTE_ETHER_ADDR_LEN);
        iphdr->packet_id = rte_cpu_to_be_16(++sock->packet_id);
        iphdr->dst_addr = rte_cpu_to_be_32(sock->tarip);
        iphdr->src_addr = rte_cpu_to_be_32(sock->srcip);
        iphdr->next_proto_id = IPPROTO_TCP;
        iphdr->time_to_live = 64;
        iphdr->ihl = 5;
        iphdr->total_length = rte_cpu_to_be_16(sizeof(struct rte_ipv4_hdr) + sizeof(struct rte_tcp_hdr));
        iphdr->version = 4;
        iphdr->type_of_service = 0;
        iphdr->fragment_offset = rte_cpu_to_be_16(0x4000);

        tcphdr->dst_port = rte_cpu_to_be_16(sock->tarport);
        tcphdr->src_port = rte_cpu_to_be_16(sock->srcport);
        tcphdr->rx_win = rte_cpu_to_be_16(sock->rx_win);
        tcphdr->sent_seq = rte_cpu_to_be_32(sock->sent_seq + offset);
        tcphdr->recv_ack = rte_cpu_to_be_32(sock->recv_ack);
        tcphdr->tcp_flags = flag;
        tcphdr->tcp_urp = 0;
        tcphdr->data_off = 0X50;

        iphdr->hdr_checksum = 0;
        iphdr->hdr_checksum = rte_ipv4_cksum(iphdr);
        tcphdr->cksum = 0;
        tcphdr->cksum = rte_ipv4_udptcp_cksum(iphdr, tcphdr);

        m->data_len = sizeof(struct rte_ether_hdr) + sizeof(struct rte_ipv4_hdr) + sizeof(struct rte_tcp_hdr);
        m->buf_len = sizeof(struct rte_ether_hdr) + sizeof(struct rte_ipv4_hdr) + sizeof(struct rte_tcp_hdr);

        return m;
    }


    static struct rte_mbuf* encode_packet(TcpSocket* sock, const std::string_view& str){

        struct rte_mbuf* m = DPDKMempool::get_instance().alloc();

        m->data_len = static_cast<uint16_t>(sizeof(struct rte_ether_hdr) + sizeof(struct rte_ipv4_hdr) + sizeof(struct rte_tcp_hdr) + str.size());
        m->buf_len = static_cast<uint16_t>(sizeof(struct rte_ether_hdr) + sizeof(struct rte_ipv4_hdr) + sizeof(struct rte_tcp_hdr) + str.size());

        struct rte_ether_hdr* ethdr = rte_pktmbuf_mtod(m, struct rte_ether_hdr*);
        struct rte_ipv4_hdr* iphdr = (struct rte_ipv4_hdr*)(ethdr + 1);
        struct rte_tcp_hdr* tcphdr = (struct rte_tcp_hdr*)(iphdr + 1);
        ethdr->ether_type = rte_cpu_to_be_16(RTE_ETHER_TYPE_IPV4);
        rte_memcpy(ethdr->src_addr.addr_bytes, Utils::local_mac, RTE_ETHER_ADDR_LEN);
        
        auto value = ARP::get_table_instance().get(sock->tarip);
        while(value == std::nullopt){
            sleep(0);
            value = ARP::get_table_instance().get(sock->tarip);
        }
        uint8_t* dst = value.value().hwaddr.data();
        // Utils::print_mac(dst);
        rte_memcpy(ethdr->dst_addr.addr_bytes, dst, RTE_ETHER_ADDR_LEN);
        iphdr->packet_id = rte_cpu_to_be_16(++sock->packet_id);
        iphdr->dst_addr = rte_cpu_to_be_32(sock->tarip);
        iphdr->src_addr = rte_cpu_to_be_32(sock->srcip);
        iphdr->next_proto_id = IPPROTO_TCP;
        iphdr->time_to_live = 64;
        iphdr->ihl = 5;
        iphdr->total_length = rte_cpu_to_be_16(
            static_cast<uint16_t>(
                sizeof(rte_ipv4_hdr) + sizeof(rte_tcp_hdr) + str.size()
            )
        );
        iphdr->version = 4;
        iphdr->type_of_service = 0;
        iphdr->fragment_offset = rte_cpu_to_be_16(0x4000);

        tcphdr->dst_port = rte_cpu_to_be_16(sock->tarport);
        tcphdr->src_port = rte_cpu_to_be_16(sock->srcport);
        tcphdr->rx_win = rte_cpu_to_be_16(sock->rx_win);
        tcphdr->sent_seq = rte_cpu_to_be_32(sock->sent_seq);
        tcphdr->recv_ack = rte_cpu_to_be_32(sock->recv_ack);
        tcphdr->tcp_flags = RTE_TCP_PSH_FLAG | RTE_TCP_ACK_FLAG;
        tcphdr->tcp_urp = 0;
        tcphdr->data_off = 0X50;
        
        if (sock->op.timestamp == true){
            sock->op.encode_timestamp((char*)(tcphdr + 1));
            tcphdr->data_off = 0x80;
            iphdr->total_length = rte_cpu_to_be_16(rte_be_to_cpu_16(iphdr->total_length) + 12);
            m->data_len += 12;
            m->buf_len += 12;
        }

        char* payload = (char*)(tcphdr + 1) + 12;
        rte_memcpy(payload, str.data(), str.size());

        iphdr->hdr_checksum = 0;
        iphdr->hdr_checksum = rte_ipv4_cksum(iphdr);
        tcphdr->cksum = 0;
        tcphdr->cksum = rte_ipv4_udptcp_cksum(iphdr, tcphdr);

        return m;
    }

    TCP(RingBuffer*& buffer):ProtocolToTcp(buffer){}
    void destroy(){
        std::cout << "TCP destroy\n";
    }
    static constexpr uint16_t INIT_WINDOWS = 14600;
    static constexpr uint32_t RCP_MAX_SEQ = 1024u*1024u*1024u*4u-1u;
    enum TcpStatus{
        CLOSED = 0,
        LISTEN,
        SYN_RCVD,
        SYN_SENT,
        ESTABLISHED,

        FIN_WAIT_1,
        FIN_WAIT_2,
        CLOSING,
        TIME_WAIT,

        CLOSE_WAIT,
        LAST_ACK
    };

    using ConnectedMap = std::unordered_map<
        int,
        RingBuffer,
        std::hash<int>,
        std::equal_to<int>,
        DpdkAllocator<std::pair<const int, RingBuffer>>
    >;
    static void init_connected_list() {
        if (rte_eal_process_type() != RTE_PROC_PRIMARY){
            assert(!"connected list init failed");
        }

        const struct rte_memzone *mz = rte_memzone_reserve(
            "connected_list",
            sizeof(ConnectedMap),
            rte_socket_id(),
            0
        );
        if (mz == nullptr) {
            assert(!"Cannot reserve memzone for connected_list");
        }
        // 在共享内存上构造 map 对象
        new (mz->addr) ConnectedMap();
    }

    static ConnectedMap& get_connected_list() {
        static ConnectedMap* map = []() -> ConnectedMap* {
            const struct rte_memzone *mz = rte_memzone_lookup("connected_list");
            if (mz == nullptr) {
                assert(!"ConnectedList memzone not found.Call init_connected_list() in primary first.");
            }
            return static_cast<ConnectedMap*>(mz->addr);
        }();
        return *map;
    }

    static int launch(void* arg){
        std::cout << "tcp running\n";
        TCP* self = static_cast<TCP*> (arg);
        struct rte_mbuf* mbufs[Utils::burst_size];
        while (1){
            // uint64_t p1 = 0;
            // uint64_t p2 = 0;
            // uint64_t p3 = 0;
            // uint64_t t_cur= rte_rdtsc();
            // uint64_t t_prev;
            int nums = self->ProtocolToTcp->sc_dequeue((void**)mbufs, Utils::burst_size, NULL);
            for (int i = 0; i < nums; ++i) {
                // t_prev = t_cur;
                // t_cur= rte_rdtsc();

                struct rte_mbuf* m = mbufs[i];
                self->swap_eth_ip_tcp(m);
                struct rte_ether_hdr* eth = rte_pktmbuf_mtod(m, struct rte_ether_hdr*);
                struct rte_ipv4_hdr* iphdr = rte_pktmbuf_mtod_offset(m, struct rte_ipv4_hdr*, sizeof(rte_ether_hdr));
                struct rte_tcp_hdr* tcphdr = rte_pktmbuf_mtod_offset(m, struct rte_tcp_hdr*, sizeof(rte_ether_hdr) + sizeof(rte_ipv4_hdr));
                uint16_t tarport = rte_be_to_cpu_16(tcphdr->dst_port);
                uint32_t tarip = rte_be_to_cpu_32(iphdr->dst_addr);
                uint16_t srcport = rte_be_to_cpu_16(tcphdr->src_port);
                uint32_t srcip = rte_be_to_cpu_32(iphdr->src_addr);
                if (ARP::get_table_instance().count(tarip) == 0){
                    ARP::ArpTableValue v{};
                    rte_memcpy(v.hwaddr.data(), eth->dst_addr.addr_bytes, RTE_ETHER_ADDR_LEN);
                    ARP::get_table_instance().insert(tarip, v);
                }
                int fd = Utils::get_tcp_map()[{srcip, srcport, tarip, tarport}];
                if (fd <= 0){
                    fd = Utils::get_tcp_map()[{srcip, srcport, 0, 0}];
                }
                if (fd <= 0){
                    rte_pktmbuf_free(mbufs[i]);
                    continue;
                }

                SharedPtr<void> ptr = FileDescriptor::get_instance().get_info(fd);
                TcpSocket* socket = (TcpSocket*)ptr.get();
                if ((tcphdr->tcp_flags & RTE_TCP_ACK_FLAG) && socket->listen_fd != 0){
                    socket->ResendTimer.ack(rte_be_to_cpu_32(tcphdr->recv_ack));
                }
                if (socket->listen_fd != 0){
                    socket->unreply_cnt = 0;
                    socket->AliveTimer.reset();
                }
                socket->peer_rx_win = static_cast<uint16_t>(rte_be_to_cpu_16(tcphdr->rx_win) << socket->op.windowscale);

                // t_prev = t_cur;
                // t_cur= rte_rdtsc();
                // p1 += t_cur - t_prev;

                switch(socket->tcp_status){
                    case CLOSED:
                        break;
                    case LISTEN:{
                        int new_fd = self->new_connection(fd, m);
                        if (new_fd < 0){
                            rte_pktmbuf_free(m);
                            continue;
                        }
                        tcphdr->cksum = 0;
                        tcphdr->cksum = rte_ipv4_udptcp_cksum(iphdr, tcphdr);
                        // std::cout << m->data_len << "\n";
                        Utils::SendPkg(m);
                        break;
                    }
                    case SYN_RCVD:{
                        int flag = self->handle_rcvd(fd, m);
                        if (flag == 0){
                            Utils::SendPkg(m);
                            socket->tcp_status = ESTABLISHED;
                        }else{
                            rte_pktmbuf_free(m);
                        }
                        break;
                    }
                    case SYN_SENT:{
                        self->handle_sent(fd);
                        rte_pktmbuf_free(m);
                        break;
                    }
                    case ESTABLISHED:{
                        int flag = self->handle_established(fd, m);
                        if (flag < 0){
                            rte_pktmbuf_free(m);
                        }else if (flag == 0){
                            Utils::SendPkg(m);
                        }
                        continue;
                        break;
                    }
                    case FIN_WAIT_1:{
                        int flag = self->handle_finwait1(fd, m);
                        if (flag < 0){
                            rte_pktmbuf_free(m);
                        }else if(flag == 0){
                            Utils::SendPkg(m);
                        }
                        break;
                    }
                    case FIN_WAIT_2:{
                        int flag = self->handle_finwait2(fd, m);
                        if (flag < 0){
                            rte_pktmbuf_free(m);
                        }else if(flag == 0){
                            Utils::SendPkg(m);
                        }
                        break;
                    }
                    case CLOSING:{
                        self->handle_closing(fd, m);
                        break;
                    }
                    case TIME_WAIT:{
                        break;
                    }   
                    case CLOSE_WAIT:{
                        int flag = self->handle_closewait(fd, m);
                        if (flag < 0){
                            rte_pktmbuf_free(m);
                        }else if(flag == 0){
                            Utils::SendPkg(m);
                        }
                        break;
                    }
                    case LAST_ACK:
                        break;
                }
                // t_prev = t_cur;
                // t_cur= rte_rdtsc();
                // p2 += t_cur - t_prev;
            }
            // self->timer.tick();
            // t_prev = t_cur;
            // t_cur= rte_rdtsc();
            // p3 += t_cur - t_prev;
            // std::cout << "p1:" << p1 << "\n";
            // std::cout << "p2:" << p2 << "\n";
            // std::cout << "p3:" << p3 << "\n";
        }
        std::cout << "TCP Quit\n";
        return 0;
    }
};

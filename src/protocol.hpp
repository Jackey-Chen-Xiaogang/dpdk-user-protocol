#pragma once
#include <rte_eal.h>
#include <rte_mempool.h>
#include <rte_mbuf.h>
#include <rte_ethdev.h>
#include <stop_token>
#include <rte_ether.h>
#include <unordered_map>
#include <array>
#include <list>
#include <queue>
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
            ARP::get_spin().lock();
            if (ARP::get_table_instance().count(dstip) == 0){
                create_arp_broadcast_request(m, Utils::local_ip, dstip);
            }else{
                create_arp_alive_request(m, ARP::get_table_instance()[dstip].hwaddr.data(), Utils::local_ip, dstip);
            }
            ARP::get_spin().unlock();
            Utils::SendPkg(m);
        }
    }

public:
    static Utils::Timer<>& get_timer(){
        static Utils::Timer arp_timer{PERIODICAL, nullptr};
        //todo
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

    static Utils::SpinLock& get_spin(){
        static Utils::SpinLock spin;
        return spin;
    }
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
                    if (ahdr->arp_opcode == rte_cpu_to_be_16(RTE_ARP_OP_REQUEST)){
                        ARP::create_arp_reply(m);
                        Utils::SendPkg(m);
                    }else if(ahdr->arp_opcode == rte_cpu_to_be_16(RTE_ARP_OP_REPLY)){
                        // std::cout << "33\n";
                        uint32_t RecdIp = ntohl(ahdr->arp_data.arp_sip);
                        ARP::get_spin().lock();
                        if (ARP::get_table_instance().count(RecdIp) == 0){
                            // std::cout << "44\n";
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
    UDP(Utils::RingBuffer*& ptoudp) : ProtocolToUdp(ptoudp){}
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
                // uint16_t tarport = ntohs(uhdr->dst_port);
                // uint32_t tarip = ntohl(iphdr->dst_addr);
                uint16_t srcport = ntohs(uhdr->src_port);
                // uint32_t srcip = ntohl(uhdr->src_port);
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

class TCP{
private:
    uint16_t get_ipid(){
        static uint16_t ipid = 32231;
        return ipid++;
    }

    Utils::RingBuffer*& ProtocolToTcp;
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
        // iphdr->packet_id = htons(get_ipid());
        // printf("dst_port:%d\n", ntohs(udphdr->dst_port));
        // printf("src_port:%d\n", ntohs(udphdr->src_port));

        // tcphdr-> = 0;
        // tcphdr->dgram_cksum = rte_ipv4_udptcp_cksum(iphdr, udphdr);
    }
    #pragma GCC diagnostic pop

    void add_option(TcpSocket* socket, uint16_t length, char* st){
        int cur_len = 0;
        while (cur_len < length){
            uint8_t op = *((uint8_t*)st + cur_len);
            ++cur_len;
            if (op == 1){
                continue;
            }
            uint8_t len =  *((uint8_t*)st + cur_len);
            ++cur_len;
            if (op == 8){
                add_timestamp(st + cur_len, socket);
            }

            //TODO: add option
            if (len > 2){
                cur_len += len - 2;
            }
        }
    }

    int new_connection(int listen_fd, struct rte_mbuf* m){

        struct rte_ether_hdr* ethdr = rte_pktmbuf_mtod(m, struct rte_ether_hdr*);
        struct rte_ipv4_hdr* iphdr = (struct rte_ipv4_hdr*)(ethdr + 1);
        struct rte_tcp_hdr* tcphdr = (struct rte_tcp_hdr*)(iphdr + 1);

        uint32_t src_ip = ntohl(iphdr->src_addr);
        uint32_t dst_ip = ntohl(iphdr->dst_addr);
        uint16_t src_port = ntohs(tcphdr->src_port);
        uint16_t dst_port = ntohs(tcphdr->dst_port);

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
        new_sock->recv_ack = ntohl(tcphdr->sent_seq) + 1;
        new_sock->rx_win = INIT_WINDOWS; 
        new_sock->peer_rx_win = ntohs(tcphdr->rx_win); 
        new_sock->tcp_status = SYN_SENT;
        new_sock->listen_fd = listen_fd;
        new_sock->packet_id = ntohs(iphdr->packet_id);

        tcphdr->sent_seq = htonl(new_sock->sent_seq);  
        tcphdr->recv_ack = htonl(new_sock->recv_ack);    
        tcphdr->tcp_flags = RTE_TCP_SYN_FLAG | RTE_TCP_ACK_FLAG; 
        tcphdr->rx_win = htons(new_sock->rx_win); 
        tcphdr->cksum = 0;
        tcphdr->tcp_urp = 0;
        ++new_sock->sent_seq;

        add_option(new_sock, tcphdr->data_off*4 - 20, (char*)(tcphdr + 1));
        FileDescriptor::get_instance().insert(fd, (void*)new_sock);             
        Utils::get_tcp_map()[{src_ip, src_port, dst_ip, dst_port}] = fd;
        new_sock->ResendTimer.add(m);
        return fd;
    }

    void handle_sent(int fd){
        int *newfd = (int*)rte_malloc("listen fd", sizeof(int), 0);
        *newfd = fd;
        std::shared_ptr<void> ptr = FileDescriptor::get_instance().get_info(fd);
        TcpSocket* socket = (TcpSocket*)ptr.get();

        int listenfd = socket->listen_fd;
        socket->tcp_status = ESTABLISHED;
        get_connected_list()[listenfd].sp_enqueue((void**)&newfd, 1, nullptr);
    }

    int handle_established(int fd, struct rte_mbuf* m){
        int flag = 0;
        struct rte_ipv4_hdr* iphdr = rte_pktmbuf_mtod_offset(m, struct rte_ipv4_hdr*, sizeof(rte_ether_hdr));
        struct rte_tcp_hdr* tcphdr = rte_pktmbuf_mtod_offset(m, struct rte_tcp_hdr*, sizeof(rte_ether_hdr) + sizeof(rte_ipv4_hdr));
        std::shared_ptr<void> ptr = FileDescriptor::get_instance().get_info(fd);
        TcpSocket* socket = (TcpSocket*)ptr.get();
        uint16_t tcplen = ntohs(iphdr->total_length) - sizeof(struct rte_ipv4_hdr);
        uint8_t hdrlen = tcphdr->data_off >> 4;
        int payloadlen = tcplen - hdrlen * 4;
        if (socket->recv_ack != ntohl(tcphdr->sent_seq)){
            // std::cout << socket->recv_ack << " " << (tcphdr->sent_seq) << "\n";
            std::cout << "duplicated package\n";
            return -1;
        }
        
        if (tcphdr->tcp_flags == (uint8_t)16){
            // std::cout << "recv ack\n";
            return -1;
        }

        if (tcphdr->tcp_flags & RTE_TCP_SYN_FLAG){
            std::cout << "SYN Flag in established status\n";
            return -1;
        }
        if (tcphdr->tcp_flags & RTE_TCP_PSH_FLAG){
            // std::cout << "payloadlen  " << payloadlen << "\n";
            if (payloadlen > 0){
                uint8_t* payload = (uint8_t*)tcphdr + hdrlen * 4;
                char* msg = (char*)rte_malloc("tcp payload", payloadlen, 0);
                rte_memcpy(msg, payload, payloadlen);
                socket->rcvbuf->sp_enqueue((void**)&msg, 1, nullptr);
                socket->recv_ack += payloadlen;

                tcphdr->tcp_flags = RTE_TCP_ACK_FLAG;
                iphdr->total_length = htons(ntohs(iphdr->total_length) - payloadlen);
                m->buf_len -= payloadlen;
                m->data_len -= payloadlen;
            }else{
                std::cout << "PUSH flag with no payload\n";
                return -1;
            }
        }

        if (tcphdr->tcp_flags & RTE_TCP_FIN_FLAG){
            std::cout << "recv fin flag \n";
            socket->tcp_status = CLOSE_WAIT;
            ++socket->recv_ack;
            tcphdr->tcp_flags = RTE_TCP_ACK_FLAG;
            // std::cout << m->data_len << '\n';
            flag = 1;
        }
        tcphdr->recv_ack = htonl(socket->recv_ack);
        tcphdr->sent_seq = htonl(socket->sent_seq);
        iphdr->packet_id = htons(++socket->packet_id);
        // std::cout << socket->rx_win << "\n";
        tcphdr->rx_win = htons(60);
        add_option(socket, tcphdr->data_off * 4 - 20, (char*)(tcphdr + 1));

        iphdr->hdr_checksum = 0;
        iphdr->hdr_checksum = rte_ipv4_cksum(iphdr);
        tcphdr->cksum = 0;
        tcphdr->cksum = rte_ipv4_udptcp_cksum(iphdr, tcphdr);

        return flag;
    }

    static uint32_t get_tcp_timestamp() {
        auto now = std::chrono::steady_clock::now();
        auto duration = now.time_since_epoch();
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(duration);
        
        return static_cast<uint32_t>(ms.count());
    }

    void add_timestamp(char* time, TcpSocket* socket){
        uint32_t* cur = (uint32_t*)time;
        uint32_t* prev = (uint32_t*)(time + 4);
        *prev = *cur;
        socket->timestamp = ntohl(*cur);
        *cur = htonl(get_tcp_timestamp());
    }
    // void handle_close_wait(int fd, struct rte_mbuf* m){
    //     struct rte_ipv4_hdr* iphdr = rte_pktmbuf_mtod_offset(m, struct rte_ipv4_hdr*, sizeof(rte_ether_hdr));
    //     struct rte_tcp_hdr* tcphdr = rte_pktmbuf_mtod_offset(m, struct rte_tcp_hdr*, sizeof(rte_ether_hdr) + sizeof(rte_ipv4_hdr));
    //     TcpSocket* socket = (TcpSocket*)FileDescriptor::get_instance().get_info(fd);
    // }

    static void encode_timestamp(TcpSocket* sock, char* time){
        *time = 1;
        ++time;
        *time = 1;
        ++time;
        *time = 8;
        ++time;
        *time = 10;
        ++time;
        *(uint32_t*)time = htonl(get_tcp_timestamp());
        time += 4;
        *(uint32_t*)time = htonl(sock->timestamp);
    }

    int handle_finwait1(int fd, struct rte_mbuf* m){
        struct rte_ipv4_hdr* iphdr = rte_pktmbuf_mtod_offset(m, struct rte_ipv4_hdr*, sizeof(rte_ether_hdr));
        struct rte_tcp_hdr* tcphdr = rte_pktmbuf_mtod_offset(m, struct rte_tcp_hdr*, sizeof(rte_ether_hdr) + sizeof(rte_ipv4_hdr));
        std::shared_ptr<void> ptr = FileDescriptor::get_instance().get_info(fd);
        TcpSocket* socket = (TcpSocket*)ptr.get();
        if (socket->recv_ack != ntohl(tcphdr->sent_seq)){
            std::cout << "duplicated pak in fnwait1\n";
            return -1;
        }
        if (socket->sent_seq > ntohl(tcphdr->recv_ack)){
            // std::cout << "recv previous pkg\n";
            return -1;
        }

        if (tcphdr->tcp_flags & RTE_TCP_FIN_FLAG){
            ++socket->recv_ack;
            std::cout << "recv fin in fnwait1\n";
            socket->tcp_status = CLOSING;
            tcphdr->tcp_flags = RTE_TCP_ACK_FLAG;
            tcphdr->recv_ack = htonl(socket->recv_ack);
            tcphdr->sent_seq = htonl(socket->sent_seq);
            add_option(socket, tcphdr->data_off * 4 - 20, (char*)(tcphdr + 1));
            ++socket->sent_seq;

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
        struct rte_ipv4_hdr* iphdr = rte_pktmbuf_mtod_offset(m, struct rte_ipv4_hdr*, sizeof(rte_ether_hdr));
        struct rte_tcp_hdr* tcphdr = rte_pktmbuf_mtod_offset(m, struct rte_tcp_hdr*, sizeof(rte_ether_hdr) + sizeof(rte_ipv4_hdr));
        std::shared_ptr<void> ptr = FileDescriptor::get_instance().get_info(fd);
        TcpSocket* socket = (TcpSocket*)ptr.get();

        if (socket->recv_ack != ntohl(tcphdr->sent_seq)){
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
        std::shared_ptr<void> ptr = FileDescriptor::get_instance().get_info(fd);
        TcpSocket* socket = (TcpSocket*)ptr.get();

        if (socket->recv_ack != ntohl(tcphdr->sent_seq)){
            std::cout << "duplicated pak in fnwait2\n";
            return -1;
        }

        if (tcphdr->tcp_flags & RTE_TCP_FIN_FLAG){
            ++socket->recv_ack;
            Utils::get_tcp_map().erase({socket->srcip, socket->srcport, socket->tarip, socket->tarport});
            socket->tcp_status = CLOSING;
            std::cout << "connection closed\n";

            tcphdr->sent_seq = htonl(socket->sent_seq);
            tcphdr->recv_ack = htonl(socket->recv_ack);
            tcphdr->tcp_flags = RTE_TCP_ACK_FLAG;
            add_option(socket, tcphdr->data_off*4-20, (char*)(tcphdr + 1));

            iphdr->hdr_checksum = 0;
            iphdr->hdr_checksum = rte_ipv4_cksum(iphdr);

            tcphdr->cksum = 0;
            tcphdr->cksum = rte_ipv4_udptcp_cksum(iphdr, tcphdr);

            ++socket->recv_ack;
            return 0;
        }
        return 0;
    }

    int handle_rcvd(int fd, struct rte_mbuf* m){
        struct rte_ipv4_hdr* iphdr = rte_pktmbuf_mtod_offset(m, struct rte_ipv4_hdr*, sizeof(rte_ether_hdr));
        struct rte_tcp_hdr* tcphdr = rte_pktmbuf_mtod_offset(m, struct rte_tcp_hdr*, sizeof(rte_ether_hdr) + sizeof(rte_ipv4_hdr));
        std::shared_ptr<void> ptr = FileDescriptor::get_instance().get_info(fd);
        TcpSocket* socket = (TcpSocket*)ptr.get();

        if (!tcphdr->tcp_flags & RTE_TCP_SYN_FLAG){
            std::cout << "drop at rcvd\n";
            return -1;
        }

        socket->recv_ack = ntohl(tcphdr->sent_seq) + 1;
        tcphdr->tcp_flags = RTE_TCP_ACK_FLAG;

        tcphdr->sent_seq = htonl(socket->sent_seq);
        tcphdr->recv_ack = htonl(socket->recv_ack);
        iphdr->hdr_checksum = 0;
        iphdr->hdr_checksum = rte_ipv4_cksum(iphdr);

        tcphdr->cksum = 0;
        tcphdr->cksum = rte_ipv4_udptcp_cksum(iphdr, tcphdr);


        return 0;
    }

    Utils::Timer<200000000> timer;
public:

    static struct rte_mbuf* encode_packet(TcpSocket* sock){
        struct rte_mbuf* m = rte_pktmbuf_alloc(DPDKMempool::get_instance().data());
        struct rte_ether_hdr* ethdr = rte_pktmbuf_mtod(m, struct rte_ether_hdr*);
        struct rte_ipv4_hdr* iphdr = (struct rte_ipv4_hdr*)(ethdr + 1);
        struct rte_tcp_hdr* tcphdr = (struct rte_tcp_hdr*)(iphdr + 1);
        ethdr->ether_type = htons(RTE_ETHER_TYPE_IPV4);
        rte_memcpy(ethdr->src_addr.addr_bytes, Utils::local_mac, RTE_ETHER_ADDR_LEN);
        ARP::get_spin().lock();
        uint8_t* dst = ARP::get_table_instance()[sock->tarip].hwaddr.data();
        ARP::get_spin().unlock();
        rte_memcpy(ethdr->dst_addr.addr_bytes, dst, RTE_ETHER_ADDR_LEN);
        iphdr->packet_id = htons(++sock->packet_id);
        iphdr->dst_addr = htonl(sock->tarip);
        iphdr->src_addr = htonl(sock->srcip);
        iphdr->next_proto_id = IPPROTO_TCP;
        iphdr->time_to_live = 64;
        iphdr->ihl = 5;
        iphdr->total_length = htons(sizeof(struct rte_ipv4_hdr) + sizeof(struct rte_tcp_hdr) + 12);
        iphdr->version = 4;
        iphdr->type_of_service = 0;
        iphdr->fragment_offset = htons(0x4000);

        tcphdr->dst_port = htons(sock->tarport);
        tcphdr->src_port = htons(sock->srcport);
        tcphdr->rx_win = htons(1500);
        tcphdr->sent_seq = htonl(sock->sent_seq);
        tcphdr->recv_ack = htonl(sock->recv_ack);
        tcphdr->tcp_flags = RTE_TCP_FIN_FLAG | RTE_TCP_ACK_FLAG;
        tcphdr->tcp_urp = 0;
        tcphdr->data_off = 0X80;
        
        encode_timestamp(sock, (char*)(tcphdr + 1));

        iphdr->hdr_checksum = 0;
        iphdr->hdr_checksum = rte_ipv4_cksum(iphdr);
        tcphdr->cksum = 0;
        tcphdr->cksum = rte_ipv4_udptcp_cksum(iphdr, tcphdr);

        m->data_len = sizeof(struct rte_ether_hdr) + sizeof(struct rte_ipv4_hdr) + sizeof(struct rte_tcp_hdr) + 12;
        m->buf_len = sizeof(struct rte_ether_hdr) + sizeof(struct rte_ipv4_hdr) + sizeof(struct rte_tcp_hdr) + 12;

        return m;
    }

    static struct rte_mbuf* encode_packet(TcpSocket* sock, int flag, int offset = 0){
        struct rte_mbuf* m = rte_pktmbuf_alloc(DPDKMempool::get_instance().data());
        struct rte_ether_hdr* ethdr = rte_pktmbuf_mtod(m, struct rte_ether_hdr*);
        struct rte_ipv4_hdr* iphdr = (struct rte_ipv4_hdr*)(ethdr + 1);
        struct rte_tcp_hdr* tcphdr = (struct rte_tcp_hdr*)(iphdr + 1);
        ethdr->ether_type = htons(RTE_ETHER_TYPE_IPV4);
        rte_memcpy(ethdr->src_addr.addr_bytes, Utils::local_mac, RTE_ETHER_ADDR_LEN);
        ARP::get_spin().lock();
        if (ARP::get_table_instance().count(sock->tarip) == 0){
            ARP::get_spin().unlock();
            struct rte_mbuf* m = DPDKMempool::get_instance().alloc();
            ARP::create_arp_broadcast_request(m, sock->srcip, sock->tarip);
            Utils::SendPkg(m);
        }
        ARP::get_spin().unlock();
        // std::cout << "222\n";
        // std::cout << sock->srcip << " " << sock->tarip << "\n";
        while(1){
            ARP::get_spin().lock();
            if (ARP::get_table_instance().count(sock->tarip) == 0){
                ARP::get_spin().unlock();
                sleep(0);
            }else{
                break;
            }
        }
        uint8_t* dst = ARP::get_table_instance()[sock->tarip].hwaddr.data();
        ARP::get_spin().unlock();
        rte_memcpy(ethdr->dst_addr.addr_bytes, dst, RTE_ETHER_ADDR_LEN);
        iphdr->packet_id = htons(++sock->packet_id);
        iphdr->dst_addr = htonl(sock->tarip);
        iphdr->src_addr = htonl(sock->srcip);
        iphdr->next_proto_id = IPPROTO_TCP;
        iphdr->time_to_live = 64;
        iphdr->ihl = 5;
        iphdr->total_length = htons(sizeof(struct rte_ipv4_hdr) + sizeof(struct rte_tcp_hdr));
        iphdr->version = 4;
        iphdr->type_of_service = 0;
        iphdr->fragment_offset = htons(0x4000);

        tcphdr->dst_port = htons(sock->tarport);
        tcphdr->src_port = htons(sock->srcport);
        tcphdr->rx_win = htons(1500);
        tcphdr->sent_seq = htonl(sock->sent_seq + offset);
        tcphdr->recv_ack = htonl(sock->recv_ack);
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


    static struct rte_mbuf* encode_packet(TcpSocket* sock, std::string& str){
        struct rte_mbuf* m = rte_pktmbuf_alloc(DPDKMempool::get_instance().data());
        struct rte_ether_hdr* ethdr = rte_pktmbuf_mtod(m, struct rte_ether_hdr*);
        struct rte_ipv4_hdr* iphdr = (struct rte_ipv4_hdr*)(ethdr + 1);
        struct rte_tcp_hdr* tcphdr = (struct rte_tcp_hdr*)(iphdr + 1);
        ethdr->ether_type = htons(RTE_ETHER_TYPE_IPV4);
        rte_memcpy(ethdr->src_addr.addr_bytes, Utils::local_mac, RTE_ETHER_ADDR_LEN);
        
        ARP::get_spin().lock();
        uint8_t* dst = ARP::get_table_instance()[sock->tarip].hwaddr.data();
        ARP::get_spin().unlock();
        rte_memcpy(ethdr->dst_addr.addr_bytes, dst, RTE_ETHER_ADDR_LEN);
        iphdr->packet_id = htons(++sock->packet_id);
        iphdr->dst_addr = htonl(sock->tarip);
        iphdr->src_addr = htonl(sock->srcip);
        iphdr->next_proto_id = IPPROTO_TCP;
        iphdr->time_to_live = 64;
        iphdr->ihl = 5;
        iphdr->total_length = htons(sizeof(struct rte_ipv4_hdr) + sizeof(struct rte_tcp_hdr) + 12 + str.size());
        iphdr->version = 4;
        iphdr->type_of_service = 0;
        iphdr->fragment_offset = htons(0x4000);

        tcphdr->dst_port = htons(sock->tarport);
        tcphdr->src_port = htons(sock->srcport);
        tcphdr->rx_win = htons(1500);
        tcphdr->sent_seq = htonl(sock->sent_seq);
        tcphdr->recv_ack = htonl(sock->recv_ack);
        tcphdr->tcp_flags = RTE_TCP_PSH_FLAG | RTE_TCP_ACK_FLAG;
        tcphdr->tcp_urp = 0;
        tcphdr->data_off = 0X80;
        
        encode_timestamp(sock, (char*)(tcphdr + 1));

        char* payload = (char*)(tcphdr + 1) + 12;
        rte_memcpy(payload, str.data(), str.size());

        iphdr->hdr_checksum = 0;
        iphdr->hdr_checksum = rte_ipv4_cksum(iphdr);
        tcphdr->cksum = 0;
        tcphdr->cksum = rte_ipv4_udptcp_cksum(iphdr, tcphdr);

        m->data_len = sizeof(struct rte_ether_hdr) + sizeof(struct rte_ipv4_hdr) + sizeof(struct rte_tcp_hdr) + 12 + str.size();
        m->buf_len = sizeof(struct rte_ether_hdr) + sizeof(struct rte_ipv4_hdr) + sizeof(struct rte_tcp_hdr) + 12 + str.size();

        return m;
    }

    TCP(Utils::RingBuffer*& buffer):ProtocolToTcp(buffer){}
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
    static std::unordered_map<int, Utils::RingBuffer>& get_connected_list(){
        static std::unordered_map<int, Utils::RingBuffer> ConnectedList; 
        return ConnectedList;
    }

    static int launch(void* arg){
        std::cout << "tcp running\n";
        TCP* self = static_cast<TCP*> (arg);
        struct rte_mbuf* mbufs[Utils::burst_size];
        while (!Utils::UDPLoop.get_token().stop_requested()){
            int nums = self->ProtocolToTcp->sc_dequeue((void**)mbufs, Utils::burst_size, NULL);
            for (int i = 0; i < nums; ++i){

                struct rte_mbuf* m = mbufs[i];
                self->swap_eth_ip_tcp(m);
                struct rte_ether_hdr* eth = rte_pktmbuf_mtod(m, struct rte_ether_hdr*);
                struct rte_ipv4_hdr* iphdr = rte_pktmbuf_mtod_offset(m, struct rte_ipv4_hdr*, sizeof(rte_ether_hdr));
                struct rte_tcp_hdr* tcphdr = rte_pktmbuf_mtod_offset(m, struct rte_tcp_hdr*, sizeof(rte_ether_hdr) + sizeof(rte_ipv4_hdr));
                uint16_t tarport = ntohs(tcphdr->dst_port);
                uint32_t tarip = ntohl(iphdr->dst_addr);
                uint16_t srcport = ntohs(tcphdr->src_port);
                uint32_t srcip = ntohl(iphdr->src_addr);

                ARP::get_spin().lock();
                if (ARP::get_table_instance().count(tarip) == 0){
                    ARP::ArpTableValue& v = ARP::get_table_instance()[tarip];
                    rte_memcpy(v.hwaddr.data(), eth->dst_addr.addr_bytes, RTE_ETHER_ADDR_LEN);
                }
                ARP::get_spin().unlock();
                int fd = Utils::get_tcp_map()[{srcip, srcport, tarip, tarport}];
                // std::cout << fd << "\n";
                if (fd <= 0){
                    fd = Utils::get_tcp_map()[{srcip, srcport, 0, 0}];
                }
                if (fd <= 0){
                    rte_pktmbuf_free(mbufs[i]);
                    continue;
                }
                // std::cout << fd << "\n";
                // std::cout << srcip << " " << srcport << " " << tarip << " " << tarport << "\n";
                std::shared_ptr<void> ptr = FileDescriptor::get_instance().get_info(fd);
                TcpSocket* socket = (TcpSocket*)ptr.get();
                if ((tcphdr->tcp_flags & RTE_TCP_ACK_FLAG) && socket->listen_fd != 0){
                    socket->ResendTimer.ack(tcphdr->recv_ack);
                }
                if (socket->listen_fd == 0){
                    socket->unreply_cnt = 0;
                    socket->AliveTimer.reset();
                }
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
                        }else if (flag > 0){
                            Utils::SendPkg(m);
                            struct rte_mbuf* m0 = encode_packet(socket, RTE_TCP_ACK_FLAG | RTE_TCP_FIN_FLAG);
                            socket->ResendTimer.add(m0);
                            Utils::SendPkg(m0);
                            ++socket->sent_seq;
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
                        break;
                    }
                    case LAST_ACK:
                        break;
                }
            }
            self->timer.tick();
        }
        std::cout << "TCP Quit\n";
        Utils::ProtocolLoop.request_stop();
        return 0;
    }
};

class Protocol{
private:
    Utils::RingBuffer*& ProtocolToBurst;
    Utils::RingBuffer*& BurstToPotocol;
    std::byte ptoudp[sizeof(Utils::RingBuffer)];
    std::byte ptot[sizeof(Utils::RingBuffer)];
    Utils::RingBuffer* ProtocolToUdp;
    Utils::RingBuffer* ProtocolToTcp;
public:
    Protocol(Utils::RingBuffer*& ptob, Utils::RingBuffer*& btop) : ProtocolToBurst(ptob), BurstToPotocol(btop){
        ProtocolToUdp = new (&ptoudp) Utils::RingBuffer("Protocol to udp");
        ProtocolToTcp = new (&ptot) Utils::RingBuffer("protocol to udp");
    }
    void destroy(){
        ProtocolToUdp->~RingBuffer();
        ProtocolToTcp->~RingBuffer();
        std::cout << "Protocol destroy\n";
    }
    Utils::RingBuffer*& get_ptou(){
        return ProtocolToUdp;
    }
    Utils::RingBuffer*& get_ptot(){
        return ProtocolToTcp;
    }

    static int process(void* arg){
        Protocol* self = static_cast<Protocol*>(arg);
        struct rte_mbuf* mbufs[Utils::burst_size];
        std::cout << "Protocol thread running \n";
        while (!Utils::ProtocolLoop.get_token().stop_requested()){
            // std::cout << "Protocol thread running \n";
            Protocol* self = static_cast<Protocol*>(arg);
            unsigned rcvd = self->BurstToPotocol->sc_dequeue((void**)mbufs, Utils::burst_size, NULL);
            
            for (int i = 0; i < rcvd; ++i) {
                    struct rte_mbuf *m = mbufs[i];
                    struct rte_ether_hdr* ehdr = rte_pktmbuf_mtod(m, struct rte_ether_hdr*);
                    if (ehdr->ether_type == rte_cpu_to_be_16(RTE_ETHER_TYPE_ARP)){
                        struct rte_arp_hdr* ahdr = (struct rte_arp_hdr*)(ehdr + 1);
                        if (ahdr->arp_data.arp_tip == rte_cpu_to_be_32(Utils::local_ip)){
                            if (ahdr->arp_opcode == rte_cpu_to_be_16(RTE_ARP_OP_REQUEST)){
                                ARP::create_arp_reply(m);
                                Utils::SendPkg(m);
                            }else if(ahdr->arp_opcode == rte_cpu_to_be_16(RTE_ARP_OP_REPLY)){
                                uint32_t RecdIp = ntohl(ahdr->arp_data.arp_sip);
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

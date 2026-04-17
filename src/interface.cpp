#include "interface.hpp"
#include "protocol.hpp"

TcpSocket::TcpSocket(    
uint32_t srcip_,
uint16_t srcport_,
uint32_t tarip_,
uint16_t tarport_,
int protocol_):Socket(srcip_, srcport_, tarip_, tarport_, protocol_), AliveTimer(this){
    tcp_status = TCP::CLOSED;
}

void Api::listen(int fd){
    std::shared_ptr<void> ptr = FileDescriptor::get_instance().get_info(fd);
    TcpSocket* socket = (TcpSocket*)ptr.get();
    if (socket->protocol != IPPROTO_TCP || socket->tcp_status != TCP::TcpStatus::CLOSED){
        std::cerr << "listen failed\n";
    }
    Utils::get_tcp_map()[{socket->srcip, socket->srcport, 0, 0}] = fd;
    TCP::get_connected_list().emplace(fd, "connected list");
    socket->tcp_status = TCP::TcpStatus::LISTEN;
    socket->AliveTimer.destroy();
}

int Api::accept(int fd){
    int n = 0;
    int* new_fd;
    do{
        n = TCP::get_connected_list()[fd].sc_dequeue((void**)&new_fd, 1, nullptr);
    }while(n == 0 && !Utils::EchoLoop.get_token().stop_requested());
    if (n != 0){
        // std::cout << "Client accepted\n";
        // Utils::print_fd(*new_fd);
        n = *new_fd;
        rte_free(new_fd);
    }
    return n;
}

char* Api::recv(int fd){
    int n = 0;
    char* msg;
    std::shared_ptr<void> ptr = FileDescriptor::get_instance().get_info(fd);
    TcpSocket* socket = (TcpSocket*)ptr.get();
    do{
        n = socket->rcvbuf->sc_dequeue((void**)&msg, 1, nullptr);
    }while (n == 0 && !Utils::EchoLoop.get_token().stop_requested());
    return msg;
}

void Api::close(int fd){
    std::shared_ptr<void> ptr = FileDescriptor::get_instance().get_info(fd);
    TcpSocket* socket = (TcpSocket*)ptr.get();
    if (socket->protocol == IPPROTO_UDP){
        Utils::get_udp_map().erase(socket->srcport);
        FileDescriptor::get_instance().erase(fd);
    }else if (socket->protocol == IPPROTO_TCP){
        TcpSocket* sock = (TcpSocket*)socket;
        if (sock->tcp_status == TCP::ESTABLISHED){
            std::cout << "established\n";
            sock->tcp_status = TCP::FIN_WAIT_1;
            struct rte_mbuf* m = TCP::encode_packet(sock);
            ++sock->sent_seq;
            socket->ResendTimer.add(m);
            Utils::SendPkg(m);
        }else if (sock->tcp_status == TCP::CLOSE_WAIT){
            std::cout << "close wait\n";
            struct rte_mbuf* m = TCP::encode_packet(sock);
            ++sock->sent_seq;
            sock->tcp_status = TCP::CLOSING;
            socket->ResendTimer.add(m);
            Utils::SendPkg(m);
        }
    }
}

int Api::send(int fd, std::string&& str){
    std::shared_ptr<void> ptr = FileDescriptor::get_instance().get_info(fd);
    TcpSocket* socket = (TcpSocket*)ptr.get();
    struct rte_mbuf* m = TCP::encode_packet(socket, str);
    if (socket->tcp_status != TCP::ESTABLISHED){
        std::cout<< (int)socket->tcp_status << "\n";
        std::cout << "try to send when status is not established\n";
        return -1;
    }
    socket->sent_seq += str.size();
    socket->ResendTimer.add(m);
    Utils::SendPkg(m);
    return str.size();
}

int Api::connect(int fd){
    std::shared_ptr<void> ptr = FileDescriptor::get_instance().get_info(fd);
    TcpSocket* socket = (TcpSocket*)ptr.get();

    struct rte_mbuf* m = TCP::encode_packet(socket, RTE_TCP_SYN_FLAG);
    socket->tcp_status = TCP::SYN_RCVD;
    ++socket->sent_seq;
    socket->ResendTimer.add(m);
    Utils::SendPkg(m);
    int cnt = 0;
    while (1){
        if (socket->tcp_status == TCP::ESTABLISHED){
            return 0;
        }
    }
    return -1;
}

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

    int fd = Utils::get_tcp_map()[{srcip, srcport, tarip, tarport}];
    if (fd <= 0){
        rte_pktmbuf_free(head);
        return;
    }
    std::shared_ptr<void> ptr = FileDescriptor::get_instance().get_info(fd);
    TcpSocket* socket = (TcpSocket*)ptr.get();
    if (++socket->unreply_cnt == 5){
        socket->AliveTimer.destroy();
        socket->ResendTimer.destroy();
        FileDescriptor::get_instance().erase(fd);
        return;
    }

    Utils::SendPkg(head);
}

void TcpAliveTimer::alive_cb(TcpSocket* socket){
    if (socket->tarip == 0){
        return;
    }
    if (++socket->unreply_cnt == 5){
        Utils::get_tcp_map().erase({socket->srcip, socket->srcip, socket->tarip, socket->tarport});
        FileDescriptor::get_instance().erase(socket->fd);
        destroy();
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
    destroy();
}

bool Option::add_option(char* st, int total_len){
    int cur = 0;
    while (cur < total_len) {
        uint8_t kind = *(uint8_t*)(st + cur);

        if (kind == TCP_OPT_END) {
            break; 
        }

        if (kind == TCP_OPT_NOP) {
            cur++;
            continue;
        }

        if (cur + 1 >= total_len) return false;
        uint8_t opt_len = *(uint8_t*)(st + cur + 1);

        if (opt_len < 2) return false;
        if (cur + opt_len > total_len) return false;

        switch (kind) {
            case TCP_OPT_MSS: {
                if (opt_len != 4) return false;
                mss = ntohs(*(uint16_t*)(st + cur + 2));
                break;
            }

            case TCP_OPT_SACK_PERM: {
                if (opt_len != 2) return false;
                sack = true;
                break;
            }

            case TCP_OPT_WS: {
                if (opt_len != 3) return false;
                windowscale = *(uint8_t*)(st + cur + 2);
                break;
            }

            case TCP_OPT_TIMESTAMP: {
                if (opt_len != 10) return false;
                timestamp = true;
                add_timestamp(st + cur + 2);
                break;
            }

            default:
                break;
        }

        cur += opt_len;
    }
    return true;
}


bool Option::add_timestamp(char* st){
    uint8_t op = *st;
    if (op != TCP_OPT_TIMESTAMP){
        return false;
    }
    if((uint8_t)st[1] != 10){
        return false;
    }
    char* time = st + 2;
    uint32_t* cur = (uint32_t*)time;
    uint32_t* prev = (uint32_t*)(time + 4);
    *prev = *cur;
    *cur = htonl(get_time());
    return true;
}

void Option::encode_timestamp(char* time){
    *time = 1;
    ++time;
    *time = 1;
    ++time;
    *time = 8;
    ++time;
    *time = 10;
    ++time;
    *(uint32_t*)time = htonl(get_time());
    time += 4;
    *(uint32_t*)time = 0;
}
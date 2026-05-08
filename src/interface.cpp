#include "interface.hpp"
#include "protocol.hpp"
#include "posix/fd.hpp"
#include "./infra/comm.hpp"
#include "posix/socket.hpp"
#include "interface.h"
#include "dpdkburst.hpp"
#include <memory>

TcpSocket::TcpSocket(    
uint32_t srcip_,
uint16_t srcport_,
uint32_t tarip_,
uint16_t tarport_,
int protocol_):Socket(srcip_, srcport_, tarip_, tarport_, protocol_),rx_win(65000), AliveTimer(this) , ClosingTimer(this), WindowTimer(this){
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
    socket->ResendTimer.stop();
}

int Api::accept(int fd){
    int n = 0;
    int* new_fd;
    n = TCP::get_connected_list()[fd].sc_dequeue((void**)&new_fd, 1, nullptr);
    if (n != 0){
        // std::cout << "Client accepted\n";
        // Utils::print_fd(*new_fd);
        n = *new_fd;
        rte_free(new_fd);
    }else{
        std::shared_ptr<void> ptr = FileDescriptor::get_instance().get_info(fd);
        TcpSocket* sock = (TcpSocket*)ptr.get();
        sock->status = Fd::UNREADY;
        return -1;
    }
    return n;
}

std::string Api::recv(int fd, uint32_t len) {

    std::string result;

    std::shared_ptr<void> ptr = FileDescriptor::get_instance().get_info(fd);
    TcpSocket* socket = (TcpSocket*)ptr.get();
    if (socket->tcp_status != TCP::ESTABLISHED){
        std::cout << "try to recv when status is not established\n";
        return {};
    }
    TcpMsg* current_msg = nullptr;
    while (socket->rcvbuf->count() != 0) {
        socket->rcvbuf->sc_dequeue((void**)&current_msg, 1, nullptr);
        socket->recv_buffer.append(current_msg->msg);
        delete current_msg;
    }
    socket->status = Fd::UNREADY;

    if (socket->recv_buffer.size() <= len){
        result = std::move(socket->recv_buffer);
    }else{
        result = socket->recv_buffer.substr(0, len);
        socket->recv_buffer.erase(0, len);
    }
    return result;
}

void Api::close(int fd){
    std::shared_ptr<void> ptr = FileDescriptor::get_instance().get_info(fd);
    TcpSocket* socket = (TcpSocket*)ptr.get();
    while (socket->ResendTimer.ring.count() != 0){  //确保对方接收到我方全部的报文之后再开始close
        sleep(0);
    }
    if (socket->protocol == IPPROTO_UDP){
        Utils::get_udp_map().erase(socket->srcport);
        FileDescriptor::get_instance().erase(fd);
    }else if (socket->protocol == IPPROTO_TCP){
        TcpSocket* sock = (TcpSocket*)socket;
        if (sock->tcp_status == TCP::ESTABLISHED){
            // std::cout << "established\n";
            sock->tcp_status = TCP::FIN_WAIT_1;
            struct rte_mbuf* m = TCP::encode_packet(sock);
            ++sock->sent_seq;
            socket->ResendTimer.add(m);
            Utils::SendPkg(m);
        }else if (sock->tcp_status == TCP::CLOSE_WAIT){
            // std::cout << "close wait\n";
            struct rte_mbuf* m = TCP::encode_packet(sock);
            ++sock->sent_seq;
            sock->tcp_status = TCP::CLOSING;
            socket->ResendTimer.add(m);
            Utils::SendPkg(m);
        }
    }
}

int Api::send(int fd, const std::string &strr){
    std::string_view str(strr);
    
    std::shared_ptr<void> ptr = FileDescriptor::get_instance().get_info(fd);
    TcpSocket* socket = (TcpSocket*)ptr.get();

    if (socket->tcp_status != TCP::ESTABLISHED){
        std::cout<< (int)socket->tcp_status << "\n";
        std::cout << "try to send when status is not established\n";
        return -1;
    }

    uint64_t sent = 0;
    while (sent != str.size()){

        uint16_t cur_sent = (uint16_t)std::min(str.size() - sent, (uint64_t)socket->op.mss);
        struct rte_mbuf* m = TCP::encode_packet(socket, str.substr(sent, cur_sent));
        sent += cur_sent;

        if ((uint64_t)(socket->peer_rx_win << socket->op.windowscale) <= cur_sent){
            if (socket->WindowTimer.timer.status.state != RUNNING){
                socket->WindowTimer.reset();
            }
            while((uint64_t)(socket->peer_rx_win << socket->op.windowscale) <= cur_sent);
        }

        socket->sent_seq += static_cast<uint32_t>(cur_sent);
        socket->WindowTimer.stop();
        socket->ResendTimer.add(m);
        Utils::SendPkg(m);
    }
    return (int)str.size();
}
 
int Api::connect(int fd){
    std::shared_ptr<void> ptr = FileDescriptor::get_instance().get_info(fd);
    TcpSocket* socket = (TcpSocket*)ptr.get();

    struct rte_mbuf* m = TCP::encode_packet(socket, RTE_TCP_SYN_FLAG);
    socket->tcp_status = TCP::SYN_RCVD;
    ++socket->sent_seq;
    socket->ResendTimer.add(m);
    Utils::SendPkg(m);
    while (1){
        if (socket->tcp_status == TCP::ESTABLISHED){
            return 0;
        }
    }
    return -1;
}

struct g_syscalls g_syscall;

// 运行期自动捕获 ID 的示例
pthread_t g_dpdk_intr_tid = 0;

bool is_dpdk_intr_thread() {
    if (g_dpdk_intr_tid == 0) {
        // 第一次运行，检查名字
        char name[16] = {0};
        pthread_getname_np(pthread_self(), name, sizeof(name));
        if (strcmp(name, "dpdk-intr") == 0) {
            g_dpdk_intr_tid = pthread_self(); 
            return true;
        }
        return false;
    }
    // 后续直接比对 ID
    return pthread_equal(g_dpdk_intr_tid, pthread_self());
}

#ifdef __cplusplus
extern "C" {
#endif

enum{
    UNINIT,
    INITING,
    INITED
};

volatile int DPDK_INIT = UNINIT;

void dpdk_init(){
    DPDK_INIT = INITING;
    static char arg0[] = "./server";
    static char* argv[] = { arg0, nullptr };
    int argc = 1;
    unsigned lid = rte_lcore_id();
    lid = rte_get_next_lcore(lid, 1, 0);
    static DPDKBurst server(argc, argv);
    rte_eal_remote_launch(server.run, &server, lid);
	rte_timer_subsystem_init();
    while(!server.get_protocol_to_burst_ring()){
        sleep(0);
    }
	static Protocol protocol(server.get_protocol_to_burst_ring(), server.get_burst_to_protocol_ring());
	// UDP udp(protocol.get_ptou());
	static TCP tcp(protocol.get_ptot());

	lid = rte_get_next_lcore(lid, 1, 0);
	rte_eal_remote_launch(protocol.process, &protocol, lid);
	lid = rte_get_next_lcore(lid, 1, 0);
	Utils::tcpcore = lid;
	rte_eal_remote_launch(tcp.launch, &tcp, lid);
    DPDK_INIT = INITED;
}

int socket(int domain, int type, int protocol){
    if (DPDK_INIT == UNINIT){
        dpdk_init();
    }else if (DPDK_INIT == INITING || is_dpdk_intr_thread()){
        return g_syscall.socket(domain, type, protocol);
    }
    (void)protocol;
    if (domain != AF_INET || type != SOCK_STREAM){
        assert(0);
    }
    int fd = FileDescriptor::get_instance().get_fd();
    return fd;
}

int bind(int sockfd, const struct sockaddr *addr, socklen_t addrlen){
    if (DPDK_INIT == UNINIT){
        dpdk_init();
    }else if (DPDK_INIT == INITING || is_dpdk_intr_thread()){
        return g_syscall.bind(sockfd, addr, addrlen);
    }

    (void)addrlen;
    if (addr->sa_family != AF_INET){
        assert(0);
    }
    struct sockaddr_in* addrin = (struct sockaddr_in*) addr;
    TcpSocket* socket = TcpSocket::get_tcp_socket(htonl(addrin->sin_addr.s_addr), ntohs(addrin->sin_port), 0, 0);
    FileDescriptor::get_instance().insert(sockfd, (void*)socket);
    return 0;
}

int listen(int sockfd, int backlog){
    if (DPDK_INIT == UNINIT){
        dpdk_init();
    }else if (DPDK_INIT == INITING || is_dpdk_intr_thread()){
        return g_syscall.listen(sockfd, backlog);
    }

    (void)backlog;
    Api::listen(sockfd);
    return 0;
}

int accept(int sockfd, struct sockaddr *addr, socklen_t *addrlen){
    if (DPDK_INIT == UNINIT){
        dpdk_init();
    }else if (DPDK_INIT == INITING || is_dpdk_intr_thread()){
        return g_syscall.accept(sockfd, addr, addrlen);
    }
    (void)addrlen;
    if (addr != nullptr){
        assert(!"accept addr is not nullptr");
    }
    return Api::accept(sockfd);
}

ssize_t send(int sockfd, const void *buf, size_t len, int flags){
    if (DPDK_INIT == UNINIT){
        dpdk_init();
    }else if (DPDK_INIT == INITING || is_dpdk_intr_thread()){
        return g_syscall.send(sockfd, buf, len, flags);
    }

    (void)flags;
    Api::send(sockfd, std::string{(char*)buf, len});
    return len;
}

ssize_t recv(int sockfd, void *buf, size_t len, int flags){
    if (DPDK_INIT == UNINIT){
        dpdk_init();
    }else if (DPDK_INIT == INITING || is_dpdk_intr_thread()){
        return g_syscall.recv(sockfd, buf, len, flags);
    }

    (void)flags;
    std::string msg = Api::recv(sockfd, (uint32_t)len);
    if (msg.length() == 0){
        return 0;
    }
    rte_memcpy(buf, msg.data(), msg.length());
    return msg.length();
}

int epoll_create(int size){
    if (DPDK_INIT == UNINIT){
        dpdk_init();
    }else if (DPDK_INIT == INITING || is_dpdk_intr_thread()){
        return g_syscall.epoll_create(size);
    }

    (void)size;
    std::shared_ptr<Epoll> epl = Epoll::create_epoll();
    return epl->epfd;
}


int epoll_ctl(int epfd, int op, int fd, struct epoll_event *event){
    if (DPDK_INIT == UNINIT){
        dpdk_init();
    }else if (DPDK_INIT == INITING || is_dpdk_intr_thread()){
        return g_syscall.epoll_ctl(epfd, op, fd, event);
    }
    (void)event;
    std::shared_ptr<void> ptr = FileDescriptor::get_instance().get_info(epfd);
    Epoll* epl = (Epoll*)ptr.get();
    if (op == EPOLL_CTL_ADD){
        epl->add(fd);
    }else{
        assert(!"unknown epoll event");
    }
    return 0;
}


int epoll_wait(int epfd, struct epoll_event *events, int maxevents, int timeout){
    if (DPDK_INIT == UNINIT){
        dpdk_init();
    }else if (DPDK_INIT == INITING || is_dpdk_intr_thread()){
        return g_syscall.epoll_wait(epfd, events, maxevents, timeout);
    }

    (void)timeout;
    std::shared_ptr<void> ptr = FileDescriptor::get_instance().get_info(epfd);
    Epoll* epl = (Epoll*)ptr.get();
    std::vector<int> vec(maxevents);
    int n = epl->wait(vec.data(), maxevents);
    for (int i = 0; i < n; ++i){
        struct epoll_event ev{};
        ev.data.fd = vec[i];
        std::shared_ptr<void> ptr = FileDescriptor::get_instance().get_info(vec[i]);
        TcpSocket* socket = (TcpSocket*)ptr.get();
        if (socket->status == Fd::READY_IN){
            ev.events = EPOLLIN;
        }else if(socket->status == Fd::READY_OUT){
            ev.events = EPOLLOUT;
        }else{
            assert(!"unknown event");
        }
        events[i] = ev;
    }
    return n;
}


#ifdef __cplusplus
}
#endif
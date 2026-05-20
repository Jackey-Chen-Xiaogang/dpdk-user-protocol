#include "interface.hpp"
#include "protocol.hpp"
#include "posix/fd.hpp"
#include "./infra/comm.hpp"
#include "posix/socket.hpp"
#include "interface.h"
#include "dpdkburst.hpp"
#include <memory>
#include "infra/SharedString.hpp"

TcpSocket::TcpSocket(    
uint32_t srcip_,
uint16_t srcport_,
uint32_t tarip_,
uint16_t tarport_,
int protocol_):Socket(srcip_, srcport_, tarip_, tarport_, protocol_),rx_win(65000), ResendTimer(), AliveTimer(this) , ClosingTimer(this), WindowTimer(this), recdmap("recdmap" + std::to_string(Utils::get_cnt())){
    tcp_status = TCP::CLOSED;
}

void Api::listen(int fd){
    SharedPtr<void> ptr = FileDescriptor::get_instance().get_info(fd);
    TcpSocket* socket = (TcpSocket*)ptr.get();
    if (socket->protocol != IPPROTO_TCP || socket->tcp_status != TCP::TcpStatus::CLOSED){
        return;
    }
    Utils::get_tcp_map()[{socket->srcip, socket->srcport, 0, 0}] = fd;
    TCP::get_connected_list().try_emplace(fd);
    socket->tcp_status = TCP::TcpStatus::LISTEN;
    // socket->ResendTimer.stop();
}

int Api::accept(int fd, struct sockaddr *addr = nullptr, socklen_t *addrlen = nullptr){
    int n = 0;
    int* new_fd;
    n = TCP::get_connected_list()[fd].sc_dequeue((void**)&new_fd, 1, nullptr);
    if (n != 0){
        n = *new_fd;
        rte_free(new_fd);
        if (addr != nullptr){
            SharedPtr<void> ptr = FileDescriptor::get_instance().get_info(n);
            TcpSocket* new_socket = (TcpSocket*)ptr.get();
            struct sockaddr_in* client_addr_in = (struct sockaddr_in*)addr;
            client_addr_in->sin_family = AF_INET;
            client_addr_in->sin_addr.s_addr = htonl(new_socket->tarip);
            client_addr_in->sin_port = htons(new_socket->tarport);
            *addrlen = sizeof(struct sockaddr_in);
        }
    }else{
        SharedPtr<void> ptr = FileDescriptor::get_instance().get_info(fd);
        TcpSocket* sock = (TcpSocket*)ptr.get();
        sock->status = Fd::UNREADY;
        errno = EAGAIN;
        return -1;
    }
    return n;
}

SharedString Api::recv(int fd, uint32_t len) {

    SharedString result;

    SharedPtr<void> ptr = FileDescriptor::get_instance().get_info(fd);
    TcpSocket* socket = (TcpSocket*)ptr.get();
    if (socket->tcp_status != TCP::ESTABLISHED){
        std::cout << "try to recv when status is not established\n";
        return {};
    }
    // if (socket == nullptr){
    //     assert(!"null socket");
    // }
    TcpMsg* current_msg = nullptr;
    while (socket->rcvbuf->count() != 0) {
        socket->rcvbuf->sc_dequeue((void**)&current_msg, 1, nullptr);
        socket->recv_buffer.append(current_msg->msg);
        current_msg->~TcpMsg();
        rte_free(current_msg);
    }
    socket->status = Fd::UNREADY;
    if (socket->recv_buffer.size() <= len){
        result = std::move(socket->recv_buffer);
    }else{
        result = socket->recv_buffer.substr(0, len);
        socket->recv_buffer.erase(0, len);
    }
    if (result.size() == 0){
        errno = EAGAIN;
    }
    return result;
}

void Api::close(int fd){
    SharedPtr<void> ptr = FileDescriptor::get_instance().get_info(fd);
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
            sock->tcp_status = TCP::FIN_WAIT_1;
            struct rte_mbuf* m = TCP::encode_packet(sock);
            ++sock->sent_seq;
            socket->ResendTimer.add(m);
            Utils::SendPkg(m);
        }else if (sock->tcp_status == TCP::CLOSE_WAIT){
            struct rte_mbuf* m = TCP::encode_packet(sock);
            ++sock->sent_seq;
            sock->tcp_status = TCP::CLOSING;
            socket->ResendTimer.add(m);
            Utils::SendPkg(m);
        }
    }
}

int Api::send(int fd, const SharedString &strr){
    std::string_view str(strr);
    
    SharedPtr<void> ptr = FileDescriptor::get_instance().get_info(fd);
    TcpSocket* socket = (TcpSocket*)ptr.get();

    if (socket->tcp_status != TCP::ESTABLISHED){
        assert(!"status is not established");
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
        // socket->WindowTimer.stop();
        socket->ResendTimer.add(m);
        Utils::SendPkg(m);
    }
    return (int)str.size();
}

int Api::connect(int fd){
    SharedPtr<void> ptr = FileDescriptor::get_instance().get_info(fd);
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
std::atomic<bool> g_syscall_init;

// 运行期自动捕获 ID 的示例
// pthread_t g_dpdk_intr_tid = 0;

// bool is_dpdk_intr_thread() {
//     if (g_dpdk_intr_tid == 0) {
//         // 第一次运行，检查名字
//         char name[16] = {0};
//         pthread_getname_np(pthread_self(), name, sizeof(name));
//         if (strcmp(name, "dpdk-intr") == 0) {
//             g_dpdk_intr_tid = pthread_self(); 
//             return true;
//         }
//         return false;
//     }
//     // 后续直接比对 ID
//     return pthread_equal(g_dpdk_intr_tid, pthread_self());
// }

void init_ready() {
    if (rte_eal_process_type() != RTE_PROC_PRIMARY){
        assert(!"ready init failed");
    }
    const rte_memzone *mz = rte_memzone_reserve("ready_flag",
                                                 sizeof(std::atomic<bool>),
                                                 rte_socket_id(), 0);
    if (mz == nullptr) {
        assert(!"init_ready: rte_memzone_reserve failed");
    }
    new (mz->addr) std::atomic<bool>();
}

std::atomic<bool>& get_ready() {
    static std::atomic<bool>* atom = []() -> std::atomic<bool>* {
        const rte_memzone *mz = rte_memzone_lookup("ready_flag");
        if (mz == nullptr) {
            assert(!"ready_flag memzone not found. Call init_ready() first.");
        }
        return static_cast<std::atomic<bool>*>(mz->addr);
    }();
    return *atom;
}

#ifdef __cplusplus
extern "C" {
#endif


void primary_init(){
    TCP::init_connected_list();
    Utils::init_shared_tcp_map();
    FileDescriptor::fd_init();
    init_ready();
    Utils::init_cnt();
    TCP::init_callback_map();
    DPDKMempool::init_mempool();
    ARP::init_arp_table();
}

void secondary_init(){
    struct rte_ring* ring = rte_ring_lookup("protocol to burst");
    if (ring == nullptr){
        assert(!"failed to look up ring protocol to burst");
    }
    Utils::ProtocolToBurst = (RingBuffer*)rte_malloc("ring protocol to burst", sizeof(Utils::ProtocolToBurst), 0);
    new (Utils::ProtocolToBurst) RingBuffer(ring);
}

int _rte_lcore_id(){   //给dlsym使用
    return rte_lcore_id();
}

bool is_ready(){
    return get_ready().load();
}

int dpdk_thread(void* arg){         //不能用静态变量然后发送给其他线程运行，不知道是为何
    (void)arg;
    unsigned lid = rte_lcore_id();
    DPDKBurst server;
    server.PortInit(0,0,0);
	rte_timer_subsystem_init();
	Protocol protocol(server.get_protocol_to_burst_ring(), server.get_burst_to_protocol_ring());
	TCP tcp(protocol.get_ptot());
	lid = rte_get_next_lcore(lid, 1, 0);
	int ret =  rte_eal_remote_launch(protocol.process, &protocol, lid);
    if (ret != 0){
        assert(!"remote launch failed");
    }
	lid = rte_get_next_lcore(lid, 1, 0);
	Utils::tcpcore = lid;
	ret = rte_eal_remote_launch(tcp.launch, &tcp, lid);
    if (ret != 0){
        assert(!"remote launch failed");
    }
    get_ready().store(true);
    server.run();
    return 0;
}

int c_socket(int domain, int type, int protocol){
    (void)protocol;
    if (domain != AF_INET || type != SOCK_STREAM){
        return g_syscall.socket(domain, type, protocol);
    }
    int fd = FileDescriptor::get_instance().get_fd();
    return fd;
}

int assign_socket(int fd){
    if (FileDescriptor::get_instance().get_fd(fd) == false){
        return FileDescriptor::get_instance().get_fd();
    }
    return fd;
}

int c_bind(int sockfd, const struct sockaddr *addr, socklen_t addrlen){
    (void)addrlen;
    if (addr->sa_family != AF_INET){
        std::cout << addr->sa_family << "\n";
        assert("protocol is not ipv4");
    }
    struct sockaddr_in* addrin = (struct sockaddr_in*) addr;
    TcpSocket* socket = TcpSocket::get_tcp_socket(htonl(addrin->sin_addr.s_addr), ntohs(addrin->sin_port), 0, 0);
    FileDescriptor::get_instance().insert(sockfd, (void*)socket);
    return 0;
}

int c_listen(int sockfd, int backlog){
    (void)backlog;
    Api::listen(sockfd);
    return 0;
}

int c_accept(int sockfd, struct sockaddr *addr, socklen_t *addrlen){
    (void)addrlen;
    return Api::accept(sockfd, addr, addrlen);
}

int c_accept4(int sockfd, struct sockaddr *addr, socklen_t *addrlen, int flags){
    (void)flags;
    return Api::accept(sockfd, addr, addrlen);
}

ssize_t c_send(int sockfd, const void *buf, size_t len, int flags){
    if (sockfd < 100){
        return g_syscall.send(sockfd, buf, len, flags);
    }
    (void)flags;
    Api::send(sockfd, SharedString{(char*)buf, len});
    return len;
}

ssize_t c_recv(int sockfd, void *buf, size_t len, int flags){
    if (sockfd < 100){
        return g_syscall.recv(sockfd, buf, len, flags);
    }

    (void)flags;
    SharedString msg = Api::recv(sockfd, (uint32_t)len);
    if (msg.length() == 0){
        return -1;
    }
    rte_memcpy(buf, msg.data(), msg.length());
    return msg.length();
}

int c_epoll_create(int size){
    return g_syscall.epoll_create(size);
}


int c_epoll_ctl(int epfd, int op, int fd, struct epoll_event *event){
    if (fd < 100){
        int ret = g_syscall.epoll_ctl(epfd, op, fd, event);
        // std::cout << ret << "\n";
        return ret;
    }
    if (FileDescriptor::get_instance().get_fd(epfd)){
        Epoll::create_epoll(epfd);
    }
    SharedPtr<void> ptr = FileDescriptor::get_instance().get_info(epfd);
    Epoll* epl = (Epoll*)ptr.get();
    if (op == EPOLL_CTL_ADD){
        epl->add(fd);
        epl->ev[fd] = *event;
    }else{
        assert(!"unknown epoll event");
    }
    return 0;
}

int c_epoll_wait(int epfd, struct epoll_event *events, int maxevents, int timeout){
    // if (is_dpdk_intr_thread()){
    //     return g_syscall.epoll_wait(epfd, events, maxevents, timeout);
    // }
    if (FileDescriptor::get_instance().check(epfd) == false){
        return g_syscall.epoll_wait(epfd, events, maxevents, timeout);
    }
    (void)timeout;
    SharedPtr<void> ptr = FileDescriptor::get_instance().get_info(epfd);
    Epoll* epl = (Epoll*)ptr.get();
    std::vector<int> vec(maxevents);
    int n = epl->wait(vec.data(), maxevents);
    for (int i = 0; i < n; ++i){
        events[i] = epl->ev[vec[i]];
    }
    return n;
}

ssize_t c_read(int fd, void *buf, size_t count){
    // if (is_dpdk_intr_thread()){
    //     return g_syscall.read(fd, buf, count);
    // }
    return c_recv(fd, buf, count, 0);
}

ssize_t c_write(int fd, const void *buf, size_t count){
    return c_send(fd, buf, count, 0);
}

int c_setsockopt(int sockfd, int level, int optname, const void *optval, socklen_t optlen){
    (void)sockfd;
    (void)level;
    (void)optname;
    (void)optval;
    (void)optlen;
    return 0;
}
#ifdef __cplusplus
}
#endif
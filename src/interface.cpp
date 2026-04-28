#include "interface.hpp"
#include "protocol.hpp"
#include "posix/fd.hpp"
#include "./infra/comm.hpp"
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
    std::cout << "recv: " << fd << "\n";
    TcpMsg* current_msg = nullptr;
    while (socket->rcvbuf->count() != 0) {
        socket->rcvbuf->sc_dequeue((void**)&current_msg, 1, nullptr);
        socket->recv_buffer.append(current_msg->msg);
        delete current_msg;
    }
    if (socket->recv_buffer.empty() == 1){
        socket->status = Fd::UNREADY;
        return result;
    }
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

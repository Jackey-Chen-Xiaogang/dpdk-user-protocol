#pragma once

#include "posix/socket.hpp"
#include "posix/fd.hpp"
#include "interface.h"
#include "infra/SharedPtr.hpp"
#include "infra/SharedString.hpp"

class Api{
private:
public:
    static int socket(const char* srcip, uint16_t srcport, const char* tarip, uint16_t tarport, int protocol){
        uint32_t tip = Utils::ip_to_uint32(tarip);
        uint32_t sip = Utils::ip_to_uint32(srcip);
        int fd = FileDescriptor::get_instance().get_fd();

        if (protocol == IPPROTO_TCP){
            TcpSocket* socket = TcpSocket::get_tcp_socket(sip, srcport, tip, tarport);
            FileDescriptor::get_instance().insert(fd, (void*)socket);
            Utils::get_tcp_map()[{socket->srcip, socket->srcport, socket->tarip, socket->tarport}] = fd;
        }else if (protocol == IPPROTO_UDP){
            Socket* socket = Socket::get_socket(sip, srcport, tip, tarport, protocol);
            FileDescriptor::get_instance().insert(fd, (void*)socket);
            Utils::get_udp_map()[socket->srcport] = fd;
        }
        return fd;
    }

    static int socket(const char* srcip, uint16_t srcport){
        uint32_t sip = Utils::ip_to_uint32(srcip);
        TcpSocket* socket = TcpSocket::get_tcp_socket(sip, srcport, 0, 0);
        int fd = FileDescriptor::get_instance().get_fd();
        FileDescriptor::get_instance().insert(fd, (void*)socket);
        return fd;
    }

    static struct rte_mbuf* recvfrom(int sockfd){
        int n = 0;
        struct rte_mbuf* m = nullptr;
        while (n == 0){
            SharedPtr<void> ptr = FileDescriptor::get_instance().get_info(sockfd);
            Socket* socket = (Socket*)ptr.get();
            n = socket->rcvbuf->sc_dequeue((void**)&m, 1, nullptr);
        }
        return m;
    }

    static void sendto(struct rte_mbuf* mbuf){
        Utils::ProtocolToBurst->sp_enqueue((void**)&mbuf, 1, nullptr);
    }

    static void close(int fd);

    static void listen(int fd);

    static int accept(int fd, struct sockaddr *addr, socklen_t *addrlen);

    static SharedString recv(int fd, uint32_t len);
    // static void send(struct rte_mbuf* mbuf){
    //     Utils::ProtocolToBurst->mp_enqueue((void**)&mbuf, 1, NULL);
    // }
    static int send(int fd, const SharedString& str);

    static int connect(int fd);

    static int accept4(int fd, struct sockaddr *addr, socklen_t *addrlen, int flags);
};

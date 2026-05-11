#pragma once
#include <rte_eal.h>
#include <rte_mempool.h>
#include <rte_mbuf.h>
#include <rte_ethdev.h>
#include <iostream>
#include <atomic>
#include <dlfcn.h>
#include <sys/socket.h>
#include <sys/epoll.h>
#include "protocol/arp.hpp"
#include "protocol.hpp"
#include "infra/mempool.hpp"
#include "infra/ringbuffer.hpp"

// typedef int (*socket_t)(int domain, int type, int protocol);
// typedef int (*bind_t)(int sockfd, const struct sockaddr *addr, socklen_t addrlen);
// typedef int (*listen_t)(int sockfd, int backlog);
// typedef int (*accept_t)(int sockfd, struct sockaddr *addr, socklen_t *addrlen);
// typedef int (*accept4_t)(int sockfd, struct sockaddr *addr, socklen_t *addrlen, int);
// typedef ssize_t (*send_t)(int sockfd, const void *buf, size_t len, int flags);
// typedef ssize_t (*recv_t)(int sockfd, void *buf, size_t len, int flags);
// typedef int (*epoll_create_t)(int size);
// typedef int (*epoll_ctl_t)(int epfd, int op, int fd, struct epoll_event *event);
// typedef int (*epoll_wait_t)(int epfd, struct epoll_event *events, int maxevents, int timeout);
// typedef int (*setsockopt_t)(int sockfd, int level, int optname, const void *optval, socklen_t optlen);
// typedef ssize_t (*read_t)(int fd, void *buf, size_t count);
// typedef ssize_t (*write_t)(int fd, const void *buf, size_t count);

// socket_t posix_socket = nullptr;
// bind_t posix_bind = nullptr;
// listen_t posix_listen = nullptr;
// accept_t posix_accept = nullptr;
// accept4_t posix_accept4 = nullptr;
// send_t posix_send = nullptr;
// recv_t posix_recv = nullptr;
// epoll_create_t posix_epoll_create = nullptr;
// epoll_ctl_t posix_epoll_ctl = nullptr;
// epoll_wait_t posix_epoll_wait = nullptr;
// setsockopt_t posix_setsockopt = nullptr;
// read_t posix_read = nullptr;
// write_t posix_write = nullptr;

// static void __attribute__((constructor)) _dpdk_init_posix(){
//     dlerror();
//     posix_socket = (socket_t)dlsym(RTLD_NEXT, "socket");
//     posix_bind = (bind_t)dlsym(RTLD_NEXT, "bind");
//     posix_listen = (listen_t)dlsym(RTLD_NEXT, "listen");
//     posix_accept = (accept_t)dlsym(RTLD_NEXT, "accept");
//     posix_accept4 = (accept4_t)dlsym(RTLD_NEXT, "accept4");
//     posix_send = (send_t)dlsym(RTLD_NEXT, "send");
//     posix_recv = (recv_t)dlsym(RTLD_NEXT, "recv");
//     posix_epoll_create = (epoll_create_t)dlsym(RTLD_NEXT, "epoll_create");
//     posix_epoll_ctl = (epoll_ctl_t)dlsym(RTLD_NEXT, "epoll_ctl");
//     posix_epoll_wait = (epoll_wait_t)dlsym(RTLD_NEXT, "epoll_wait");
//     posix_setsockopt = (setsockopt_t)dlsym(RTLD_NEXT, "setsockopt");
//     posix_read = (read_t)dlsym(RTLD_NEXT, "read");
//     posix_write = (write_t)dlsym(RTLD_NEXT, "write");

//     const char *error = dlerror();
//     if (error != NULL) {
//         fprintf(stderr, "%s", error);
//         assert(0);
//     }
// }

// int socket(int domain, int type, int protocol){
//     // std::cout << "1111\n";
//     return posix_socket(domain, type, protocol);
// }

// int bind(int sockfd, const struct sockaddr *addr, socklen_t addrlen){
//     return posix_bind(sockfd, addr, addrlen);
// }

// int listen(int sockfd, int backlog){
//     return posix_listen(sockfd, backlog);
// }

// int accept(int sockfd, struct sockaddr *addr, socklen_t *addrlen){
//     return posix_accept(sockfd, addr, addrlen);
// }

// int accept4(int sockfd, struct sockaddr *addr, socklen_t *addrlen, int flags){
//     return posix_accept4(sockfd, addr, addrlen, flags);
// }

// ssize_t send(int sockfd, const void *buf, size_t len, int flags){
//     return posix_send(sockfd, buf, len, flags);
// }

// ssize_t recv(int sockfd, void *buf, size_t len, int flags){
//     return posix_recv(sockfd, buf, len, flags);
// }

// int epoll_create(int size){
//     return posix_epoll_create(size);
// }


// int epoll_ctl(int epfd, int op, int fd, struct epoll_event *event){
//     return posix_epoll_ctl(epfd, op, fd, event);
// }

// int epoll_wait(int epfd, struct epoll_event *events, int maxevents, int timeout){
//     return posix_epoll_wait(epfd, events, maxevents, timeout);
// }

// ssize_t read(int fd, void *buf, size_t count){
//     return posix_read(fd, buf, count);
// }

// ssize_t write(int fd, const void *buf, size_t count){
//     return posix_write(fd, buf, count);
// }

// int setsockopt(int sockfd, int level, int optname, const void *optval, socklen_t optlen){
//     return posix_setsockopt(sockfd, level, optname, optval, optlen);
// }


class DPDKBurst{
inline static constexpr struct rte_eth_conf default_rte_eth_conf = [](){
    auto conf = rte_eth_conf{};
    conf.rxmode.mtu = RTE_ETHER_MAX_LEN;
    return conf;
}();

inline static constexpr uint16_t default_burst_size = 128;
inline static constexpr uint16_t default_rx_nums = 1;
inline static constexpr uint16_t default_tx_nums = 1;
inline static constexpr uint16_t default_desc = 128*2;
private:
    alignas(alignof(RingBuffer)) 
    std::byte in_ring_mem_[sizeof(RingBuffer)];
    std::byte out_ring_mem_[sizeof(RingBuffer)];
    RingBuffer* BurstToProtocol = nullptr;
    RingBuffer* ProtocolToBurst = nullptr;

    // std::atomic<bool> ready_;
public:
    // bool ready(){
    //     return ready_;
    // }

    RingBuffer*& get_burst_to_protocol_ring(){
        return BurstToProtocol;
    }

    RingBuffer*& get_protocol_to_burst_ring(){
        return ProtocolToBurst;
    }

    DPDKBurst(){}
    ~DPDKBurst(){
        int ret = rte_eth_dev_stop(Utils::portid);
        if (ret < 0) {
            rte_exit(EXIT_FAILURE, "Fail to stop port: %s\n", rte_strerror(rte_errno));
        }
        ret = rte_eth_dev_close(Utils::portid);
        if (ret < 0) {
            rte_exit(EXIT_FAILURE, "Fail to close port\n");
        }

	    DPDKMempool::get_instance().destroy(); //destroy before destroy eal and after destroy dev or it will be a seg fault
        ARP::get_timer().stop();

        ret = rte_eal_cleanup();
        if (ret < 0) {
            rte_exit(EXIT_FAILURE, "Fail to clean eal: %s\n", rte_strerror(rte_errno));
        }
        printf("Sucessfully destroy dpdk server\n");
    }

    void PortInit(
        uint16_t portid,
        uint16_t rx_queue_id,
        uint16_t tx_queue_id,
        uint16_t rx_nums = default_rx_nums,
        uint16_t tx_nums = default_tx_nums,
        uint16_t nb_rx_desc = default_desc,
        uint16_t nb_tx_desc = default_desc,
        uint16_t burst_size = default_burst_size,
        const rte_eth_rxconf* rx_conf = nullptr,
        const rte_eth_txconf* tx_conf = nullptr,
        const struct rte_eth_conf* eth_conf = &default_rte_eth_conf
    ){
        Utils::portid = portid;
        Utils::rx_queue_id = rx_queue_id;
        Utils::tx_queue_id = tx_queue_id;
        Utils::rx_nums = rx_nums;
        Utils::tx_nums = tx_nums;
        Utils::nb_rx_desc = nb_rx_desc;
        Utils::nb_tx_desc = nb_tx_desc;
        Utils::burst_size = burst_size;

        int cnt = rte_eth_dev_count_avail();
        if (cnt == 0){
            rte_exit(EXIT_FAILURE, "No available eth found\n");
        }

       if (!rte_eth_dev_is_valid_port(Utils::portid)) {
            rte_exit(EXIT_FAILURE, "Port %u invalid\n", Utils::portid);
        }

        struct rte_eth_dev_info dev_info;
        int ret = rte_eth_dev_info_get(Utils::portid, &dev_info);   //获取网卡信息
        if (ret != 0){
            rte_exit(EXIT_FAILURE, "Get dev info failed: %s\n", rte_strerror(rte_errno));
        }

        ret = rte_eth_dev_configure(
            Utils::portid, 
            Utils::rx_nums, 
            Utils::tx_nums, 
            eth_conf);
        if (ret != 0){
            rte_exit(EXIT_FAILURE, "Eth dev configs failed: %s\n", rte_strerror(rte_errno));
        }

        ret = rte_eth_rx_queue_setup(
            Utils::portid, 
            Utils::rx_queue_id, 
            Utils::nb_rx_desc, 
            rte_eth_dev_socket_id(Utils::portid),
            rx_conf,
            DPDKMempool::get_instance().data()
        );
        if (ret != 0){
            rte_exit(EXIT_FAILURE, "Rx queue set up failed: %s\n", rte_strerror(rte_errno));
        }

        if (rte_eth_tx_queue_setup(
            Utils::portid, Utils::tx_queue_id, Utils::nb_tx_desc,
            rte_eth_dev_socket_id(Utils::portid), tx_conf) != 0) {
            rte_exit(EXIT_FAILURE, "TX queue setup failed\n");
        }

        ret = rte_eth_dev_start(Utils::portid);
        if (ret < 0){
            rte_exit(EXIT_FAILURE, "Can't start port: %s\n", rte_strerror(rte_errno));
        }

        if (rte_eth_promiscuous_enable(Utils::portid) < 0){
            rte_exit(EXIT_FAILURE, "Fail to enable promiscuous: %s\n", rte_strerror(rte_errno));
        }

        ProtocolToBurst = new (&in_ring_mem_)RingBuffer{"burst to protocol", RING_F_SC_DEQ | RING_F_SP_ENQ};
        BurstToProtocol = new (&out_ring_mem_)RingBuffer{"protocol to burst", RING_F_SC_DEQ | RING_F_SP_ENQ};
        if (!ProtocolToBurst || !BurstToProtocol){
            assert(0);
        }
        Utils::ProtocolToBurst = ProtocolToBurst;
        return;
    }

    int run(){
        std::cout << "server running\n";
        struct rte_mbuf* mbufs[Utils::burst_size];
        // DPDKBurst* self = static_cast<DPDKBurst*>(arg);
        // self->PortInit(0, 0, 0);
        // struct rte_eth_link lk{};
        // int ret = rte_eth_link_get(Utils::portid, &lk);
        // if (ret < 0){
        //     assert(0);
        // }
        // while (lk.link_status != RTE_ETH_LINK_UP){
        //     ret = rte_eth_link_get(Utils::portid, &lk);
        //     if (ret < 0){
        //         assert(0);
        //     }
        // } 
        // self->ready_ = true;
        while (1){
            uint16_t num_rcvd = rte_eth_rx_burst(Utils::portid, Utils::rx_queue_id, mbufs, Utils::burst_size);
            // if (num_rcvd > 0){
            //     std::cout << "burst to protocol\n";
            // }
            if (num_rcvd > 0){
                // std::cout << num_rcvd << "\n";
                // std::cout << Utils::portid << " " << Utils::rx_queue_id << " " << Utils::burst_size << "\n";
                BurstToProtocol->sp_enqueue((void**)mbufs, num_rcvd, NULL);
            }
            num_rcvd = (uint16_t)ProtocolToBurst->sc_dequeue((void**)mbufs, (unsigned)Utils::burst_size, NULL);
            if (num_rcvd > 0){
                uint16_t ret = rte_eth_tx_burst(Utils::portid, Utils::tx_queue_id, mbufs, num_rcvd);
                if (ret < num_rcvd){
                    std::cout << "failed to burst\n";
                }
            }
            ARP::get_timer().tick();
        }
        std::cout << "Burst loop quit\n";
        return 0;
    }
};


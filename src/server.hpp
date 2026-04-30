#pragma once
#include "utils.hpp"
#include "interface.hpp"

int echo(void* arg){
    (void)arg;
    std::cout << "Echo lunch\n";
    int fd = Api::socket("192.168.56.101", 2000, "192.168.56.1", 8888, IPPROTO_UDP);
    while (1){
        struct rte_mbuf* m = Api::recvfrom(fd);
        Api::sendto(m);
    }
    std::cout << "echo quit\n";
    return 0;
}

int tcp_accept(void* arg){
    (void)arg;
    std::cout << "tcp accept launch\n";
    int fd = Api::socket("192.168.56.101", 2000);
    Api::listen(fd);
    int new_fd = Api::accept(fd);
    std::string msg = Api::recv(new_fd, 20);
    std::cout << std::string{msg} << "\n";
    Api::send(new_fd, {"hello from dpdk server"});
    while(1);
    std::cout << "tcp accept quit";
    return 0;
}

int tcp_echo(void* arg){
    (void)arg;
    int fd = Api::socket("192.168.56.101", 2000);
    Api::listen(fd);
    int fd1 = Api::accept(fd);
    while (1){
        std::string msg = Api::recv(fd1, 1024);
        std::cout << msg << "\n";
        Api::send(fd1, msg);
    }
    std::cout << "tcp echo quit\n";
    close(fd1);
    return 0;
}

int tcp_connect(void* arg){
    (void)arg;
    int fd = Api::socket("192.168.56.101", 2000, "192.168.56.1", 8081, IPPROTO_TCP);
    if (Api::connect(fd) < 0){
        assert(0);
    }
    Api::send(fd, "hello");
    Api::close(fd);
    return 0;
}

int tcp_closewait(void* arg){
    (void)arg;
    int fd = Api::socket("192.168.56.101", 2000, "192.168.56.1", 8081, IPPROTO_TCP);
    Api::listen(fd);
    int fd1 = Api::accept(fd);
    Api::close(fd1);
    return 0;
}

int tcp_sendlongpassage(void* arg){
    (void)arg;
    int fd = Api::socket("192.168.56.101", 2000, "192.168.56.1", 8081, IPPROTO_TCP);
    Api::listen(fd);
    int fd1 = Api::accept(fd);
    std::string str(5000, '1');
    Api::send(fd1, str);
    Api::close(fd1);
    return 0;
}

int tcp_epoll(void*arg){
    (void)arg;
    int listenfd = Api::socket("192.168.56.101", 2000, "192.168.56.1", 8081, IPPROTO_TCP);
    Api::listen(listenfd);
    std::shared_ptr<Epoll> epl = Epoll::create_epoll();
    epl->add(listenfd);
    int arr[128];
    while (1){
        int n = epl->wait(arr, 128);
        for (int i = 0; i < n; ++ i){
            int fd = arr[i];
            std::shared_ptr<void> ptr = FileDescriptor::get_instance().get_info(fd);
            TcpSocket* socket = (TcpSocket*)ptr.get();
            if (socket->status == Fd::READY_IN){
                if (fd == listenfd){
                    int new_fd = 0;
                    while (1){
                        new_fd = Api::accept(fd);
                        if (new_fd < 0){
                            break;
                        }
                        epl->add(new_fd);
                    }
                }else{
                    std::string msg = Api::recv(fd, 64);
                    Api::send(fd, msg);
                }
            }
        }
    }
    return 0;
}

#include "interface.h"

int c_accept(void* arg){
    (void)arg;
    int server_sock, client_sock;
    struct sockaddr_in server_addr;//, client_addr;
    // socklen_t addr_len = sizeof(client_addr);
    char buffer[1024];
    int byte_count;
    server_sock = socket(AF_INET, SOCK_STREAM, 0);
    if (server_sock == -1) {
        perror("socket creation failed");
        exit(EXIT_FAILURE);
    }

    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;      // IPv4
    server_addr.sin_addr.s_addr = INADDR_ANY; // 监听所有网卡接口
    server_addr.sin_port = htons(2000);    // 绑定端口

    if (bind(server_sock, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("bind failed");
        exit(EXIT_FAILURE);
    }

    if (listen(server_sock, 1) < 0) {
        perror("listen failed");
        exit(EXIT_FAILURE);
    }

    printf("Server listening on port %d...\n", 2000);

    client_sock = accept(server_sock, nullptr, nullptr);
    if (client_sock < 0) {
        perror("accept failed");
        exit(EXIT_FAILURE);
    }
    printf("Client connected!\n");

    while (1) {
        memset(buffer, 0, 1024); 

        byte_count = (int)recv(client_sock, buffer, 1023, 0);
        
        if (byte_count > 0) {
            send(client_sock, buffer, byte_count, 0);
        } else if (byte_count == 0) {
            printf("Client disconnected.\n");
            break; 
        } else {
            perror("read error");
            break;
        }
    }
    return 0;
}
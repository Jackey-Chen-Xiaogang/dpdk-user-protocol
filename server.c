#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/epoll.h>
#include <fcntl.h>
#include <errno.h>
#include <pthread.h>
#include <sys/resource.h>
#include <sys/types.h>
#include <sys/wait.h>

#define PORT 2000           // 服务器监听的端口
#define MAX_EVENTS 10       // epoll_wait 一次最多处理的事件数
#define BUFFER_SIZE 5000   // 数据缓冲区大小

// void* my_thread_function(void* arg) {
//     while(1);
//     return NULL;
// }

void enable_core_dump(void) {
    struct rlimit core_limits = { RLIM_INFINITY, RLIM_INFINITY };
    if (setrlimit(RLIMIT_CORE, &core_limits) != 0) {
        perror("setrlimit failed, cannot generate core");
        exit(EXIT_FAILURE);   // 如果失败，直接退出并告知原因
    }
    // 再次读取确认
    struct rlimit cur;
    getrlimit(RLIMIT_CORE, &cur);
    if (cur.rlim_cur == 0) {
        fprintf(stderr, "Core limit still 0, sudo may have locked it\n");
        exit(EXIT_FAILURE);
    }
}
int main() {
    int server_fd, epoll_fd;
    struct sockaddr_in server_addr;
    struct epoll_event event, events[MAX_EVENTS];

    // 1. 创建服务器 socket
    if ((server_fd = socket(AF_INET, SOCK_STREAM, 0)) == 0) {  // dpdk已经初始化  rte_eal_init
        perror("socket failed");
        exit(EXIT_FAILURE);
    }

    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = inet_addr("192.168.56.103");
    server_addr.sin_port = htons(PORT);

    if (bind(server_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("bind failed");
        //close(server_fd);
        exit(EXIT_FAILURE);
    }
    // 3. 开始监听
    if (listen(server_fd, SOMAXCONN) < 0) {
        perror("listen");
        //close(server_fd);
        exit(EXIT_FAILURE);
    }
    printf("Server listening on port %d\n", PORT);
    pid_t pid = fork();    //nginx 调用fork处理业务, 
    if (pid == 0){
        epoll_fd = epoll_create(1);
        if (epoll_fd == -1) {
            perror("epoll_create1");
            //close(server_fd);
            exit(EXIT_FAILURE);
        }
        event.events = EPOLLIN;
        event.data.fd = server_fd;
        if (epoll_ctl(epoll_fd, EPOLL_CTL_ADD, server_fd, &event) == -1) {
            perror("epoll_ctl: server_fd");
            //close(server_fd);
            //close(epoll_fd);
            exit(EXIT_FAILURE);
        }
        // 6. 主循环，等待并处理事件
        while (1) {
            // 等待事件发生，-1 表示永久阻塞
            int nfds = epoll_wait(epoll_fd, events, MAX_EVENTS, -1);
            if (nfds == -1) {
                if (errno == EINTR) {
                    // 被信号中断，继续等待
                    continue;
                }
                perror("epoll_wait");
                break;
            }
            for (int i = 0; i < nfds; i++) {
                if (events[i].data.fd == server_fd) {
                    struct sockaddr_in client_addr; // 1. 定义结构体来存储客户端信息
                    socklen_t client_len = sizeof(client_addr); // 2. 定义长度变量
                    int client_fd = accept(server_fd, (struct sockaddr*)&client_addr, &client_len);
                    while (client_fd > 0) {
                        event.events = EPOLLIN; 
                        event.data.fd = client_fd;
                        if (epoll_ctl(epoll_fd, EPOLL_CTL_ADD, client_fd, &event) == -1) {
                            perror("epoll_ctl: client_fd");
                            continue;
                        }
                        printf("New connection from %s:%d, fd: %d\n", inet_ntoa(client_addr.sin_addr), ntohs(client_addr.sin_port), client_fd);
                        client_fd = accept(server_fd, (struct sockaddr*)&client_addr, &client_len);
                    }
                }else {
                    int client_fd = events[i].data.fd;
                    char buffer[BUFFER_SIZE];
                    int ret = recv(client_fd, buffer, BUFFER_SIZE, 0);
                    while (ret > 0){
                        send(client_fd, buffer, ret, 0);
                        ret = recv(client_fd, buffer, BUFFER_SIZE, 0);
                    }
                    if (ret < 0 && errno != EAGAIN) {
                        if (errno != EAGAIN && errno != EWOULDBLOCK) {
                            perror("read");
                        }
                        epoll_ctl(epoll_fd, EPOLL_CTL_DEL, client_fd, NULL);
                    }
                }
            }
        }
        printf("Child process exiting\n");
    }else{
        int status;
        while(wait(&status) > 0){
            if (WIFEXITED(status)) {
                printf("✅ 子进程是正常退出的。\n");
                printf("   退出码为: %d\n", WEXITSTATUS(status));
            }
            // 情况二：子进程被信号异常终止
            else if (WIFSIGNALED(status)) {
                printf("❌ 子进程是被信号异常终止的。\n");
                printf("   终止它的信号编号为: %d\n", WTERMSIG(status));
            }
        }
        printf("parent process exiting\n");
    }

    return 0;
}
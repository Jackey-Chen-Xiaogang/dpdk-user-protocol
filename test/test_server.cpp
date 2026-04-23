#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <sys/epoll.h>
#include <arpa/inet.h>

#define PORT 2000
#define MAX_EVENTS 1024

int main() {
    // 1. 创建监听 socket
    int lfd = socket(AF_INET, SOCK_STREAM, 0);

    // 地址复用
    int opt = 1;
    setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    // 绑定
    struct sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(PORT);
    bind(lfd, (struct sockaddr *)&addr, sizeof(addr));

    // 监听
    listen(lfd, 128);

    // 2. 创建 epoll
    int epfd = epoll_create1(0);

    // 添加监听 fd 到 epoll
    struct epoll_event ev, events[MAX_EVENTS];
    ev.events = EPOLLIN;
    ev.data.fd = lfd;
    epoll_ctl(epfd, EPOLL_CTL_ADD, lfd, &ev);

    printf("epoll echo server running on 0.0.0.0:%d\n", PORT);

    while (1) {
        // 等待事件
        int n = epoll_wait(epfd, events, MAX_EVENTS, -1);

        for (int i = 0; i < n; i++) {
            int fd = events[i].data.fd;

            // 新连接
            if (fd == lfd) {
                int cfd = accept(lfd, NULL, NULL);
                ev.events = EPOLLIN | EPOLLET; // 边缘触发
                ev.data.fd = cfd;
                epoll_ctl(epfd, EPOLL_CTL_ADD, cfd, &ev);
            }
            // 客户端消息
            else {
                char buf[1024];
                int len = recv(fd, buf, sizeof(buf), 0);

                if (len <= 0) {
                    close(fd);
                    epoll_ctl(epfd, EPOLL_CTL_DEL, fd, NULL);
                } else {
                    // 直接回显
                    send(fd, buf, len, 0);
                }
            }
        }
    }

    close(lfd);
    close(epfd);
    return 0;
}

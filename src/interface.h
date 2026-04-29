#ifndef INTERFACE_H
#define INTERFACE_H

#include <sys/types.h>          // 定义 socklen_t, ssize_t 等类型
#include <sys/socket.h>         // 定义 sockaddr, send, recv, accept, listen
#include <sys/epoll.h>          // 定义 epoll_event

#ifdef __cplusplus
extern "C" {
#endif

int listen(int sockfd, int backlog);

int accept(int sockfd, struct sockaddr *addr, socklen_t *addrlen);

ssize_t send(int sockfd, const void *buf, size_t len, int flags);

ssize_t recv(int sockfd, void *buf, size_t len, int flags);

int epoll_create(int size);

int epoll_ctl(int epfd, int op, int fd, struct epoll_event *event);

int epoll_wait(int epfd, struct epoll_event *events, int maxevents, int timeout);

int socket(int domain, int type, int protocol);

int bind(int sockfd, const struct sockaddr *addr, socklen_t addrlen);

#ifdef __cplusplus
}
#endif

#endif
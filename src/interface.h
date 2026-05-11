#ifndef INTERFACE_H
#define INTERFACE_H

#include <sys/types.h>
#include <sys/socket.h>
#include <sys/epoll.h>
#include <dlfcn.h>
#include <cstdio>

#ifdef __cplusplus
extern "C" {
#endif

// --- 原有的系统调用声明 ---
int listen(int sockfd, int backlog);
int accept(int sockfd, struct sockaddr *addr, socklen_t *addrlen);
ssize_t send(int sockfd, const void *buf, size_t len, int flags);
ssize_t recv(int sockfd, void *buf, size_t len, int flags);
int epoll_create(int size);
int epoll_ctl(int epfd, int op, int fd, struct epoll_event *event);
int epoll_wait(int epfd, struct epoll_event *events, int maxevents, int timeout);
int socket(int domain, int type, int protocol);
int bind(int sockfd, const struct sockaddr *addr, socklen_t addrlen);
int setsockopt(int sockfd, int level, int optname, const void *optval, socklen_t optlen);
ssize_t read(int fd, void *buf, size_t count);
ssize_t write(int fd, const void *buf, size_t count);
// int close(int fd);

#ifdef __cplusplus
}
#endif

// ==========================================
// 1. 定义存储系统调用的结构体
// ==========================================
struct g_syscalls {
    int (*listen)(int sockfd, int backlog);
    int (*accept)(int sockfd, struct sockaddr *addr, socklen_t *addrlen);
    ssize_t (*send)(int sockfd, const void *buf, size_t len, int flags);
    ssize_t (*recv)(int sockfd, void *buf, size_t len, int flags);
    int (*epoll_create)(int size);
    int (*epoll_ctl)(int epfd, int op, int fd, struct epoll_event *event);
    int (*epoll_wait)(int epfd, struct epoll_event *events, int maxevents, int timeout);
    int (*socket)(int domain, int type, int protocol);
    int (*bind)(int sockfd, const struct sockaddr *addr, socklen_t addrlen);
    int (*accept4)(int sockfd, struct sockaddr *addr, socklen_t *addrlen, int flags);
    ssize_t (*read)(int sockfd, void *buf, size_t len);
    ssize_t (*write)(int sockfd, const void *buf, size_t len);
    // ssize_t write(int fd, const void *buf, size_t count);
};

// 声明一个全局的 g_syscall 实例
extern struct g_syscalls g_syscall;

extern std::atomic<bool> g_syscall_init;
static void __attribute__((constructor)) _init_g_syscalls_impl() {
    if (g_syscall_init == true){
        return;
    }
    g_syscall.listen = (int (*)(int, int))dlsym(RTLD_NEXT, "listen");
    g_syscall.accept = (int (*)(int, struct sockaddr*, socklen_t*))dlsym(RTLD_NEXT, "accept");
    g_syscall.send = (ssize_t (*)(int, const void*, size_t, int))dlsym(RTLD_NEXT, "send");
    g_syscall.recv = (ssize_t (*)(int, void*, size_t, int))dlsym(RTLD_NEXT, "recv");
    g_syscall.epoll_create = (int (*)(int))dlsym(RTLD_NEXT, "epoll_create");
    g_syscall.epoll_ctl = (int (*)(int, int, int, struct epoll_event*))dlsym(RTLD_NEXT, "epoll_ctl");
    g_syscall.epoll_wait = (int (*)(int, struct epoll_event*, int, int))dlsym(RTLD_NEXT, "epoll_wait");
    g_syscall.socket = (int (*)(int, int, int))dlsym(RTLD_NEXT, "socket");
    g_syscall.bind = (int (*)(int, const struct sockaddr*, socklen_t))dlsym(RTLD_NEXT, "bind");
    g_syscall.accept4 = (int (*)(int, struct sockaddr*, socklen_t*, int))dlsym(RTLD_NEXT, "accept4");
    g_syscall.write = (ssize_t (*)(int,const void*, size_t))dlsym(RTLD_NEXT, "write");
    g_syscall.read = (ssize_t (*)(int, void*, size_t))dlsym(RTLD_NEXT, "read");

    const char *error = dlerror();
    if (error) {
        fprintf(stderr, "g_syscallInit Error dlsym: %s\n", error);
    }
    printf("g_syscall init succeeded\n");
    g_syscall_init = true;
}
#endif 
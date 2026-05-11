// #include "interface.h"
#include <assert.h>
#include <dlfcn.h>
#include <atomic>
#include <sys/socket.h>
#include <sys/epoll.h>
#include <unistd.h>
#include <iostream>
#include <pthread.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef int (*socket_t)(int domain, int type, int protocol);
typedef int (*bind_t)(int sockfd, const struct sockaddr *addr, socklen_t addrlen);
typedef int (*listen_t)(int sockfd, int backlog);
typedef int (*accept_t)(int sockfd, struct sockaddr *addr, socklen_t *addrlen);
typedef int (*accept4_t)(int sockfd, struct sockaddr *addr, socklen_t *addrlen, int);
typedef ssize_t (*send_t)(int sockfd, const void *buf, size_t len, int flags);
typedef ssize_t (*recv_t)(int sockfd, void *buf, size_t len, int flags);
typedef int (*epoll_create_t)(int size);
typedef int (*epoll_ctl_t)(int epfd, int op, int fd, struct epoll_event *event);
typedef int (*epoll_wait_t)(int epfd, struct epoll_event *events, int maxevents, int timeout);
typedef int (*setsockopt_t)(int sockfd, int level, int optname, const void *optval, socklen_t optlen);
typedef ssize_t (*read_t)(int fd, void *buf, size_t count);
typedef ssize_t (*write_t)(int fd, const void *buf, size_t count);

socket_t c_socket = nullptr;
bind_t c_bind = nullptr;
listen_t c_listen = nullptr;
accept_t c_accept = nullptr;
accept4_t c_accept4 = nullptr;
send_t c_send = nullptr;
recv_t c_recv = nullptr;
epoll_create_t c_epoll_create = nullptr;
epoll_ctl_t c_epoll_ctl = nullptr;
epoll_wait_t c_epoll_wait = nullptr;
setsockopt_t c_setsockopt = nullptr;
read_t c_read = nullptr;
write_t c_write = nullptr;

std::atomic<bool> DPDK_INIT;

typedef int(*lcore_function_t)(void*);

typedef int (*rte_eal_init_t)(int argc, char **argv);
rte_eal_init_t rte_eal_init;

typedef void (*rte_exit_t)(int exit_code, const char *format, ...);
rte_exit_t  rte_exit;

typedef unsigned (*rte_lcore_id_t)();
rte_lcore_id_t rte_lcore_id;

typedef unsigned (*rte_get_next_lcore_t)(unsigned int, int, int);
rte_get_next_lcore_t rte_get_next_lcore;

typedef int (*rte_eal_remote_launch_t)(lcore_function_t, void*, unsigned int);
rte_eal_remote_launch_t rte_eal_remote_launch;

typedef bool(*is_ready_t)();
is_ready_t is_ready;

lcore_function_t dpdk_thread;
// lcore_function_t test;

static pthread_once_t dpdk_init_once = PTHREAD_ONCE_INIT;
bool check_and_create_file(const char *filename) {
    // 1. 尝试以 "r" (只读) 模式打开
    // 如果能打开，说明文件已存在
    FILE *test_fp = fopen(filename, "r");
    if (test_fp != NULL) {
        fclose(test_fp);
        // std::cout << "132456\n\n\n\n\n";
        return false; // 文件已存在，返回 false
    }

    FILE *create_fp = fopen(filename, "w");
    if (create_fp != NULL) {
        fclose(create_fp);
        return true; // 创建成功，返回 true
    }

    return false; 
}

static void __attribute__((constructor)) _dpdk_init(){
    // bool res = check_and_create_file("/home/jc/dpdk-user-protocol/lock");
    // // std::cout << res << "\n\n";
    // if (res == true){
    //     assert(0);
    //     return;
    // }

    bool expected = false;
    // std::cout << "132456\n";
    // std::cout << (void*)&DPDK_INIT << "\n";
    // std::cout << getpid() << "\n\n";
    // std::cout << DPDK_INIT << "\n";
    // std::cout << (void*)rte_eal_init << "\n\n";
    if (DPDK_INIT.compare_exchange_weak(expected, true) == false){
        return;
    }
    // std::cout << DPDK_INIT << "\n";
    void* handle = dlopen("/home/jc/dpdk-user-protocol/libdpdk.so", RTLD_LOCAL | RTLD_DEEPBIND | RTLD_LAZY);
    if (handle == nullptr){
        const char* err = dlerror();
        // 打印具体错误，例如 "symbol lookup error" 或 "undefined symbol"
        fprintf(stderr, "!!! DPDK dlopen FAILED: %s\n", err ? err : "Unknown");
        assert(!"load libdpdk failed");
    }
    rte_eal_init = (rte_eal_init_t)dlsym(handle, "rte_eal_init");
    rte_exit = (rte_exit_t)dlsym(handle, "rte_exit");
    rte_lcore_id = (rte_lcore_id_t)dlsym(handle, "_rte_lcore_id");
    // if (rte_lcore_id == nullptr){
    //     assert(0);
    // }
    rte_get_next_lcore = (rte_get_next_lcore_t)dlsym(handle, "rte_get_next_lcore");
    rte_eal_remote_launch = (rte_eal_remote_launch_t)dlsym(handle, "rte_eal_remote_launch");
    dpdk_thread = (lcore_function_t)dlsym(handle, "dpdk_thread");
    // test = (lcore_function_t)dlsym(handle, "test");
    // test(nullptr);


    c_socket = (socket_t)dlsym(handle, "c_socket");
    c_bind = (bind_t)dlsym(handle, "c_bind");
    c_listen = (listen_t)dlsym(handle, "c_listen");
    c_accept = (accept_t)dlsym(handle, "c_accept");
    c_accept4 = (accept4_t)dlsym(handle, "c_accept4");
    c_send = (send_t)dlsym(handle, "c_send");
    c_recv = (recv_t)dlsym(handle, "c_recv");
    c_epoll_create = (epoll_create_t)dlsym(handle, "c_epoll_create");
    if (c_epoll_create == nullptr){
        assert(0);
    }
    // std::cout << (void*)c_epoll_create << "\n\n";
    c_epoll_ctl = (epoll_ctl_t)dlsym(handle, "c_epoll_ctl");
    c_epoll_wait = (epoll_wait_t)dlsym(handle, "c_epoll_wait");
    c_setsockopt = (setsockopt_t)dlsym(handle, "c_setsockopt");
    c_read = (read_t)dlsym(handle, "c_read");
    c_write = (write_t)dlsym(handle, "c_write");
    is_ready = (is_ready_t)dlsym(handle, "is_ready");

    static char arg0[] = "./redis-server";
    static char* argv[] = { arg0, nullptr };
    int argc = 1;
    // std::cout << "111\n";
    int ret = rte_eal_init(argc, argv);
    if (ret < 0) {
        // return;
        // assert(!"Error with EAL initialization\n");
        return;
    }

    unsigned lid = rte_lcore_id();
    lid = rte_get_next_lcore(lid, 1, 0);
    rte_eal_remote_launch(dpdk_thread, nullptr, lid);
    while (is_ready() != true){
        usleep(100);
    }
}


int socket(int domain, int type, int protocol){
    // std::cout << "1111\n";
    // assert(0);
    return c_socket(domain, type, protocol);
}

int bind(int sockfd, const struct sockaddr *addr, socklen_t addrlen){
    return c_bind(sockfd, addr, addrlen);
}

int listen(int sockfd, int backlog){
    return c_listen(sockfd, backlog);
}

int accept(int sockfd, struct sockaddr *addr, socklen_t *addrlen){
    return c_accept(sockfd, addr, addrlen);
}

int accept4(int sockfd, struct sockaddr *addr, socklen_t *addrlen, int flags){
    return c_accept4(sockfd, addr, addrlen, flags);
}

ssize_t send(int sockfd, const void *buf, size_t len, int flags){
    return c_send(sockfd, buf, len, flags);
}

ssize_t recv(int sockfd, void *buf, size_t len, int flags){
    return c_recv(sockfd, buf, len, flags);
}

int epoll_create(int size){
    // std::cout << (void*)c_epoll_create << "\n\n";
    return c_epoll_create(size);
}


int epoll_ctl(int epfd, int op, int fd, struct epoll_event *event){
    return c_epoll_ctl(epfd, op, fd, event);
}

int epoll_wait(int epfd, struct epoll_event *events, int maxevents, int timeout){
    return c_epoll_wait(epfd, events, maxevents, timeout);
}

ssize_t read(int fd, void *buf, size_t count){
    return c_read(fd, buf, count);
}

ssize_t write(int fd, const void *buf, size_t count){
    return c_write(fd, buf, count);
}

int setsockopt(int sockfd, int level, int optname, const void *optval, socklen_t optlen){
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
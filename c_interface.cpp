// #include "interface.h"
#include <assert.h>
#include <dlfcn.h>
#include <atomic>
#include <sys/socket.h>
#include <sys/epoll.h>
#include <unistd.h>
#include <iostream>
#include <pthread.h>
#include <semaphore.h>
#include <sys/resource.h>
#include <fcntl.h>
#include <iostream>
#include <execinfo.h>
#include <signal.h>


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

typedef int(*lcore_function_t)(void*);
lcore_function_t dpdk_thread;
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
typedef void (*primary_init_t)();
primary_init_t primary_init;
typedef void (*secondary_init_t)();
secondary_init_t secondary_init;
typedef int (*rte_eal_cleanup_t)();
rte_eal_cleanup_t rte_eal_cleanup;
typedef pid_t (*c_fork_t)();
c_fork_t c_fork;
typedef int (*assign_socket_t)(int);
assign_socket_t assign_socket;
typedef int (*ioctl_t)(int, unsigned long, ...);
ioctl_t c_ioctl;


bool check_and_create_file(const char *filename) {
    FILE *test_fp = fopen(filename, "r");
    if (test_fp != NULL) {
        fclose(test_fp);
        return false; // 文件已存在，返回 false
    }

    FILE *create_fp = fopen(filename, "w");
    if (create_fp != NULL) {
        fclose(create_fp);
        return true; // 创建成功，返回 true
    }

    return false; 
}

std::atomic<bool> DPDK_INIT;

static int listenfd = 105;    //没有什么特殊含义，为了让程序在epoll_create才开始初始化临时返回的一个值
struct sockaddr tmp_addr;
socklen_t tmp_addrlen;

void crash_handler(int sig) {
    void *array[20];
    int size = backtrace(array, 20);
    char **symbols = backtrace_symbols(array, size);
    
    fprintf(stderr, "Caught signal %d (SIGSEGV), backtrace:\n", sig);
    for (int i = 0; i < size; i++) {
        fprintf(stderr, "%s\n", symbols[i]);
    }
    free(symbols);
    exit(1);
}

void dpdk_init(){
    bool expected = false;

    if (DPDK_INIT.compare_exchange_weak(expected, true) == false){
        return;
    }
    signal(SIGSEGV, crash_handler);

    sem_unlink("/dpdk_sync_sem");
    sem_t *sem = sem_open("/dpdk_sync_sem", O_CREAT | O_EXCL, 0666, 0);
    if (sem == nullptr){
        assert(!"sem allocate failed");
    }
    pid_t pid = c_fork();
    if (pid == 0){
       char *argv[] = {
            (char*)"app",
            (char*)"--proc-type=primary",
            (char*)"-l", (char*)"1-4",
            nullptr
        };
        int argc = 4;
        rte_eal_init(argc, argv);
        std::cout  << "primary rte init success\n";
        primary_init();
        sem_post(sem);
        sem_close(sem);
        sem_unlink("/dpdk_sync_sem");
        dpdk_thread(nullptr);
    }else{
        sem_wait(sem);
        sem_close(sem);
        char *argv[] = {
            (char*)"app",
            (char*)"--proc-type=secondary",
            (char*)"-l", (char*)"0",
            nullptr
        };
        int argc = 4;
        rte_eal_init(argc, argv); 
        while (!is_ready()){
            usleep(100);
        }
        secondary_init(); 
        std::cout  << "secondary rte init success\n";
        listenfd = assign_socket(listenfd);
        c_bind(listenfd, &tmp_addr, tmp_addrlen);
        c_listen(listenfd, 10086);
    }

}


void __attribute__((constructor(1000))) _api_init(){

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
    c_fork = (c_fork_t)dlsym(handle, "fork");
    // if (c_epoll_create == nullptr){
    //     assert(0);
    // }

    c_epoll_ctl = (epoll_ctl_t)dlsym(handle, "c_epoll_ctl");
    c_epoll_wait = (epoll_wait_t)dlsym(handle, "c_epoll_wait");
    c_setsockopt = (setsockopt_t)dlsym(handle, "c_setsockopt");
    c_read = (read_t)dlsym(handle, "c_read");
    c_write = (write_t)dlsym(handle, "c_write");
    is_ready = (is_ready_t)dlsym(handle, "is_ready");
    primary_init = (primary_init_t)dlsym(handle, "primary_init");
    secondary_init = (secondary_init_t)dlsym(handle, "secondary_init");
    rte_eal_cleanup = (rte_eal_cleanup_t)dlsym(handle, "rte_eal_cleanup");
    assign_socket = (assign_socket_t)dlsym(handle, "assign_socket");
}

int socket(int domain, int type, int protocol){
    if (domain == AF_INET && DPDK_INIT == false){
        return listenfd;
    }
    int fd = c_socket(domain, type, protocol);
    return fd;
}

int bind(int sockfd, const struct sockaddr *addr, socklen_t addrlen){
    if (sockfd == listenfd){
        tmp_addr = *addr;
        tmp_addrlen = addrlen;
        return 0;
    }
    return c_bind(sockfd, addr, addrlen);
}

int listen(int sockfd, int backlog){
    if (sockfd == listenfd){
        return 0;
    }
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
    dpdk_init();
    int fd = c_epoll_create(size);
    return fd;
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

void print_stack_trace() {
    void *buffer[100];
    int nptrs = backtrace(buffer, 100);
    char **strings = backtrace_symbols(buffer, nptrs);
    if (strings == NULL) {
        perror("backtrace_symbols");
        exit(EXIT_FAILURE);
    }
    for (int j = 0; j < nptrs; j++) {
        printf("Stack Frame [%d]: %s\n", j, strings[j]);
    }
    free(strings);
}
pid_t fork(){
    pid_t pid = c_fork();
    return pid;
}


int ioctl(int fd, unsigned long request, ...){
    (void)fd;
    (void)request;
    return 0;
}


#ifdef __cplusplus
}
#endif
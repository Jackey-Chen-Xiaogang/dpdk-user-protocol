#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <pthread.h>
#include <stdint.h>
#include <sched.h>
#include <hdr/hdr_histogram.h>
#include <assert.h>
#include <iostream>

// ==================== 配置 ====================
#define SERVER_IP       "192.168.56.101"
#define SERVER_PORT     2000
#define THREAD_CNT      8
#define BUF_SIZE        64
#define CPU_FREQ        4460000000UL
#define MSG_CNT         10000

// ==================== 全局 ====================
pthread_barrier_t barrier;

typedef struct {
    int thread_id;
    int conn_per_thread;
    struct hdr_histogram *histo;
} thread_arg_t;

// ==================== RDTSC ====================
static inline uint64_t rdtsc(void)
{
    uint32_t lo, hi;
    __asm__ volatile ("lfence; rdtsc" : "=a"(lo), "=d"(hi));
    return ((uint64_t)hi << 32) | lo;
}

static inline uint64_t cycles_to_us(uint64_t cycles)
{
    return cycles * 1000000UL / CPU_FREQ;
}

// ==================== CPU 绑核 ====================
void set_cpu_affinity(int id)
{
    cpu_set_t cpuset;
    CPU_ZERO(&cpuset);
    CPU_SET(id, &cpuset);
    pthread_setaffinity_np(pthread_self(), sizeof(cpu_set_t), &cpuset);
}

// ==================== 线程 ====================
void *thread_func(void *arg)
{
    thread_arg_t *t = (thread_arg_t *)arg;
    int id = t->thread_id;
    int nconn = t->conn_per_thread;
    int socks[nconn];

    hdr_init(1, 30000000, 3, &t->histo);

    // 建连
    for (int i = 0; i < nconn; i++) {
        int s = socket(AF_INET, SOCK_STREAM, 0);
        struct sockaddr_in addr = {};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(SERVER_PORT);
        inet_pton(AF_INET, SERVER_IP, &addr.sin_addr);

        if (connect(s, (struct sockaddr *)&addr, sizeof(addr)) == 0)
            socks[i] = s;
        else{
            assert(0);
        }
    }

    // 统一开始
    pthread_barrier_wait(&barrier);
    sleep(1);           //不添加这个会导致在服务端epoll_ctl之间就收到信息出现问题
    printf("线程 %d 开始测试\n", id);
    char buffer[128];
    // 发包测试
    for (int n = 0; n < MSG_CNT; n++) {
        for (int i = 0; i < nconn; i++) {
            if (socks[i] < 0){
                assert(0);
            }

            uint64_t t1 = rdtsc();
            send(socks[i], "dpdk-test", BUF_SIZE, 0);
            recv(socks[i], buffer, BUF_SIZE, 0);
            uint64_t t2 = rdtsc();

            uint64_t us = cycles_to_us(t2 - t1);
            hdr_record_value(t->histo, us);
        }
    }

    // 关闭连接
    for (int i = 0; i < nconn; i++)
        if (socks[i] >= 0) close(socks[i]);

    return NULL;
}

// ==================== main ====================
int main(int argc, char *argv[])
{
    if (argc != 2) {
        fprintf(stderr, "用法: %s <每个线程连接数>\n", argv[0]);
        return -1;
    }

    int conn_per_thread = atoi(argv[1]);
    pthread_barrier_init(&barrier, NULL, THREAD_CNT);

    thread_arg_t args[THREAD_CNT] = {};
    pthread_t threads[THREAD_CNT];

    // 创建线程
    for (int i = 0; i < THREAD_CNT; i++) {
        args[i].thread_id = i;
        args[i].conn_per_thread = conn_per_thread;
        pthread_create(&threads[i], NULL, thread_func, &args[i]);
    }

    // 等待结束
    for (int i = 0; i < THREAD_CNT; i++)
        pthread_join(threads[i], NULL);

    struct hdr_histogram *global_hist;
    hdr_init(1, 30000000, 3, &global_hist);

    for (int i = 0; i < THREAD_CNT; i++) {
        hdr_add(global_hist, args[i].histo);  // 合并！
    }

    // ==================== 打印全局报告 ====================
    printf("\n=============================================\n");
    printf("           全局延迟统计（所有线程）\n");
    printf("=============================================\n");
    hdr_percentiles_print(global_hist, stdout, 5, 1.0, CLASSIC);

    printf("===== 最终性能结果 =====\n");
    printf("qps = %10.2f/s\n", 1.0 / hdr_mean(global_hist) * 1e6);
    printf("P50      = %10lu us\n", hdr_value_at_percentile(global_hist, 50.0));
    printf("P90      = %10lu us\n", hdr_value_at_percentile(global_hist, 90.0));
    printf("P99      = %10lu us\n", hdr_value_at_percentile(global_hist, 99.0));
    printf("P99.9    = %10lu us\n", hdr_value_at_percentile(global_hist, 99.9));
    printf("P99.99   = %10lu us\n", hdr_value_at_percentile(global_hist, 99.99));
    printf("平均延迟 = %10.2f us\n", hdr_mean(global_hist));
    printf("最大延迟 = %10lu us\n", hdr_max(global_hist));

    // 释放
    for (int i = 0; i < THREAD_CNT; i++)
        hdr_close(args[i].histo);
    hdr_close(global_hist);

    pthread_barrier_destroy(&barrier);
    return 0;
}

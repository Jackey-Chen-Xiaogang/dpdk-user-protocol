#pragma once
#include <rte_eal.h>
#include <rte_mempool.h>
#include <rte_mbuf.h>
#include <rte_ethdev.h>
#include <stop_token>

class DPDKMempool{
constexpr static uint32_t NB_MBUFS = 8192 - 1;
private:
    struct rte_mempool* inst_;
public:
    DPDKMempool(
        const char* name,
        unsigned int n = NB_MBUFS,
        unsigned int cache_size = 0,
        uint16_t priv_size = 0,
        uint16_t data_room_size = RTE_MBUF_DEFAULT_BUF_SIZE
    ){
        inst_ = rte_pktmbuf_pool_create(name, n, cache_size, priv_size, data_room_size, rte_socket_id());
        if (inst_ == nullptr){
            rte_exit(EXIT_FAILURE, "Can't create mbuf: %s\n", rte_strerror(rte_errno));
        }
    }
    DPDKMempool(struct rte_mempool* inst) : inst_(inst){}

    ~DPDKMempool() {
        if (inst_) {
            rte_mempool_free(inst_);
            inst_ = nullptr;
            printf("Sucessfully destroy memory pool\n");
        }
    }

    void destroy(){
        if (inst_) {
            rte_mempool_free(inst_);
            inst_ = nullptr;
            printf("Sucessfully destroy memory pool\n");
        }
    }

    static void init_mempool(
        const char* name = "dpdk memory pool",
        unsigned int n = NB_MBUFS,
        unsigned int cache_size = 0,
        uint16_t priv_size = 0,
        uint16_t data_room_size = RTE_MBUF_DEFAULT_BUF_SIZE
    ){
        rte_mempool* inst = rte_pktmbuf_pool_create(name, n, cache_size, priv_size, data_room_size, rte_socket_id());
        if (inst == nullptr){
            assert(!"failed to create mempool");
        }
    }

    static DPDKMempool& get_instance(
    ) {
        static DPDKMempool instance = []()->DPDKMempool {
            rte_mempool* inst = rte_mempool_lookup("dpdk memory pool");
            if (inst == nullptr){
                assert(!"look up mempool failed");
            }
            return DPDKMempool(inst);
        }();
        return instance;
    }

    struct rte_mempool* data(){
        return inst_;
    }

    struct rte_mbuf* alloc(){
        struct rte_mbuf* m = nullptr;
        do{
            m = rte_pktmbuf_alloc(inst_);
        }while(!m);
        return m;
    }
    DPDKMempool(const DPDKMempool&) = delete;
    DPDKMempool& operator=(const DPDKMempool&) = delete;
    DPDKMempool(DPDKMempool&&) = delete;
    DPDKMempool& operator=(DPDKMempool&&) = delete;
};
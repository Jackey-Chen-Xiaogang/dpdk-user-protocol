#pragma once
#include <rte_eal.h>
#include <rte_mempool.h>
#include <rte_mbuf.h>
#include <rte_ethdev.h>
#include <stop_token>

class MEMPool{
constexpr static uint32_t NB_MBUFS = 8192 - 1;
public:
    MEMPool(
        const char* name,
        unsigned int n = NB_MBUFS,
        unsigned int cache_size = 0,
        uint16_t priv_size = 0,
        uint16_t data_room_size = RTE_MBUF_DEFAULT_BUF_SIZE
    ){
        mbuf_pool = rte_pktmbuf_pool_create(name, n, cache_size, priv_size, data_room_size, rte_socket_id());
        if (mbuf_pool == nullptr){
            rte_exit(EXIT_FAILURE, "Can't create mbuf: %s\n", rte_strerror(rte_errno));
        }
    }

    ~MEMPool() {
        if (mbuf_pool) {
            rte_mempool_free(mbuf_pool);
        }
        printf("Sucessfully destroy memory pool\n");
    }

    struct rte_mempool* data(){
        return mbuf_pool;
    }
    MEMPool(const MEMPool&) = delete;
    MEMPool& operator=(const MEMPool&) = delete;
private:
    struct rte_mempool* mbuf_pool;
};
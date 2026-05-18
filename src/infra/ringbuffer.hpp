#pragma once

#include <rte_ring.h>
#include <atomic>
#include <string>
#include <iostream>
#include <rte_malloc.h>

class RingBuffer{
private:
public:

    static inline std::atomic<int>& get_cnt() {
        static std::atomic<int> cnt{0};
        ++cnt;
        return cnt;
    }
    struct rte_ring* ring;

    static RingBuffer* get(std::string name){
        RingBuffer* r = (RingBuffer*)rte_malloc("ring", sizeof(RingBuffer), 0);
        new (r) RingBuffer(name);
        if (r->ring == nullptr){
            assert(0);
        }
        return r;
    }

    RingBuffer(struct rte_ring* ring_){
        if (ring_ == nullptr){
            assert(!"ring: can't use nullptr to construct");
        }
        ring = ring_;
    }

    RingBuffer(std::string name, unsigned flags = 0, unsigned length = 1024*8){
        // std::cout << name << '\n';
        // if (strcmp(name.data(), "rcv buf") == 0){
        //     assert(0);
        // }
        ring = rte_ring_create(name.data(), length, rte_socket_id(), flags);
        if (ring == nullptr){
            rte_exit(EXIT_FAILURE, "name duplicated: %s\n", name.data());
        }
    }

    RingBuffer();

    uint32_t count(){
        return rte_ring_count(ring);
    }

    char* name(){
        return ring->name;
    }

    unsigned sp_enqueue(void** ptrs, unsigned nums, unsigned* free_entries){
        unsigned ret = rte_ring_sp_enqueue_burst(ring, ptrs, nums, free_entries);
        if (ret != nums){
            assert(0);
        }
        return ret;
    }
    unsigned mp_enqueue(void** ptrs, unsigned nums, unsigned* free_entries){
        unsigned ret = rte_ring_mp_enqueue_burst(ring, ptrs, nums, free_entries);
        if (ret != nums){
            assert(0);
        }
        return ret;
    }
    unsigned sc_dequeue(void** ptrs, unsigned nums, unsigned* free_entries){
        return rte_ring_sc_dequeue_burst(ring, ptrs, nums, free_entries);
    }
    unsigned mc_dequeue(void** ptrs, unsigned nums, unsigned* free_entries){
        return rte_ring_mc_dequeue_burst(ring, ptrs, nums, free_entries);
    }
};
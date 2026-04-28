#pragma once

#include <rte_ring.h>
#include <atomic>
#include <string>

class RingBuffer{
private:
public:
    struct rte_ring* ring;
    static std::atomic<int>& get_cnt(){
        static std::atomic<int> cnt;
        return cnt;
    }

    static RingBuffer* get(std::string name = "1"){
        RingBuffer* r = new RingBuffer(name);
        if (r->ring == nullptr){
            assert(0);
        }
        return r;
    }

    RingBuffer(std::string name, unsigned flags = RING_F_SC_DEQ | RING_F_SP_ENQ, unsigned length = 1024){
        // std::cout << name << '\n';
        // if (strcmp(name.data(), "rcv buf") == 0){
        //     assert(0);
        // }
        name += std::to_string(get_cnt().load());
        ++get_cnt();
        ring = rte_ring_create(name.data(), length, rte_socket_id(), flags);
        if (ring == nullptr){
            rte_exit(EXIT_FAILURE, "name duplicated: %s\n", name.data());
        }
    }

    RingBuffer(){
        std::string name("default construct");
        name += std::to_string(get_cnt().load());
        ++get_cnt();
        ring = rte_ring_create(name.data(), 1024, rte_socket_id(), RING_F_SC_DEQ | RING_F_SP_ENQ);
        if (ring == nullptr){
            rte_exit(EXIT_FAILURE, "name duplicated: default construct\n");
        }
    }

    uint32_t count(){
        return rte_ring_count(ring);
    }

    // ~RingBuffer(){
    //     if (ring != nullptr){
    //         rte_ring_free(ring);
    //         ring = nullptr;
    //     }
    // }

    // void destroy(){
    //     if (ring != nullptr){
    //         rte_ring_free(ring);
    //         ring = nullptr;
    //     }
    // }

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
        return rte_ring_sc_dequeue_burst(ring, ptrs, nums, free_entries);;
    }
    unsigned mc_dequeue(void** ptrs, unsigned nums, unsigned* free_entries){
        return rte_ring_mc_dequeue_burst(ring, ptrs, nums, free_entries);
    }
};
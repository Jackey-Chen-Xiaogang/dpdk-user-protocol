#pragma once

#include <rte_hash.h>
#include <rte_hash_crc.h> // 使用 CRC 哈希函数，性能较好
#include <rte_malloc.h>
#include <rte_eal.h>
#include <iostream>
#include <cstdint>
#include <stdexcept>
#include <functional> // for std::function
#include <atomic>
#include <mutex>
#include <type_traits>
#include <rte_rcu_qsbr.h>
#include "ringbuffer.hpp"
#include "../utils.hpp"

static inline std::atomic<uint32_t> map_count1;

template<typename K>
class SafeUnorderedSet {
    static_assert(std::is_standard_layout_v<K> && std::is_trivial_v<K>, "SafeUnorderedSet requires a POD type for K");
private:
    uint32_t max_entries_;
    RingBuffer ring_;
    std::string hash_name_; 
public:

    SafeUnorderedSet() :
     hash_name_("map1_" + std::to_string(getpid()) + "_" + std::to_string(Utils::get_cnt())) {
        
    }

    ~SafeUnorderedSet() {
    }

    SafeUnorderedSet(const SafeUnorderedSet&) = delete;
    SafeUnorderedSet& operator=(const SafeUnorderedSet&) = delete;

    void insert(const K& key) {
        void* ptr = rte_malloc("int", sizeof(K), 0);
        rte_memcpy(ptr, &key, sizeof(K));
        ring_.sp_enqueue((void**)&ptr, 1, nullptr);
    }

    bool take_one(K& out_key){
        if (ring_.count() != 0){
            K* ptr;
            ring_.sc_dequeue((void**)&ptr, 1, nullptr);
            out_key = *ptr;
            rte_free(ptr);
            return true;
        }
        return false;
    }

    uint32_t count(){
        return ring_.count();
    }

    void out(int arr[] , int n){
        void* ptrs[128];
        ring_.sc_dequeue(ptrs, n, nullptr);
        for (int i = 0; i < n; ++i){
            arr[i] = *(int*)ptrs[i];
            rte_free(ptrs[i]);
        }
    }
};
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
#include "../utils.hpp"

static inline std::atomic<uint32_t> map_count1;

template<typename K>
class SafeUnorderedSet {
    static_assert(std::is_standard_layout_v<K> && std::is_trivial_v<K>, "SafeUnorderedSet requires a POD type for K");
private:
    uint32_t max_entries_;
    struct rte_hash* hash_handle_;
    std::string hash_name_; 
    mutable std::mutex lock;
public:
    SafeUnorderedSet(uint32_t capacity = 1024) : max_entries_(capacity) ,
     hash_name_("map1_" + std::to_string(getpid()) + "_" + std::to_string(Utils::get_cnt())) {
        struct rte_hash_parameters params = {};
        params.name = hash_name_.c_str();
        params.entries = max_entries_;              // 最大条目数
        params.key_len = sizeof(K);                 // 键长度
        params.hash_func = rte_hash_crc;            // 哈希函数
        params.hash_func_init_val = 0;              // 哈希种子
        params.socket_id = (int)rte_socket_id();         // NUMA 节点
        params.extra_flag = RTE_HASH_EXTRA_FLAGS_RW_CONCURRENCY_LF;
        hash_handle_ = rte_hash_create(&params);

        if (hash_handle_ == nullptr) {
            assert(0);
        }
        // std::cout << max_entries_ << "\n" << params.key_len << "\n";
    }

    ~SafeUnorderedSet() {
        if (hash_handle_) {
            rte_hash_free(hash_handle_);
            hash_handle_ = nullptr;
        }
    }

    SafeUnorderedSet(const SafeUnorderedSet&) = delete;
    SafeUnorderedSet& operator=(const SafeUnorderedSet&) = delete;


    bool contains(const K& key) const {
        int32_t ret = rte_hash_lookup(hash_handle_, &key);
        return ret >= 0;
    }

    void insert(const K& key) {
        if (contains(key) != 0){
            return;
        }
        int32_t ret = rte_hash_add_key(hash_handle_, &key);
        if (ret < 0) {
            assert(0);
        }
    }


    void erase(const K& key) {
        int32_t ret = rte_hash_del_key(hash_handle_, &key);
        (void)ret;
    }

    std::size_t size() const {
        return static_cast<std::size_t>(rte_hash_count(hash_handle_));
    }

    bool empty() const {
        return size() == 0;
    }

    bool take_one(K& out_key) const {
        const void* key_ptr;
        uint32_t next = 0;

        void* data;
        if (rte_hash_iterate(hash_handle_, &key_ptr, &data, &next) >= 0) {
            out_key = *static_cast<const K*>(key_ptr);
            return true;
        }
        return false;
    }
};
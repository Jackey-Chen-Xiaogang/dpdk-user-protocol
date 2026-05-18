#pragma once
#include <rte_hash.h>
#include <rte_hash_crc.h> // 或其他哈希函数，如 rte_jhash
#include <rte_malloc.h>
#include <rte_eal.h>
#include <iostream>
#include <vector>
#include <stdexcept>
#include <string>
#include <cstdint>
#include <atomic>
#include <type_traits>
#include <optional> 
#include "../utils.hpp"

template<typename K, typename V>
class SafeMap {
    static_assert(std::is_standard_layout_v<K> && std::is_trivial_v<K>, "SafeUnorderedSet requires a POD type for K");
private:
    uint32_t max_entries_;      // 哈希表最大容量
    std::array<V, 1024> values_;
    struct rte_hash* hash_handle_; // DPDK 哈希表句柄
    std::string hash_name_; 
    V& get_value_by_index(int32_t index) {
        return values_.at(index);
    }
public:
    // 构造函数：初始化 DPDK 哈希表和值数组
    SafeMap(std::string name, uint32_t max_entries = 1024) : max_entries_(max_entries),
    hash_name_(name) {
        // std::cout << name << "\n";
        struct rte_hash_parameters params = {};
        params.name = hash_name_.c_str();
        params.entries = max_entries_;              // 最大条目数
        params.key_len = sizeof(K);                 // 键长度
        params.hash_func = rte_hash_crc;            // 哈希函数
        params.hash_func_init_val = 0;              // 哈希种子
        params.socket_id = (int)rte_socket_id();         // NUMA 节点
        params.extra_flag = RTE_HASH_EXTRA_FLAGS_RW_CONCURRENCY;
        // std::cout << params.name << "\n";
        hash_handle_ = rte_hash_create(&params);
        if (hash_handle_ == nullptr) {
            throw std::runtime_error("Failed to create DPDK hash table");
        }
    }

    ~SafeMap() {
        if (hash_handle_) {
            rte_hash_free(hash_handle_);
        }
    }

    SafeMap(const SafeMap&) = delete;
    SafeMap& operator=(const SafeMap&) = delete;

    std::optional<V> get(const K& key) {
        int32_t index = rte_hash_lookup(hash_handle_, &key);
        // if constexpr (requires { std::cout << std::declval<K>(); } &&
        //                 requires { std::cout << std::declval<V>(); }) {
        // std::cout << (void*)hash_handle_ << "get: " << key << "  " << "index :" << index <<  "\n";
        // }
        if (index < 0) {
            return std::nullopt;
        }

        return get_value_by_index(index);
    }

    void insert(const K& key, const V& value) {
        int32_t index = rte_hash_add_key(hash_handle_, &key);
        if (index < 0) {
            throw std::runtime_error("Failed to insert key into DPDK hash table");
        }
        // if constexpr (requires { std::cout << std::declval<K>(); } &&
        //                 requires { std::cout << std::declval<V>(); }) {
        //     std::cout << (void*)hash_handle_ << "insert: " << key << "  " << value << "\n";
        // }
        values_.at(index) = value;
    }

    bool count(const K& key) const {
        return rte_hash_lookup(hash_handle_, &key) >= 0;
    }

    void erase(const K& key) {
        int32_t index = rte_hash_del_key(hash_handle_, &key);
        if (index < 0) {
            return;
        }
        values_[index] = 0;
    }

    std::size_t size() const {
        return rte_hash_count(hash_handle_);
    }
};
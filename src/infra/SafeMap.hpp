#pragma once

#include <rte_hash.h>
#include <rte_hash_crc.h> // 或其他哈希函数，如 rte_jhash
#include <rte_malloc.h>
#include <rte_eal.h>

#include <vector>
#include <stdexcept>
#include <string>
#include <cstdint>

// 一个简单的异常类，用于处理键不存在的情况
class KeyNotFoundException : public std::runtime_error {
public:
    KeyNotFoundException() : std::runtime_error("Key not found") {}
};

template<typename K, typename V>
class SafeMap {
private:
    uint32_t max_entries_;      // 哈希表最大容量
    std::vector<V> values_;        // 外部存储值的数组
    struct rte_hash* hash_handle_; // DPDK 哈希表句柄

    V& get_value_by_index(int32_t index) {
        return values_.at(index);
    }

public:
    // 构造函数：初始化 DPDK 哈希表和值数组
    SafeMap(uint32_t max_entries = 65536) : max_entries_(max_entries), values_(max_entries) {
        // 1. 配置哈希表参数
        struct rte_hash_parameters params = {};
        params.name = "dpdk_safe_set";              // 哈希表名称
        params.entries = max_entries_;              // 最大条目数
        params.key_len = sizeof(K);                 // 键长度
        params.hash_func = rte_hash_crc;            // 哈希函数
        params.hash_func_init_val = 0;              // 哈希种子
        params.socket_id = (int)rte_socket_id();         // NUMA 节点
        params.extra_flag = RTE_HASH_EXTRA_FLAGS_RW_CONCURRENCY;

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

    // 禁止拷贝和移动，因为资源管理复杂
    SafeMap(const SafeMap&) = delete;
    SafeMap& operator=(const SafeMap&) = delete;

    // 获取值
    V get(const K& key) {
        int32_t index = rte_hash_lookup(hash_handle_, &key);
        if (index < 0) {
            throw KeyNotFoundException();
        }
        return get_value_by_index(index);
    }

    // 插入或更新键值对
    void insert(const K& key, const V& value) {
        int32_t index = rte_hash_add_key(hash_handle_, &key);
        if (index < 0) {
            // 哈希表可能已满，或发生其他错误
            throw std::runtime_error("Failed to insert key into DPDK hash table");
        }
        // 使用返回的索引在外部数组中存储值
        values_.at(index) = value;
    }

    // 检查键是否存在
    bool count(const K& key) const {
        return rte_hash_lookup(hash_handle_, &key) >= 0;
    }

    // 删除键值对
    void erase(const K& key) {
        int32_t index = rte_hash_del_key(hash_handle_, &key);
        if (index < 0) {
            return;
        }
    }

    std::size_t size() const {
        return rte_hash_count(hash_handle_);
    }
};
#pragma once

#include <rte_hash.h>
#include <rte_hash_crc.h> // 使用 CRC 哈希函数，性能较好
#include <rte_malloc.h>
#include <rte_eal.h>

#include <cstdint>
#include <stdexcept>
#include <functional> // for std::function

// 异常类：用于处理哈希表创建失败等情况
class HashInitException : public std::runtime_error {
public:
    HashInitException(const std::string& msg) : std::runtime_error(msg) {}
};

template<typename K>
class SafeUnorderedSet {
private:
    uint32_t max_entries_;
    struct rte_hash* hash_handle_;
public:
    SafeUnorderedSet(uint32_t capacity = 1024) : max_entries_(capacity) {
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
            throw HashInitException("Failed to create DPDK hash table. Ensure EAL is initialized and hugepages are available.");
        }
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

    K take_one() const {
        const void* key;
        uint32_t next = 0;
        
        // 尝试获取第一个元素
        if (rte_hash_iterate(hash_handle_, &key, nullptr, &next) >= 0) {
            return *static_cast<const K*>(key);
        }
        return K{}; // 返回空值
    }
};
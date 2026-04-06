#pragma once
#include <rte_eal.h>
#include <rte_mempool.h>
#include <rte_mbuf.h>
#include <rte_ethdev.h>
#include <stop_token>
#include <rte_ether.h>

class Utils{
public:
    /**
     * @brief swap memory safely
     * @tparam <target type, target len = 1> find out what kind of memory is being swapped, a single struct or an array
     * @param a target pointer1
     * @param b target pointer12
     */
    template<typename T, std::size_t len = 1>
    static void swap(T* a, T* b) noexcept{
        T tmp;
        rte_memcpy(&tmp, a, sizeof(T) * len);
        rte_memcpy(a, b, sizeof(T) * len);
        rte_memcpy(b, &tmp, sizeof(T) * len);
        return;
    }

    static inline constexpr uint32_t local_ip = RTE_IPV4(192, 168, 56, 101);
    static inline constexpr uint8_t local_mac[6] = {0x08, 0x00, 0x27, 0xa0, 0x0e, 0x30};

};
#pragma once
#include "../utils.hpp"
#include "../infra/mempool.hpp"
#include "../infra/timer.hpp"
#include "../infra/SafeMap.hpp"

class ARP{
private:
    static void request_timer_cb(){
        // std::cout << "arp request call back\n";
        for (int i = 1; i <= 254; ++i){
            uint32_t dstip = (Utils::local_ip & 0xFFFFFF00) | i;
            if (dstip == Utils::local_ip){
                continue;
            }
            struct rte_mbuf* m = DPDKMempool::get_instance().alloc();
            if (ARP::get_table_instance().count(dstip) == 0){
                create_arp_broadcast_request(m, Utils::local_ip, dstip);
            }else{
                auto value = ARP::get_table_instance().get(dstip);
                uint8_t* ptr = value.value().hwaddr.data();
                create_arp_alive_request(m, ptr, Utils::local_ip, dstip);
            }
            Utils::SendPkg(m);
        }
    }

public:
    static Timer<>& get_timer(){
        static Timer arp_timer{request_timer_cb};
        //todo
        return arp_timer;
    }

    typedef struct ArpTableValue_s{
        std::array<uint8_t, RTE_ETHER_ADDR_LEN> hwaddr;
        uint8_t type;
    }ArpTableValue;
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Waddress-of-packed-member"

    static void create_arp_broadcast_request(struct rte_mbuf* m, const uint32_t sip, const uint32_t tip){
        m->buf_len = sizeof(struct rte_ether_hdr) + sizeof(struct rte_arp_hdr);
        m->data_len = sizeof(struct rte_ether_hdr) + sizeof(struct rte_arp_hdr);
        struct rte_ether_hdr* eth = rte_pktmbuf_mtod(m, struct rte_ether_hdr*); 

        rte_memcpy(eth->src_addr.addr_bytes, Utils::local_mac, RTE_ETHER_ADDR_LEN);
        rte_memcpy(eth->dst_addr.addr_bytes, Utils::BroadCastMac, RTE_ETHER_ADDR_LEN);
        eth->ether_type = rte_cpu_to_be_16(RTE_ETHER_TYPE_ARP);

        struct rte_arp_hdr* arp = (struct rte_arp_hdr*)(eth + 1);
        arp->arp_hardware = rte_cpu_to_be_16(1);
        arp->arp_protocol = rte_cpu_to_be_16(RTE_ETHER_TYPE_IPV4);
        arp->arp_hlen = RTE_ETHER_ADDR_LEN;
        arp->arp_plen = sizeof(uint32_t);
        arp->arp_opcode = rte_cpu_to_be_16(RTE_ARP_OP_REQUEST);

        arp->arp_data.arp_sip = rte_cpu_to_be_32(sip);
        arp->arp_data.arp_tip = rte_cpu_to_be_32(tip);
    }

    static void create_arp_alive_request(struct rte_mbuf* m, const uint8_t* dstm, const uint32_t sip, const uint32_t tip){
        m->buf_len = sizeof(struct rte_ether_hdr) + sizeof(struct rte_arp_hdr);
        m->data_len = sizeof(struct rte_ether_hdr) + sizeof(struct rte_arp_hdr);
        struct rte_ether_hdr* eth = rte_pktmbuf_mtod(m, struct rte_ether_hdr*); 

        rte_memcpy(eth->src_addr.addr_bytes, Utils::local_mac, RTE_ETHER_ADDR_LEN);
        rte_memcpy(eth->dst_addr.addr_bytes, dstm, RTE_ETHER_ADDR_LEN);
        eth->ether_type = rte_cpu_to_be_16(RTE_ETHER_TYPE_ARP);

        struct rte_arp_hdr* arp = (struct rte_arp_hdr*)(eth + 1);
        arp->arp_hardware = rte_cpu_to_be_16(1);
        arp->arp_protocol = rte_cpu_to_be_16(RTE_ETHER_TYPE_IPV4);
        arp->arp_hlen = RTE_ETHER_ADDR_LEN;
        arp->arp_plen = sizeof(uint32_t);
        arp->arp_opcode = rte_cpu_to_be_16(RTE_ARP_OP_REQUEST);

        arp->arp_data.arp_sip = rte_cpu_to_be_32(sip);
        arp->arp_data.arp_tip = rte_cpu_to_be_32(tip);
    }

    static void create_arp_reply(struct rte_mbuf* m){
        // Utils::print_mbuf(m);
        struct rte_ether_hdr* ehdr = rte_pktmbuf_mtod(m, struct rte_ether_hdr*);
        rte_memcpy(ehdr->dst_addr.addr_bytes, Utils::local_mac, RTE_ETHER_ADDR_LEN);
        Utils::swap<uint8_t, RTE_ETHER_ADDR_LEN>(ehdr->src_addr.addr_bytes, ehdr->dst_addr.addr_bytes);
        ehdr->ether_type = rte_cpu_to_be_16(RTE_ETHER_TYPE_ARP);

        // std::cout << "After swap\n";
        // std::cout << "Eth src mac:\n";
        // Utils::print_mac(ehdr->src_addr.addr_bytes);
        // std::cout << "Eth tar mac:\n";
        // Utils::print_mac(ehdr->dst_addr.addr_bytes);

        struct rte_arp_hdr* ahdr = (struct rte_arp_hdr*)(ehdr + 1);
        ahdr->arp_hardware = rte_cpu_to_be_16(1);
        ahdr->arp_protocol = rte_cpu_to_be_16(RTE_ETHER_TYPE_IPV4);
        ahdr->arp_hlen = RTE_ETHER_ADDR_LEN;
        ahdr->arp_plen = sizeof(uint32_t);
        ahdr->arp_opcode = rte_cpu_to_be_16(2);
        rte_memcpy(ahdr->arp_data.arp_sha.addr_bytes, Utils::local_mac, RTE_ETHER_ADDR_LEN);
        rte_memcpy(ahdr->arp_data.arp_tha.addr_bytes, ehdr->dst_addr.addr_bytes, RTE_ETHER_ADDR_LEN);
        Utils::swap(&ahdr->arp_data.arp_sip, &ahdr->arp_data.arp_tip);

        // std::cout << "Arp src ip:\n";
        // Utils::print_ip(rte_cpu_to_le_32(ahdr->arp_data.arp_sip));
        // std::cout << "Arp src mac:\n";
        // Utils::print_mac(ahdr->arp_data.arp_sha.addr_bytes);
        // std::cout << "Arp tar ip:\n";
        // Utils::print_ip(rte_cpu_to_le_32(ahdr->arp_data.arp_tip));
        // std::cout << "Arp tar mac:\n";
        // Utils::print_mac(ahdr->arp_data.arp_tha.addr_bytes);
    }

    #pragma GCC diagnostic pop


    // 主进程初始化函数
    static void init_arp_table() {
        if (rte_eal_process_type() != RTE_PROC_PRIMARY) {
            assert(!"init_arp_table should only be called by primary process");
        }
        const rte_memzone *mz = rte_memzone_reserve("arp_table_instance",
                                                    sizeof(SafeMap<uint32_t, ArpTableValue>),
                                                    rte_socket_id(), 0);
        if (mz == nullptr) {
            assert(!"Cannot reserve memzone for ARP table");
        }
        new (mz->addr) SafeMap<uint32_t, ArpTableValue>("Arptable");
    }

    // 所有进程通用的获取接口
    static SafeMap<uint32_t, ArpTableValue>& get_table_instance() {
        static SafeMap<uint32_t, ArpTableValue>* table = []() -> SafeMap<uint32_t, ArpTableValue>* {
            const rte_memzone *mz = rte_memzone_lookup("arp_table_instance");
            if (mz == nullptr) {
                assert(!"ARP table memzone not found. Call init_arp_table() in primary first.");
            }
            return static_cast<SafeMap<uint32_t, ArpTableValue>*>(mz->addr);
        }();
        return *table;
    }
    inline static constexpr uint8_t Dynamic = 0;
    inline static constexpr uint8_t Static = 1;
};

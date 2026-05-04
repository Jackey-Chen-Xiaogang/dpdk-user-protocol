#pragma once
#include <rte_eal.h>
#include <rte_mempool.h>
#include <rte_mbuf.h>
#include <rte_ethdev.h>
#include <iostream>
#include "protocol/arp.hpp"
#include "protocol.hpp"
#include "infra/mempool.hpp"
#include "infra/ringbuffer.hpp"

class DPDKBurst{
inline static constexpr struct rte_eth_conf default_rte_eth_conf = [](){
    auto conf = rte_eth_conf{};
    conf.rxmode.mtu = RTE_ETHER_MAX_LEN;
    return conf;
}();

inline static constexpr uint16_t default_burst_size = 128;
inline static constexpr uint16_t default_rx_nums = 1;
inline static constexpr uint16_t default_tx_nums = 1;
inline static constexpr uint16_t default_desc = 128;
private:
    alignas(alignof(RingBuffer)) 
    std::byte in_ring_mem_[sizeof(RingBuffer)];
    std::byte out_ring_mem_[sizeof(RingBuffer)];
    RingBuffer* BurstToProtocol = nullptr;
    RingBuffer* ProtocolToBurst = nullptr;
public:
    RingBuffer*& get_burst_to_protocol_ring(){
        return BurstToProtocol;
    }

    RingBuffer*& get_protocol_to_burst_ring(){
        return ProtocolToBurst;
    }

    DPDKBurst(int argc, char**argv){
        int ret = rte_eal_init(argc, argv);
        if (ret < 0) {
            rte_exit(EXIT_FAILURE, "Error with EAL initialization\n");
        }
    }
    ~DPDKBurst(){

        int ret = rte_eth_dev_stop(Utils::portid);
        if (ret < 0) {
            rte_exit(EXIT_FAILURE, "Fail to stop port: %s\n", rte_strerror(rte_errno));
        }
        ret = rte_eth_dev_close(Utils::portid);
        if (ret < 0) {
            rte_exit(EXIT_FAILURE, "Fail to close port\n");
        }

	    DPDKMempool::get_instance().destroy(); //destroy before destroy eal and after destroy dev or it will be a seg fault
        ARP::get_timer().stop();

        ret = rte_eal_cleanup();
        if (ret < 0) {
            rte_exit(EXIT_FAILURE, "Fail to clean eal: %s\n", rte_strerror(rte_errno));
        }
        printf("Sucessfully destroy dpdk server\n");
    }

    void PortInit(
        uint16_t portid,
        uint16_t rx_queue_id,
        uint16_t tx_queue_id,
        uint16_t rx_nums = default_rx_nums,
        uint16_t tx_nums = default_tx_nums,
        uint16_t nb_rx_desc = default_desc,
        uint16_t nb_tx_desc = default_desc,
        uint16_t burst_size = default_burst_size,
        const rte_eth_rxconf* rx_conf = nullptr,
        const rte_eth_txconf* tx_conf = nullptr,
        const struct rte_eth_conf* eth_conf = &default_rte_eth_conf
    ){
        Utils::portid = portid;
        Utils::rx_queue_id = rx_queue_id;
        Utils::tx_queue_id = tx_queue_id;
        Utils::rx_nums = rx_nums;
        Utils::tx_nums = tx_nums;
        Utils::nb_rx_desc = nb_rx_desc;
        Utils::nb_tx_desc = nb_tx_desc;
        Utils::burst_size = burst_size;

        int cnt = rte_eth_dev_count_avail();
        if (cnt == 0){
            rte_exit(EXIT_FAILURE, "No available eth found\n");
        }

       if (!rte_eth_dev_is_valid_port(Utils::portid)) {
            rte_exit(EXIT_FAILURE, "Port %u invalid\n", Utils::portid);
        }

        struct rte_eth_dev_info dev_info;
        int ret = rte_eth_dev_info_get(Utils::portid, &dev_info);   //获取网卡信息
        if (ret != 0){
            rte_exit(EXIT_FAILURE, "Get dev info failed: %s\n", rte_strerror(rte_errno));
        }

        ret = rte_eth_dev_configure(
            Utils::portid, 
            Utils::rx_nums, 
            Utils::tx_nums, 
            eth_conf);
        if (ret != 0){
            rte_exit(EXIT_FAILURE, "Eth dev configs failed: %s\n", rte_strerror(rte_errno));
        }

        ret = rte_eth_rx_queue_setup(
            Utils::portid, 
            Utils::rx_queue_id, 
            Utils::nb_rx_desc, 
            rte_eth_dev_socket_id(Utils::portid),
            rx_conf,
            DPDKMempool::get_instance().data()
        );
        if (ret != 0){
            rte_exit(EXIT_FAILURE, "Rx queue set up failed: %s\n", rte_strerror(rte_errno));
        }

        if (rte_eth_tx_queue_setup(
            Utils::portid, Utils::tx_queue_id, Utils::nb_tx_desc,
            rte_eth_dev_socket_id(Utils::portid), tx_conf) != 0) {
            rte_exit(EXIT_FAILURE, "TX queue setup failed\n");
        }

        ret = rte_eth_dev_start(Utils::portid);
        if (ret < 0){
            rte_exit(EXIT_FAILURE, "Can't start port: %s\n", rte_strerror(rte_errno));
        }

        if (rte_eth_promiscuous_enable(Utils::portid) < 0){
            rte_exit(EXIT_FAILURE, "Fail to enable promiscuous: %s\n", rte_strerror(rte_errno));
        }

        ProtocolToBurst = new (&in_ring_mem_)RingBuffer{"burst to protocol", RING_F_SC_DEQ | RING_F_SP_ENQ};
        BurstToProtocol = new (&out_ring_mem_)RingBuffer{"protocol to burst", RING_F_SC_DEQ | RING_F_SP_ENQ};
        if (!ProtocolToBurst || !BurstToProtocol){
            assert(0);
        }
        Utils::ProtocolToBurst = ProtocolToBurst;
        return;
    }

    static int run(void* arg){
        std::cout << "server running\n";
        struct rte_mbuf* mbufs[Utils::burst_size];
        DPDKBurst* self = static_cast<DPDKBurst*>(arg);
        self->PortInit(0, 0, 0);
        struct rte_eth_link lk{};
        int ret = rte_eth_link_get(Utils::portid, &lk);
        if (ret < 0){
            assert(0);
        }
        while (lk.link_status != RTE_ETH_LINK_UP){
            ret = rte_eth_link_get(Utils::portid, &lk);
            if (ret < 0){
                assert(0);
            }
        }
        while (1){
            struct rte_eth_link lk{};
            int ret = rte_eth_link_get(Utils::portid, &lk);
            if (ret < 0 || lk.link_status != RTE_ETH_LINK_UP){
                assert(0);
            }
            uint16_t num_rcvd = rte_eth_rx_burst(Utils::portid, Utils::rx_queue_id, mbufs, Utils::burst_size);
            // if (num_rcvd > 0){
            //     std::cout << "burst to protocol\n";
            // }
            self->BurstToProtocol->sp_enqueue((void**)mbufs, num_rcvd, NULL);
            num_rcvd = (uint16_t)self->ProtocolToBurst->sc_dequeue((void**)mbufs, (unsigned)Utils::burst_size, NULL);
            if (num_rcvd > 0){
                uint16_t ret = rte_eth_tx_burst(Utils::portid, Utils::tx_queue_id, mbufs, num_rcvd);
                if (ret <  num_rcvd){
                    std::cout << "failed burst " << num_rcvd - ret << " packages\n";
                }
            }
            ARP::get_timer().tick();
        }
        std::cout << "Burst loop quit\n";
        return 0;
    }
};


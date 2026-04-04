#include <rte_eal.h>
#include <rte_mempool.h>
#include <rte_mbuf.h>
#include <rte_ethdev.h>
#include <stop_token>
#include "processor.hpp"

class MEMPool{
constexpr static uint32_t NB_MBUFS = 8192;
public:
    struct MEMPoolParams{
        const char* name = nullptr;
        unsigned int n = NB_MBUFS - 1;
        unsigned int cache_size = 0;
        uint16_t priv_size = 0;
        uint16_t data_room_size = RTE_MBUF_DEFAULT_BUF_SIZE;
    };
    MEMPool(const struct MEMPoolParams& params){
        if (params.name == nullptr){
            rte_exit(EXIT_FAILURE, "Mbuf name cant be nullptr");
        }
        mbuf_pool = rte_pktmbuf_pool_create(params.name, params.n, params.cache_size, params.priv_size, params.data_room_size, rte_socket_id());
        if (mbuf_pool == nullptr){
            rte_exit(EXIT_FAILURE, "Can't create mbuf: %s\n", rte_strerror(rte_errno));
        }
    }


    ~MEMPool() {
        if (mbuf_pool) {
            rte_mempool_free(mbuf_pool);
        }
    }

    struct rte_mempool* data(){
        return mbuf_pool;
    }
    MEMPool(const MEMPool&) = delete;
    MEMPool& operator=(const MEMPool&) = delete;

private:
    struct rte_mempool* mbuf_pool;
};


template<typename Processor>
class DPDKServer : public Processor{
inline static constexpr struct rte_eth_conf default_rte_eth_conf{.rxmode = {.mtu = RTE_ETHER_MAX_LEN}};
inline static constexpr uint16_t default_burst_size = 128;
inline static constexpr uint16_t default_rx_nums = 1;
inline static constexpr uint16_t default_tx_nums = 1;
inline static constexpr uint16_t default_desc = 128;
private:
    int portid_;
    int burst_size_;
    uint16_t rx_nums_;
    uint16_t tx_nums_;
    uint16_t nb_rx_desc_;
    uint16_t nb_tx_desc_;
    uint16_t rx_queue_id_;
    uint16_t tx_queue_id_;

public:
    DPDKServer(int& argc, char**&argv){
        int ret = rte_eal_init(argc, argv);
        if (ret < 0) {
            rte_exit(EXIT_FAILURE, "Error with EAL initialization\n");
        }
    }

    struct PortInitParams {
        MEMPool& pool;               // 引用成员
        int portid;
        uint16_t rx_nums = default_rx_nums;
        uint16_t tx_nums = default_tx_nums;
        uint16_t nb_rx_desc = default_desc;
        uint16_t nb_tx_desc = default_desc;
        int burst_size = default_burst_size;
        const rte_eth_rxconf* rx_conf = nullptr;
        const rte_eth_txconf* tx_conf = nullptr;
        const struct rte_eth_conf* eth_conf = &default_rte_eth_conf;
        uint16_t rx_queue_id;
        uint16_t tx_queue_id;

        PortInitParams() = delete;

        PortInitParams(MEMPool& _pool, int _portid, uint16_t _rx_queue_id, uint16_t _tx_queue_id)
            : pool(_pool),        
            portid(_portid),
            rx_queue_id(_rx_queue_id),
            tx_queue_id(_tx_queue_id){}
    };

    void PortInit(const struct PortInitParams& params){
        portid_ = params.portid;
        burst_size_ = params.burst_size;
        rx_nums_ = params.rx_nums;
        tx_nums_ = params.tx_nums;
        nb_rx_desc_ = params.nb_rx_desc;
        nb_tx_desc_ = params.nb_tx_desc;
        rx_queue_id_ = params.rx_queue_id;
        tx_queue_id_ = params.tx_queue_id;

        int cnt = rte_eth_dev_count_avail();
        if (cnt == 0){
            rte_exit(EXIT_FAILURE, "No available eth found\n");
        }

       if (!rte_eth_dev_is_valid_port(portid_)) {
            rte_exit(EXIT_FAILURE, "Port %u invalid\n", portid_);
        }

        struct rte_eth_dev_info dev_info;
        int ret = rte_eth_dev_info_get(params.portid, &dev_info);   //获取网卡信息
        if (ret != 0){
            rte_exit(EXIT_FAILURE, "Get dev info failed: %s\n", rte_strerror(rte_errno));
        }

        ret = rte_eth_dev_configure(
            params.portid, 
            params.rx_nums, 
            params.tx_nums, 
            params.eth_conf);
        if (ret != 0){
            rte_exit(EXIT_FAILURE, "Eth dev configs failed: %s\n", rte_strerror(rte_errno));
        }

        ret = rte_eth_rx_queue_setup(
            params.portid, 
            params.rx_queue_id, 
            params.nb_rx_desc, 
            rte_eth_dev_socket_id(params.portid),
            params.rx_conf,
            params.pool.data()
        );
        if (ret != 0){
            rte_exit(EXIT_FAILURE, "Rx queue set up failed: %s\n", rte_strerror(rte_errno));
        }

        if (rte_eth_tx_queue_setup(
            params.portid, params.tx_queue_id, params.nb_tx_desc,
            rte_eth_dev_socket_id(params.portid), params.tx_conf) != 0) {
            rte_exit(EXIT_FAILURE, "TX queue setup failed\n");
        }

        ret = rte_eth_dev_start(params.portid);
        if (ret < 0){
            rte_exit(EXIT_FAILURE, "Can't start port: %s\n", rte_strerror(rte_errno));
        }

        if (rte_eth_promiscuous_enable(params.portid) < 0){
            rte_exit(EXIT_FAILURE, "Fail to enable promiscuous: %s\n", rte_strerror(rte_errno));
        }

        return;
    }

    void run(std::stop_token stop){
        while (!stop.stop_requested()){

            struct rte_mbuf* mbufs[burst_size_];
            unsigned int num_rcvd = rte_eth_rx_burst(portid_, rx_queue_id_, mbufs, burst_size_);
            if (num_rcvd > burst_size_){
                rte_exit(EXIT_FAILURE, "Error receiving from eth\n");
            }
            static_cast<Processor>(this)->process(mbufs, num_rcvd);
        }
    }
};


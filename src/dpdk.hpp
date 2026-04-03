#include <rte_eal.h>
#include <rte_mempool.h>
#include <rte_mbuf.h>
#include <rte_ethdev.h>

class DPDKServer{
static constexpr struct rte_eth_conf default_rte_eth_conf{.rxmode = {.mtu = RTE_ETHER_MAX_LEN}};
inline static int rx_queue_id = 0;
private:

public:
    DPDKServer(int argc, char*argv[]){
        int ret = rte_eal_init(argc, argv);
        if (ret < 0) {
            rte_exit(EXIT_FAILURE, "Error with EAL initialization\n");
        }
    }


    struct PortInitParams {
        MEMPool& pool;
        int portid = 0;
        uint16_t rx_nums = 1;       // 默认值
        uint16_t tx_nums = 1;       // 默认值
        uint16_t nb_rx_desc = 128;  // 默认值
        const rte_eth_rxconf* rx_conf = NULL;
        const struct rte_eth_conf* eth_conf = &default_rte_eth_conf;
    };
    void PortInit(struct PortInitParams& params){

        uint16_t cnt = rte_eth_dev_count_avail();
        if (cnt == 0){
            rte_exit(EXIT_FAILURE, "No available eth found\n");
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
            rx_queue_id++, 
            params.nb_rx_desc, 
            rte_eth_dev_socket_id(params.portid),
            params.rx_conf,
            params.pool.data()
        );
        if (ret != 0){
            rte_exit(EXIT_FAILURE, "Rx queue set up failed: %s\n", rte_strerror(rte_errno));
        }
        ret = rte_eth_dev_start(params.portid);
        if (ret < 0){
            rte_exit(EXIT_FAILURE, "Can't start port: %s\n", rte_strerror(rte_errno));
        }
        return;
    }
};

class MEMPool{
constexpr static uint32_t NB_MBUFS = 8192;
public:
    struct MEMPoolParams{
        const char* name = nullptr;
        unsigned int n = NB_MBUFS;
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
    struct rte_mempool* data(){
        return mbuf_pool;
    }
private:
    struct rte_mempool* mbuf_pool;
};
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <errno.h>
#include <sys/queue.h>
#include <csignal> 
#include "dpdkburst.hpp"
#include "server.hpp"

void sig_int_handler(int) {
	std::cout << "stop echo\n";
    Utils::EchoLoop.request_stop();
}

int main(int argc, char* argv[]){
    // std::signal(SIGINT, sig_int_handler);
	DPDKBurst server(argc, argv);
	server.PortInit(0, 0, 0);
	rte_timer_subsystem_init();
	Protocol protocol(server.get_protocol_to_burst_ring(), server.get_burst_to_protocol_ring());
	UDP udp(protocol.get_ptou());
	TCP tcp(protocol.get_ptot());
	unsigned lid = rte_lcore_id();
	lid = rte_get_next_lcore(lid, 1, 0);
	rte_eal_remote_launch(protocol.process, &protocol, lid);
	lid = rte_get_next_lcore(lid, 1, 0);
	// rte_eal_remote_launch(udp.launch, &udp, lid);
	// lid = rte_get_next_lcore(lid, 1, 0);
	Utils::tcpcore = lid;
	rte_eal_remote_launch(tcp.launch, &tcp, lid);
	// lid = rte_get_next_lcore(lid, 1, 0);
	// rte_eal_remote_launch(echo, nullptr, lid);
	lid = rte_get_next_lcore(lid, 1, 0);
	rte_eal_remote_launch(tcp_sendlongpassage, nullptr, lid);
	server.run();
	// protocol.destroy();
	// tcp.destroy();
}

#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <errno.h>
#include <sys/queue.h>
#include <csignal> 
#include "dpdkserver.hpp"

static std::stop_source stop_mainloop;

void sig_int_handler(int) {
    stop_mainloop.request_stop();
}

int main(int argc, char* argv[]){
    std::signal(SIGINT, sig_int_handler);
	DPDKBurst server(argc, argv);
	server.PortInit(0, 0, 0);
	rte_timer_subsystem_init();
	Protocol<UDPEcho>protocol(server.get_out_ring(), server.get_in_ring());
	unsigned lid = rte_lcore_id();
	rte_eal_remote_launch(protocol.process, &protocol, rte_get_next_lcore(lid, 1, 0));
	server.run(stop_mainloop.get_token());
}
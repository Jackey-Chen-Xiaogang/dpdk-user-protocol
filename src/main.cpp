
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
	DPDKServer<UDPEcho> server(argc, argv);
	server.PortInit(0, 0, 0);
	rte_timer_subsystem_init();
	server.run(stop_mainloop.get_token());
}
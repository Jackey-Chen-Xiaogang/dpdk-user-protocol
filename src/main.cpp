

#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <errno.h>
#include <sys/queue.h>

#include <rte_memory.h>
#include <rte_launch.h>
#include <rte_eal.h>
#include <rte_per_lcore.h>
#include <rte_lcore.h>
#include <rte_debug.h>
#include "dpdkserver.hpp"

int main(int argc, char* argv[]){
	DPDKServer<UDPEcho> server(argc, argv);
	MEMPool pool({"membuf1", 127});
	server.PortInit({pool, 0, 0, 0});
}
#include "ringbuffer.hpp"
#include "../utils.hpp"

RingBuffer::RingBuffer(){
    std::string name("default construct");
    name += std::to_string(Utils::get_cnt().load());
    ring = rte_ring_create(name.data(), 1024*8, rte_socket_id(), 0);
    if (ring == nullptr){
        rte_exit(EXIT_FAILURE, "name duplicated: default construct\n");
    }
}
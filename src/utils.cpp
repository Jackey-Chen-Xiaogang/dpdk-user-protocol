#include "utils.hpp"

int Utils::portid = 0;
uint16_t Utils::rx_queue_id = 0;
uint16_t Utils::tx_queue_id = 0;
uint16_t Utils::rx_nums = 0;
uint16_t Utils::tx_nums = 0;
uint16_t Utils::nb_rx_desc = 0;
uint16_t Utils::nb_tx_desc = 0;
int Utils::burst_size = 0;

std::stop_source Utils::BurstLoop;
std::stop_source Utils::ProtocolLoop;
std::stop_source Utils::UDPLoop;
std::stop_source Utils::EchoLoop;

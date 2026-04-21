#include "utils.hpp"
#include "interface.hpp"
#include <memory>
#include "posix/socket.hpp"
#include "posix/fd.hpp"

uint16_t Utils::portid = 0;
uint16_t Utils::rx_queue_id = 0;
uint16_t Utils::tx_queue_id = 0;
uint16_t Utils::rx_nums = 0;
uint16_t Utils::tx_nums = 0;
uint16_t Utils::nb_rx_desc = 0;
uint16_t Utils::nb_tx_desc = 0;
uint16_t Utils::burst_size = 0;

std::stop_source Utils::BurstLoop;
std::stop_source Utils::ProtocolLoop;
std::stop_source Utils::UDPLoop;
std::stop_source Utils::EchoLoop;

unsigned Utils::tcpcore = 0;

void Utils::print_fd(int fd){
    std::shared_ptr<void> ptr = FileDescriptor::get_instance().get_info(fd);
    TcpSocket* socket = (TcpSocket*)ptr.get();
    std::cout << "src ip:\n";
    Utils::print_ip(socket->srcip);
    std::cout << "src port:\n";
    std::cout << socket->srcport << '\n';
    std::cout << "tar ip:\n";
    Utils::print_ip(socket->tarip);
    std::cout << "tar port:\n";
    std::cout << socket->tarport << '\n';
}
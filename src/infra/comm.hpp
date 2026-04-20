#pragma once
#include <cstdint>
#include <string>

typedef struct TcpMsg {
    uint16_t len;
    std::string msg;
    TcpMsg(const char* data, uint16_t length)
    :len(length), msg(data, length) {}
} TcpMsg;
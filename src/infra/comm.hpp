#pragma once
#include <cstdint>
#include <string>
#include "SharedString.hpp"

typedef struct TcpMsg {
    uint16_t len;
    SharedString msg;
    TcpMsg(const char* data, uint16_t length)
    :len(length), msg(data, length) {}
    ~TcpMsg() = default;
} TcpMsg;
#include "socket.hpp"

int Option::add_option(char* st, int total_len){
    int cur = 0;
    while (cur < total_len) {
        uint8_t kind = *(uint8_t*)(st + cur);

        if (kind == TCP_OPT_END) {
            break; 
        }

        if (kind == TCP_OPT_NOP) {
            cur++;
            continue;
        }

        if (cur + 1 >= total_len) return -1;
        uint8_t opt_len = *(uint8_t*)(st + cur + 1);

        if (opt_len < 2) return -1;
        if (cur + opt_len > total_len) return -1;

        switch (kind) {
            case TCP_OPT_MSS: {
                if (opt_len != 4) return -1;
                mss = ntohs(*(uint16_t*)(st + cur + 2));
                break;
            }

            case TCP_OPT_SACK_PERM: {
                if (opt_len != 2) return -1;
                sack = true;
                break;
            }

            case TCP_OPT_WS: {
                if (opt_len != 3) return -1;
                windowscale = *(uint8_t*)(st + cur + 2);
                break;
            }

            case TCP_OPT_TIMESTAMP: {
                if (opt_len != 10) return -1;
                timestamp = true;
                add_timestamp(st + cur + 2);
                break;
            }

            default:
                break;
        }

        cur += opt_len;
    }
    return true;
}


int Option::add_timestamp(char* st){
    uint8_t op = *st;
    if (op != TCP_OPT_TIMESTAMP){
        return -1;
    }
    if((uint8_t)st[1] != 10){
        return -1;
    }
    char* time = st + 2;
    uint32_t* cur = (uint32_t*)time;
    uint32_t* prev = (uint32_t*)(time + 4);
    *prev = *cur;
    *cur = htonl(get_time());
    return 0;
}

void Option::encode_timestamp(char* time){
    *time = 1;
    ++time;
    *time = 1;
    ++time;
    *time = 8;
    ++time;
    *time = 10;
    ++time;
    *(uint32_t*)time = htonl(get_time());
    time += 4;
    *(uint32_t*)time = 0;
}
#pragma once
#include <array>
#include <rte_malloc.h>
#include <memory>
#include <atomic>

class FileDescriptor{
static constexpr int FdMax = 1024;
private:
    std::array<std::shared_ptr<void>, FdMax> FdArray;
    std::array<std::atomic<bool>, FdMax> BitMap;
public:
    FileDescriptor(){
        BitMap[0] = true;
    }

    int get_fd(){
        bool expected = false;
        for (int i = 110; i < FdMax; ++i){
            if (BitMap[i].compare_exchange_weak(expected, true, std::memory_order_acq_rel, std::memory_order_relaxed) == true){
                return i;
            }
        }
        return -1;
    }
    bool get_fd(int fd){
        bool expected = false;
        if (BitMap[fd].compare_exchange_weak(expected, true, std::memory_order_acq_rel, std::memory_order_relaxed) == true){
            return true;
        }
        return false;
    }

    std::shared_ptr<void> get_info(int fd){
        return FdArray[fd];
    }
    void erase(int fd){
        FdArray[fd] = nullptr;
        BitMap[fd] = false;
    }
    void insert(int fd, void* ptr){
        if (BitMap[fd] != true){
            assert(!"insert info in unmapped fd");
        }
        FdArray[fd] = std::shared_ptr<void>(ptr, [](void* p){
            rte_free(p);
        });
    }

    static FileDescriptor& get_instance(){
        static FileDescriptor FD;
        return FD;
    }
};

class Fd{
public:
    enum : uint8_t {   //int和std::atomic<uint8_t>比较会出现问题,而且编译器不会警告
        UNREADY,
        READY
    };

    int fd;
    std::atomic<uint8_t> status;
};
#pragma once
#include <array>
#include <rte_malloc.h>
#include <memory>
#include <atomic>
#include "../infra/allocator.hpp"
#include "../infra/SharedPtr.hpp"

class FileDescriptor{
static constexpr int FdMax = 1024;
private:
    std::array<SharedPtr<void>, FdMax> FdArray;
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

    SharedPtr<void> get_info(int fd){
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
        FdArray[fd] = SharedPtr<void>(ptr);
    }
    bool check(int fd){
        return BitMap[fd];
    }

    static FileDescriptor& get_instance() {
        static FileDescriptor* fd = []() -> FileDescriptor* {
            const struct rte_memzone *mz = rte_memzone_lookup("fd_instance");
            if (mz == nullptr) {
                assert(!"FileDescriptor memzone not found. "
                        "Did you call init_file_descriptor() in primary?");
            }
            return static_cast<FileDescriptor*>(mz->addr);
        }(); 
        return *fd;
    }
    static void fd_init(){
        const rte_memzone *m = rte_memzone_reserve("fd_instance", sizeof(FileDescriptor), rte_socket_id(), 0);
        if (m == nullptr){
            assert(!"reserve fd instance failed");
        }
        new (m->addr) FileDescriptor();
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
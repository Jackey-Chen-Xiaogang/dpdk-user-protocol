#pragma once
#include "../infra/SafeMap.hpp"
#include "../infra/SafeUnorderedSet.hpp"
#include <optional>
#include <coroutine>
#include "fd.hpp"

class CoroScheduler{
public:
    SafeMap<int, std::coroutine_handle<>> WatchMap;
    SafeUnorderedSet<int> ReadySet;

    static CoroScheduler& get_sch(){
        static CoroScheduler sch;
        return sch;
    }

    void run(){
        while(1){
            if (ReadySet.size() == 0){
                sleep(0);
                continue;
            }
            int fd;
            bool flag = ReadySet.take_one(fd);
            if (flag == false){
                continue;
            }
            auto h = WatchMap.get(fd);
            if (h.done()){
                h.destroy();
            }else{
                h.resume();
            }
        }
        return;
    }

    void watch(int fd, std::coroutine_handle<> h){
        WatchMap.insert(fd, h);
        std::shared_ptr<void> ptr = FileDescriptor::get_instance().get_info(fd);
        ((Fd*)ptr.get())->status = Fd::UNREADY;
    }

    void unwatch(int fd){
        WatchMap.erase(fd);
        std::shared_ptr<void> ptr = FileDescriptor::get_instance().get_info(fd);
        ((Fd*)ptr.get())->status = Fd::UNWATCH;
    }

    void callback(int fd){
        std::shared_ptr<void> ptr = FileDescriptor::get_instance().get_info(fd);
        ((Fd*)ptr.get())->status = Fd::READY;
        if (WatchMap.count(fd) != 0){
            ReadySet.insert(fd);
        }
    }

    void unready(int fd){
        std::shared_ptr<void> ptr = FileDescriptor::get_instance().get_info(fd);
        if (((Fd*)ptr.get())->status == Fd::READY){
            ((Fd*)ptr.get())->status = Fd::UNREADY;
            if (WatchMap.count(fd) != 0){
                ReadySet.erase(fd);
            }
        }
    }

};

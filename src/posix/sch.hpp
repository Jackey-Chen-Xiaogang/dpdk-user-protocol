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
            int fd;
            bool flag = ReadySet.take_one(fd);
            if (flag == false){
                continue;
            }
            auto h = WatchMap.get(fd);
            std::cout << "sch " << fd << "\n";
            if (h.has_value() == 0){
                assert(0);
            }
            if (h.value().done()){
                h.value().destroy();
            }else{
                h.value().resume();
            }
            std::shared_ptr<void> ptr = FileDescriptor::get_instance().get_info(fd);
            ((Fd*)ptr.get())->status = Fd::UNREADY;
        }
        return;
    }

    void watch(int fd, std::coroutine_handle<> h){
        std::cout << "watch " << fd << "\n";
        WatchMap.insert(fd, h);
        std::shared_ptr<void> ptr = FileDescriptor::get_instance().get_info(fd);
        ((Fd*)ptr.get())->status = Fd::UNREADY;
    }

    void callback(int fd){
        // std::cout << "callback" << fd << "\n";
        std::shared_ptr<void> ptr = FileDescriptor::get_instance().get_info(fd);
        ReadySet.insert(fd);
        ((Fd*)ptr.get())->status = Fd::READY;
    }
};

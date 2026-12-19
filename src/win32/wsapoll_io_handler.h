#pragma once

#include <simpleipc/common/io_handler.h>
#include <unordered_map>
#include <mutex>
#include <thread>

namespace simpleipc {

class wsapoll_io_handler : public io_handler {

private:
    struct callback_set {
        fd_callback data_cb, close_cb;
    };

    std::unordered_map<int, callback_set> cbs;
    bool running = true;
    std::recursive_mutex cbm;
    std::thread thread;
    unsigned long long wake_socket = 0;

    void run();

    void wake();

public:
    wsapoll_io_handler();

    ~wsapoll_io_handler();

    void add_socket(int fd, fd_callback data_cb, fd_callback close_cb) override;

    void remove_socket(int fd) override;

};

}

#include "wsapoll_io_handler.h"

#include "../common/sock_compat.h"
#include <vector>
#include <chrono>
#include <stdexcept>

using namespace simpleipc;

wsapoll_io_handler::wsapoll_io_handler() {
    sock_init();
    SOCKET s = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET)
        throw std::runtime_error("Failed to create wake socket");
    sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = 0;
    int len = sizeof(addr);
    if (::bind(s, (const sockaddr*) &addr, sizeof(addr)) != 0 || ::getsockname(s, (sockaddr*) &addr, &len) != 0 ||
        ::connect(s, (const sockaddr*) &addr, sizeof(addr)) != 0) {
        ::closesocket(s);
        throw std::runtime_error("Failed to set up wake socket");
    }
    sock_set_nonblocking((int) s);
    wake_socket = (unsigned long long) s;
    thread = std::thread(&wsapoll_io_handler::run, this);
}

wsapoll_io_handler::~wsapoll_io_handler() {
    cbm.lock();
    running = false;
    cbm.unlock();
    wake();
    thread.join();
    ::closesocket((SOCKET) wake_socket);
}

void wsapoll_io_handler::wake() {
    char b = 1;
    ::send((SOCKET) wake_socket, &b, 1, 0);
}

void wsapoll_io_handler::add_socket(int fd, fd_callback data_cb, fd_callback close_cb) {
    sock_set_nonblocking(fd);
    cbm.lock();
    cbs[fd] = {data_cb, close_cb};
    cbm.unlock();
    wake();
}

void wsapoll_io_handler::remove_socket(int fd) {
    cbm.lock();
    cbs.erase(fd);
    cbm.unlock();
    wake();
}

void wsapoll_io_handler::run() {
    std::vector<WSAPOLLFD> fds;
    while (true) {
        fds.clear();
        {
            std::lock_guard<std::recursive_mutex> lock(cbm);
            if (!running)
                break;
            WSAPOLLFD w;
            w.fd = (SOCKET) wake_socket;
            w.events = POLLIN;
            w.revents = 0;
            fds.push_back(w);
            for (auto& kv : cbs) {
                WSAPOLLFD p;
                p.fd = (SOCKET) kv.first;
                p.events = POLLIN;
                p.revents = 0;
                fds.push_back(p);
            }
        }
        bool has_listener = false;
        for (size_t i = 1; i < fds.size(); i++) {
            int l = 0;
            int ol = sizeof(l);
            ::getsockopt(fds[i].fd, SOL_SOCKET, SO_ACCEPTCONN, (char*) &l, &ol);
            if (l)
                has_listener = true;
        }
        int n = ::WSAPoll(fds.data(), (ULONG) fds.size(), has_listener ? 10 : -1);
        if (n < 0 && !has_listener) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            continue;
        }
        if (fds[0].revents & POLLIN) {
            char buf[64];
            while (::recv((SOCKET) wake_socket, buf, sizeof(buf), 0) > 0) {
            }
        }
        for (size_t i = 1; i < fds.size(); i++) {
            short ev = fds[i].revents;
            int lst = 0;
            int lsl = sizeof(lst);
            ::getsockopt(fds[i].fd, SOL_SOCKET, SO_ACCEPTCONN, (char*) &lst, &lsl);
            if (lst && !(ev & (POLLHUP | POLLERR | POLLNVAL)))
                ev = POLLIN;
            if (ev == 0)
                continue;
            int fd = (int) fds[i].fd;
            callback_set cb;
            {
                std::lock_guard<std::recursive_mutex> lock(cbm);
                auto it = cbs.find(fd);
                if (it == cbs.end())
                    continue;
                cb = it->second;
            }
            bool closed = (ev & (POLLHUP | POLLERR | POLLNVAL)) != 0;
            if (!closed && (ev & POLLIN)) {
                int listening = 0;
                int optlen = sizeof(listening);
                ::getsockopt(fds[i].fd, SOL_SOCKET, SO_ACCEPTCONN, (char*) &listening, &optlen);
                if (!listening) {
                    char c;
                    int r = ::recv(fds[i].fd, &c, 1, MSG_PEEK);
                    if (r == 0)
                        closed = true;
                }
            }
            if (closed) {
                {
                    std::lock_guard<std::recursive_mutex> lock(cbm);
                    cbs.erase(fd);
                }
                if (cb.close_cb)
                    cb.close_cb(fd);
            } else if (ev & POLLIN) {
                if (cb.data_cb)
                    cb.data_cb(fd);
            }
        }
    }
}

io_handler& io_handler::get_instance() {
    static wsapoll_io_handler instance;
    return instance;
}

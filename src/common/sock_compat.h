#pragma once

#include <cstddef>
#include <cstring>
#include <climits>
#include <string>
#include <stdexcept>
#include <sys/types.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <afunix.h>
#include <io.h>
#else
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <fcntl.h>
#endif

namespace simpleipc {

#ifdef _WIN32

inline void sock_init() {
    static WSADATA data;
    static int result = WSAStartup(MAKEWORD(2, 2), &data);
    (void) result;
}

inline int sock_create() {
    sock_init();
    SOCKET s = ::socket(AF_UNIX, SOCK_STREAM, 0);
    return s == INVALID_SOCKET ? -1 : (int) s;
}

inline int sock_accept(int fd) {
    SOCKET s = ::accept((SOCKET) fd, nullptr, nullptr);
    return s == INVALID_SOCKET ? -1 : (int) s;
}

inline int sock_close(int fd) { return ::closesocket((SOCKET) fd); }

inline void sock_shutdown(int fd) { ::shutdown((SOCKET) fd, SD_BOTH); }

inline ssize_t sock_read(int fd, char *data, size_t len) {
    return ::recv((SOCKET) fd, data, (int) (len > (size_t) INT_MAX ? INT_MAX : len), 0);
}

inline ssize_t sock_write(int fd, const char *data, size_t len) {
    size_t done = 0;
    while (done < len) {
        int n = ::send((SOCKET) fd, data + done, (int) ((len - done) > (size_t) INT_MAX ? INT_MAX : (len - done)), 0);
        if (n <= 0) {
            if (n < 0 && WSAGetLastError() == WSAEWOULDBLOCK) {
                fd_set w;
                FD_ZERO(&w);
                FD_SET((SOCKET) fd, &w);
                timeval tv = {1, 0};
                if (::select(0, nullptr, &w, nullptr, &tv) > 0)
                    continue;
            }
            return done > 0 ? (ssize_t) done : -1;
        }
        done += (size_t) n;
    }
    return (ssize_t) done;
}

inline int sock_unlink(const char *path) { return ::_unlink(path); }

inline void sock_set_nonblocking(int fd) {
    u_long mode = 1;
    ::ioctlsocket((SOCKET) fd, FIONBIO, &mode);
}

#else

inline int sock_create() { return ::socket(AF_UNIX, SOCK_STREAM, 0); }

inline int sock_accept(int fd) { return ::accept(fd, nullptr, nullptr); }

inline int sock_close(int fd) { return ::close(fd); }

inline void sock_shutdown(int fd) { ::shutdown(fd, SHUT_RDWR); }

inline ssize_t sock_read(int fd, char *data, size_t len) { return ::read(fd, data, len); }

inline ssize_t sock_write(int fd, const char *data, size_t len) { return ::write(fd, data, len); }

inline int sock_unlink(const char *path) { return ::unlink(path); }

inline void sock_set_nonblocking(int fd) {
    int flags = ::fcntl(fd, F_GETFL, 0);
    if (flags >= 0)
        ::fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

#endif

}

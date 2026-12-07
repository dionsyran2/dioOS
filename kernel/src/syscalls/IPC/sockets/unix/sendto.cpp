#include <syscalls/sockets.h>
#include <syscalls/syscalls.h>

long unix_socket_t::sendto(const void *buffer, size_t size, int flags, const sockaddr* addr, size_t addrlen) {
    (void)addr;
    (void)addrlen;
    return this->send(buffer, size, flags);
}
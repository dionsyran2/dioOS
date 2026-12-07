#include <syscalls/sockets.h>
#include <syscalls/syscalls.h>

long unix_socket_t::recvfrom(void *buffer, size_t size, int flags, const sockaddr* src_addr, size_t *addrlen) {
    (void)src_addr;
    if (addrlen) *addrlen = 0;
    return this->recv(buffer, size, flags);
}
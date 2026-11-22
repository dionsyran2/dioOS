#include <syscalls/sockets.h>
#include <syscalls/syscalls.h>

long unix_socket_t::send(const void *buffer, size_t size, int flags) {

    return -ENOSYS;
}
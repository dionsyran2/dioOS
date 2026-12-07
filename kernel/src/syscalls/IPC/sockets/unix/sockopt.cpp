#include <syscalls/sockets.h>
#include <syscalls/syscalls.h>

long unix_socket_t::getsockopt(int level, int optname, void *optval, size_t *optlen) {
    (void)level;
    (void)optname;
    (void)optval;
    (void)optlen;
    return -ENOPROTOOPT;
}

long unix_socket_t::setsockopt(int level, int optname, void *optval, size_t *optlen) {
    (void)level;
    (void)optname;
    (void)optval;
    (void)optlen;
    return 0;
}
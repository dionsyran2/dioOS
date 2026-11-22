#pragma once
#include <stdint.h>
#include <stddef.h>
#include <sys/sockets.h>
#include <structures/lists/linked_list.h>

struct vnode_t;
struct task_t;

class socket_t {
    public:
    virtual long connect(const sockaddr* addr, size_t addrlen) = 0;
    virtual long listen(int backlog) = 0;
    virtual long accept(sockaddr *addr, size_t *addrlen) = 0;
    virtual long send(const void *buffer, size_t size, int flags) = 0;
    virtual long recv(void *buffer, size_t size, int flags) = 0;
    virtual long sendto(const void *buffer, size_t size, int flags, const sockaddr* addr, size_t addrlen) = 0;
    virtual long recvfrom(void *buffer, size_t size, int flags, const sockaddr* src_addr, size_t *addrlen) = 0;
    virtual long getsockopt(int level, int optname, void *optval, size_t *optlen) = 0;
    virtual long setsockopt(int level, int optname, void *optval, size_t *optlen) = 0;

    int family;
    vnode_t *socket_vnode;
};

enum unix_socket_state {
    S_STATE_NONE = 0,
    S_STATE_LISTENING = 1,
    S_STATE_CONNECTED = 2,
    S_STATE_REJECTED  = 3,
};

class unix_socket_t : public socket_t {
    public:
    long connect(const sockaddr* addr, size_t addrlen);
    long listen(int backlog);
    long accept(sockaddr *addr, size_t *addrlen);
    long send(const void *buffer, size_t size, int flags);
    long recv(void *buffer, size_t size, int flags);
    long sendto(const void *buffer, size_t size, int flags, const sockaddr* addr, size_t addrlen);
    long recvfrom(void *buffer, size_t size, int flags, const sockaddr* src_addr, size_t *addrlen);
    long getsockopt(int level, int optname, void *optval, size_t *optlen);
    long setsockopt(int level, int optname, void *optval, size_t *optlen);

    unix_socket_state state = S_STATE_NONE;

    // Listening
    int backlog = 0;
    kstd::linked_list_t<unix_socket_t *> pending_connections;
    task_t *listener;

    // Connection
    unix_socket_t *connected_socket;
};



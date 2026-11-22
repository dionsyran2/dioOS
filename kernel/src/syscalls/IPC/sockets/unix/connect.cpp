#include <syscalls/sockets.h>
#include <syscalls/syscalls.h>

long unix_socket_t::connect(const sockaddr* addr, size_t addrlen) {
    task_t *self = task_scheduler::get_current_task();

    // Check if the state is valid
    if (this->state != S_STATE_NONE) return -EISCONN;
    if (addrlen > 128 || addrlen <= sizeof(uint16_t)) return -EINVAL;

    sockaddr_un *un = (sockaddr_un*)addr;
    
    // Invalid state
    if (un->sun_family != AF_UNIX) return -EINVAL;

    char path[109] = { 0 };
    size_t path_len = addrlen - sizeof(uint16_t);
    if (path_len > 108) path_len = 108;
    
    memcpy(path, un->sun_path, path_len);

    if (path[0] == '\0') return -EINVAL;

    // Resolve the socket
    vnode_t *socket_node = vfs::resolve_path(path);
    if (socket_node == nullptr) return -ENOENT;

    if (!S_ISSOCK(socket_node->attributes.mode)) {
        socket_node->close();
        return -EINVAL;
    }

    // Get the actual socket structure
    vnode_t *bound = vfs::resolve_socket(socket_node);
    socket_node->close();

    if (!bound) return -ENOENT;

    // Validate that its AF_UNIX
    socket_t *generic = (socket_t*)bound->fs_data;
    kprintf("\e[0;31mSOCKET: %p %p\e[0m\n", generic, bound);
    if (!generic) return -ENOENT;
    if (generic->family != AF_UNIX) return -EPROTOTYPE;

    // Get its unix socket structure
    unix_socket_t *socket = (unix_socket_t *)generic;
    if (socket->state != S_STATE_LISTENING) return -ECONNREFUSED;
    if (socket->backlog == socket->pending_connections.size()) return -ECONNREFUSED;

    this->listener = self;

    // Add to pending_connections list and unblock
    socket->pending_connections.lock();
    socket->pending_connections.add(this);
    socket->listener->unblock();
    socket->pending_connections.unlock();

    // Block self
    self->block();

    // Handle failure / success
    if (this->state == S_STATE_REJECTED) {
        this->state = S_STATE_NONE;
        return -ECONNREFUSED;
    }
    if (this->state == S_STATE_CONNECTED) return 0;

    // A signal interrupted us
    socket->pending_connections.lock();
    for (int i = 0; i < socket->pending_connections.size(); i++) {
        if (socket->pending_connections.get(i) != this) continue;
        
        socket->pending_connections.remove(i);
        break;
    }
    socket->pending_connections.unlock();

    return -EINTR;
}
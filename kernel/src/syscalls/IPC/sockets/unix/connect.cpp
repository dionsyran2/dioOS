#include <syscalls/sockets.h>
#include <syscalls/syscalls.h>
#include <vfs/vfs.h>
#include <vfs/vnode.h>

#include <kstdio.h>

long unix_socket_t::connect(const sockaddr *addr, size_t addrlen) {
    task_t *self = task_scheduler::get_current_task();
    if (!self) return -EINVAL;

    if (this->state != S_STATE_NONE) return -EISCONN;
    if (addrlen > 128 || addrlen <= sizeof(uint16_t)) return -EINVAL;

    sockaddr_un *un = (sockaddr_un *)addr;
    if (un->sun_family != AF_UNIX) return -EINVAL;

    vnode_t *bound = nullptr;

    if (un->sun_path[0] == '\0') {
        size_t name_len = addrlen - offsetof(struct sockaddr_un, sun_path) - 1;
        uint64_t hash = hash_abstract_name(un->sun_path + 1, name_len);
        bound = ::abstract_sockets.search(hash);
        if (!bound) {
            return -ECONNREFUSED;
        }
    } else {
        char path[109] = { 0 };
        size_t path_len = addrlen - offsetof(struct sockaddr_un, sun_path);
        if (path_len > 108) path_len = 108;
        memcpy(path, un->sun_path, path_len);

        int err = 0;
        vnode_t *socket_node = vfs::resolve_path(path, MAY_READ | MAY_WRITE, err);
        if (!socket_node) {
            return -ENOENT;
        }
        if (!S_ISSOCK(socket_node->attributes.mode)) {
            serialf("!Sock\n");
            socket_node->close();
            return -ECONNREFUSED;
        }

        bound = vfs::resolve_socket(socket_node);
        socket_node->close();
        if (!bound) {
            return -ECONNREFUSED;
        }
    }

    socket_t *generic = (socket_t *)bound->fs_data;
    if (!generic || generic->family != AF_UNIX) return -EPROTOTYPE;

    unix_socket_t *server = (unix_socket_t *)generic;

    server->pending_connections.lock();
    if (server->state != S_STATE_LISTENING || server->backlog <= server->pending_connections.size()) {
        server->pending_connections.unlock();
        serialf("REFU\n");
        return -ECONNREFUSED;
    }

    this->state = S_STATE_CONNECTING;
    this->listener = self;

    server->pending_connections.add(this);
    if (server->listener) {
        server->listener->unblock(0);
    }
    server->_wake_poll_list(POLLIN);
    
    serialf("[connect] pid=%d server=%p state=%d listener=%p poll_list=%d\n",
        self->pid, server, server->state, server->listener, server->poll_list.size());
        
    int status = 0;
    while (this->state == S_STATE_CONNECTING) {
        self->prepare_sleep();
        server->pending_connections.unlock();

        status = self->commit_sleep(IO, 0);
        server->pending_connections.lock();

        if (status < 0) {
            break; // Interrupted by signal (-EINTR)
        }
    }

    this->listener = nullptr;

    if (this->state == S_STATE_CONNECTED) {
        server->pending_connections.unlock();
        return 0;
    }

    if (this->state == S_STATE_REJECTED) {
        this->state = S_STATE_NONE;
        server->pending_connections.unlock();
        serialf("REJECT\n");
        return -ECONNREFUSED;
    }

    // Remove ourselves from the backlog if interrupted before accept() popped us
    for (int i = 0; i < server->pending_connections.size(); i++) {
        if (server->pending_connections.get(i) == this) {
            server->pending_connections.remove_at(i);
            break;
        }
    }

    this->state = S_STATE_NONE;
    server->pending_connections.unlock();
    return (status < 0) ? status : -EINTR;
}
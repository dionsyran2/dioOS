#include <syscalls/sockets.h>
#include <syscalls/syscalls.h>
#include <vfs/vnode.h> 

long unix_socket_t::accept(sockaddr *addr, size_t *addrlen) {
    if (this->state != S_STATE_LISTENING) return -EINVAL;

    task_t *self = task_scheduler::get_current_task();

    this->pending_connections.lock();
    while (this->pending_connections.size() == 0) {
        this->pending_connections.unlock();
        self->block();
        this->pending_connections.lock();
    }

    // Keep the lock while we transition the client
    unix_socket_t *client = this->pending_connections.get(0);
    this->pending_connections.remove(0);

    unix_socket_t *server_sock = new unix_socket_t();
    server_sock->family = AF_UNIX;
    server_sock->state = S_STATE_CONNECTED;
    
    server_sock->peer = client;
    client->peer = server_sock;

    vnode_t *new_vnode = new vnode_t();
    new_vnode->attributes.mode = S_IFSOCK | 0777;
    new_vnode->operations = this->socket_vnode->operations; 
    new_vnode->fs_data = server_sock;
    server_sock->socket_vnode = new_vnode;

    client->state = S_STATE_CONNECTED;
    
    // Now it is safe to unblock the client and drop the lock
    if (client->listener) client->listener->unblock();
    this->pending_connections.unlock();

    return self->fd_table->open_file(nullptr, new_vnode, O_RDWR);
}
#include <syscalls/sockets.h>
#include <syscalls/syscalls.h>
#include <vfs/vnode.h> 

long unix_socket_t::accept(sockaddr *addr, size_t *addrlen) {
    (void)addr;
    (void)addrlen;

    if (this->state != S_STATE_LISTENING) return -EINVAL;

    task_t *self = task_scheduler::get_current_task();
    if (!self || !self->fd_table) return -EINVAL;

    this->pending_connections.lock();
    this->listener = self;

    while (this->pending_connections.size() == 0) {
        if (this->state != S_STATE_LISTENING) {
            this->listener = nullptr;
            this->pending_connections.unlock();
            return -EINVAL;
        }

        self->prepare_sleep();
        this->pending_connections.unlock();

        int status = self->commit_sleep(IO, 0);
        if (status < 0) {
            return status;
        }

        this->pending_connections.lock();
        this->listener = self;
    }

    unix_socket_t *client = this->pending_connections.get(0);
    this->pending_connections.remove_at(0);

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

    if (client->listener) {
        client->listener->unblock(0);
        client->listener = nullptr;
    }

    this->pending_connections.unlock();

    this->listener = nullptr;
    return self->fd_table->open_file(nullptr, new_vnode, O_RDWR);
}
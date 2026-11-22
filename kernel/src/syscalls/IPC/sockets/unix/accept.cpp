#include <syscalls/sockets.h>
#include <syscalls/syscalls.h>

long unix_socket_t::accept(sockaddr *addr, size_t *addrlen) {
    if (this->state != S_STATE_LISTENING) return -EINVAL;

    task_t *self = task_scheduler::get_current_task();

    // Acquire the lock
    this->pending_connections.lock();

    // If there are no pending connections block
    if (this->pending_connections.size() == 0) {
        this->pending_connections.unlock();
        self->block();
        this->pending_connections.lock();
    }

    // If its still zero and we woke up, must have been a signal
    if (this->pending_connections.size() == 0) {
        this->pending_connections.unlock();
        return -EINTR;
    }

    // Accept the first connection
    unix_socket_t *pending = this->pending_connections.get(0);
    this->pending_connections.remove(0);
    this->pending_connections.unlock();

    pending->state = S_STATE_CONNECTED;
    pending->connected_socket = this;

    if (pending->listener) pending->listener->unblock();

    return self->fd_table->open_file(nullptr, pending->socket_vnode, O_RDWR);
}
#include <syscalls/sockets.h>
#include <syscalls/syscalls.h>
#include <dbits/poll.h>

long unix_socket_t::send(const void *buffer, size_t size, int flags) {
    if (!this->peer || this->state != S_STATE_CONNECTED) {
        return -EPIPE; // Connection is closed or doesn't exist
    }

    this->peer->buffer.lock();
    size_t ret = this->peer->buffer.write((char*)buffer, size);
    this->peer->buffer.unlock();
    
    this->peer->_wake_poll_list(POLLIN);
    
    return ret;
}
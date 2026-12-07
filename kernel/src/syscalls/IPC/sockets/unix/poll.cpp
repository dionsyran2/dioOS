#include <syscalls/sockets.h>
#include <syscalls/syscalls.h>
#include <dbits/poll.h>

void unix_socket_t::_wake_poll_list(int event) {
    this->poll_list.lock();

    for (int i = 0; i < this->poll_list.size(); i++) {
        poll_table_t *pt = this->poll_list.get(i);

        if (pt->events & event) {
            pt->callback(pt);
        }
    }

    this->poll_list.unlock();
}

int unix_socket_t::poll(int events, poll_table_t *pt) {
    if (this->state == S_STATE_NONE) return 0;
    
    if (pt != nullptr) {
        pt->poll_list.lock();
        this->poll_list.lock();

        bool found = false;
        for (int i = 0; i < this->poll_list.size(); i++) {
            if (this->poll_list.get(i) == pt) {
                found = true;
                break;
            }
        }

        if (!found) {
            this->poll_list.add(pt);
            pt->poll_list.add(&this->poll_list);
        }

        this->poll_list.unlock();
        pt->poll_list.unlock();
    }

    bool in = false;

    if (this->state == S_STATE_CONNECTED) {
        this->buffer.lock();
        in = this->buffer.data_length() > 0;
        this->buffer.unlock();
    } else if (this->state == S_STATE_LISTENING) {
        in = (this->pending_connections.size() > 0);
    }
    
    // Connected if peer exists
    bool out = (this->peer != nullptr); 
    bool hup = (this->state == S_STATE_DISCONNECTED || (this->state == S_STATE_CONNECTED && this->peer == nullptr));

    int ret = 0;
    if ((events & POLLIN) && (in || hup)) ret |= POLLIN;
    if ((events & POLLOUT) && out) ret |= POLLOUT;
    if (hup) ret |= POLLHUP;

    return ret;
}
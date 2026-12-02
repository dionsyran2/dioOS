#include <syscalls/sockets.h>
#include <syscalls/syscalls.h>
#include <dbits/poll.h>

void unix_sock_recv_cb(poll_table_t *pt) {
    if (!pt || !pt->ctx) return;
    task_t *task = (task_t*)pt->ctx;
    task->unblock();
}

long unix_socket_t::recv(void *buffer, size_t size, int flags) {
    task_t *self = task_scheduler::get_current_task();
    
    while (true) {
        this->buffer.lock();
        if (this->buffer.data_length() > 0) {
            size_t ret = this->buffer.read((char*)buffer, size);
            this->buffer.unlock();
            return ret;
        }
        this->buffer.unlock();

        // If buffer is empty and peer disconnected, it's EOF
        if (!this->peer || this->state == S_STATE_DISCONNECTED) {
            return 0; 
        }

        if (flags & O_NONBLOCK) {
            return -EWOULDBLOCK;
        }

        poll_table_t pt;
        pt.callback = unix_sock_recv_cb;
        pt.ctx = self;
        pt.events = POLLIN;

        int mask = this->poll(POLLIN, &pt);

        if (!(mask & POLLIN)) {
            self->block(); 
        }

        pt.poll_list.lock();
        for (int i = 0; i < pt.poll_list.size(); i++) {
            auto q = pt.poll_list.get(i);
            q->lock();
            for (int j = 0; j < q->size(); j++) {
                if (q->get(j) == &pt) {
                    q->remove(j);
                    break;
                }
            }
            q->unlock();
        }
        pt.poll_list.unlock();
    }
}
#include <syscalls/sockets.h>
#include <syscalls/syscalls.h>
#include <dbits/poll.h>

void unix_sock_recv_cb(poll_table_t *pt) {
    if (!pt || !pt->ctx) return;
    task_t *task = (task_t *)pt->ctx;

    task->unblock(0);
}

long unix_socket_t::recv(void *buffer, size_t size, int flags) {
    task_t *self = task_scheduler::get_current_task();
    if (!self) return -EINVAL;
    if (size == 0) return 0;
    if (!buffer) return -EFAULT;

    while (true) {
        self->prepare_sleep();

        this->buffer.lock();
        if (this->buffer.data_length() > 0) {
            size_t ret = this->buffer.read((char *)buffer, size);
            this->buffer.unlock();
            self->cancel_sleep();
            return ret;
        }
        this->buffer.unlock();

        if (!this->peer || this->state == S_STATE_DISCONNECTED) {
            self->cancel_sleep();
            return 0;
        }

        if (flags & O_NONBLOCK) {
            self->cancel_sleep();
            return -EWOULDBLOCK;
        }

        poll_table_t pt;
        pt.callback = unix_sock_recv_cb;
        pt.ctx = self;
        pt.events = POLLIN;

        int mask = this->poll(POLLIN, &pt);

        int status = 0;
        if (!(mask & (POLLIN | POLLHUP | POLLERR))) {
            status = self->commit_sleep(IO, 0);
        } else {
            self->cancel_sleep();
        }

        pt.poll_list.lock();
        while (pt.poll_list.size() > 0) {
            auto q = pt.poll_list.get(0);
            pt.poll_list.remove_at(0);

            q->lock();
            for (int j = 0; j < q->size();) {
                if (q->get(j) == &pt) {
                    q->remove_at(j);
                    continue;
                }
                j++;
            }
            q->unlock();
        }
        pt.poll_list.unlock();

        if (status < 0) {
            this->buffer.lock();
            if (this->buffer.data_length() > 0) {
                size_t ret = this->buffer.read((char *)buffer, size);
                this->buffer.unlock();
                return ret;
            }
            this->buffer.unlock();
            return status;
        }
    }
}
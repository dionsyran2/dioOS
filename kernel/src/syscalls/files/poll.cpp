#include <syscalls/syscalls.h>
#include <sys/poll.h>
#include <drivers/timers/common.h>
#include <kerrno.h>

static void unregister_poll_table(poll_table_t *pt) {
    pt->poll_list.lock();
    while (pt->poll_list.size() > 0) {
        auto q = pt->poll_list.get(0);
        pt->poll_list.remove_at(0);

        q->lock();
        for (int j = 0; j < q->size();) {
            if (q->get(j) == pt) {
                q->remove_at(j);
                continue;
            }
            j++;
        }
        q->unlock();
    }
    pt->poll_list.unlock();
}

void sys_poll_cb(poll_table_t *pt) {
    if (!pt || !pt->ctx) return;
    task_t *task = (task_t *)pt->ctx;

    task->unblock(0);
}

int sys_poll(struct pollfd *fds, int nfds, int timeout) {
    task_t *self = task_scheduler::get_current_task();
    if (!self || !self->fd_table) return -EFAULT;

    if (nfds < 0) return -EINVAL;

    if (nfds == 0) {
        if (timeout == 0) return 0;

        self->prepare_sleep();
        uint64_t sleep_ms = (timeout > 0) ? (uint64_t)timeout : 0;
        int status = self->commit_sleep(IO, sleep_ms);
        if (status < 0 && status != -ETIMEDOUT) {
            return status; // -EINTR
        }
        return 0;
    }

    if (!fds) return -EFAULT;

    size_t array_size = sizeof(struct pollfd) * nfds;
    struct pollfd *kfds = (struct pollfd *)malloc(array_size);
    if (!kfds) return -ENOMEM;

    if (self->read_from_userspace(kfds, fds, array_size) < 0) {
        free(kfds);
        return -EFAULT;
    }

    poll_table_t pt;
    pt.callback = sys_poll_cb;
    pt.ctx = self;
    pt.events = 0;

    for (int i = 0; i < nfds; i++) {
        if (kfds[i].fd >= 0) {
            pt.events |= (kfds[i].events | POLLERR | POLLHUP);
        }
    }

    int ready_count = 0;
    int status = 0;
    uint64_t deadline = (timeout > 0) ? (time_since_boot + (uint64_t)timeout) : 0;

    while (true) {
        ready_count = 0;

        if (timeout != 0) {
            self->prepare_sleep();
        }

        for (int i = 0; i < nfds; i++) {
            kfds[i].revents = 0;

            if (kfds[i].fd < 0) continue;

            file_t *file = self->fd_table->get_file(kfds[i].fd);
            if (!file || !file->node) {
                kfds[i].revents = POLLNVAL;
                ready_count++;
                continue;
            }

            poll_table_t *current_pt = (timeout != 0) ? &pt : nullptr;
            int mask = file->node->poll(kfds[i].events, current_pt);

            if (mask < 0) {
                if (mask == -EOPNOTSUPP) {
                    mask = POLLIN | POLLOUT;
                } else {
                    kfds[i].revents = POLLERR;
                    ready_count++;
                    continue;
                }
            }

            kfds[i].revents = mask & (kfds[i].events | POLLERR | POLLHUP);
            if (kfds[i].revents != 0) {
                ready_count++;
            }
        }

        if (timeout == 0) {
            break;
        }

        if (ready_count > 0) {
            self->cancel_sleep();
            break;
        }

        if ((self->pending_signals & ~self->blocked_signals) != 0) {
            self->cancel_sleep();
            status = -EINTR;
            break;
        }

        uint64_t sleep_ms = 0;
        if (timeout > 0) {
            uint64_t now = time_since_boot;
            if (now >= deadline) {
                self->cancel_sleep();
                break;
            }
            sleep_ms = deadline - now;
        }

        status = self->commit_sleep(IO, sleep_ms);
        unregister_poll_table(&pt);

        if (status < 0) {
            if (status == -ETIMEDOUT) {
                status = 0;
                break;
            }
            break; // -EINTR
        }
    }

    unregister_poll_table(&pt);

    if (status < 0 && ready_count == 0) {
        free(kfds);
        return status;
    }

    if (self->write_to_userspace(fds, kfds, array_size) < 0) {
        free(kfds);
        return -EFAULT;
    }

    free(kfds);
    return ready_count;
}

REGISTER_SYSCALL(SYS_poll, sys_poll);
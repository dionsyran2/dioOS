#include <syscalls/syscalls.h>
#include <syscalls/epoll.h>
#include <drivers/timers/common.h>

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

void epoll_wait_cb(poll_table_t *pt) {
    if (!pt || !pt->ctx) return;

    epoll_data_t *data = (epoll_data_t *)pt->ctx;

    uint64_t rflags = spin_lock(&data->lock);
    for (int i = 0; i < data->wait_queue.size(); i++) {
        data->wait_queue.get(i)->unblock(0);
    }
    spin_unlock(&data->lock, rflags);
}

long epoll_wait(int epfd, struct epoll_event *events, int maxevents, int timeout) {
    task_t *self = task_scheduler::get_current_task();
    if (!self || !self->fd_table) return -EFAULT;

    if (maxevents <= 0) return -EINVAL;
    if (!events) return -EFAULT;

    file_t *epoll_file = self->fd_table->get_file(epfd);
    if (!epoll_file || !epoll_file->node || !epoll_file->node->fs_data) return -EBADF;
    if (epoll_file->node->operations != &epoll_file_operations) return -EINVAL;

    epoll_data_t *data = (epoll_data_t *)epoll_file->node->fs_data;

    struct epoll_event *kevents = new struct epoll_event[maxevents];
    if (!kevents) return -ENOMEM;

    int event_count = 0;
    int status = 0;

    poll_table_t pt;
    pt.callback = epoll_wait_cb;
    pt.ctx = data;
    pt.events = 0;

    uint64_t deadline = (timeout > 0) ? (time_since_boot + (uint64_t)timeout) : 0;

    while (true) {
        event_count = 0;

        if (timeout != 0) {
            self->prepare_sleep();
        }

        uint64_t rflags = spin_lock(&data->lock);

        if (timeout != 0) {
            bool registered_waiter = false;
            for (int i = 0; i < data->wait_queue.size(); i++) {
                if (data->wait_queue.get(i) == self) {
                    registered_waiter = true;
                    break;
                }
            }
            if (!registered_waiter) {
                data->wait_queue.add(self);
            }
        }

        int item_count = data->items.size();
        epoll_item_t **snapshot = (item_count > 0) ? new epoll_item_t *[item_count] : nullptr;
        uint32_t combined_events = 0;

        for (int i = 0; i < item_count; i++) {
            epoll_item_t *item = data->items.get(i);
            item->file->open();
            if (snapshot) snapshot[i] = item;
            combined_events |= (item->event.events | POLLERR | POLLHUP);
        }

        pt.events = combined_events;
        spin_unlock(&data->lock, rflags);

        // Register &pt on every watched fd so wakeups from any fd unblock epoll_wait
        for (int i = 0; i < item_count; i++) {
            epoll_item_t *item = snapshot ? snapshot[i] : nullptr;
            if (!item) continue;

            int revents = item->file->node->poll(
                item->event.events,
                (timeout != 0) ? &pt : nullptr
            );

            if (revents > 0 && event_count < maxevents) {
                revents &= (item->event.events | POLLERR | POLLHUP);
                if (revents != 0) {
                    kevents[event_count].events = revents;
                    kevents[event_count].data = item->event.data;
                    event_count++;
                }
            }

            item->file->close();
        }

        delete[] snapshot;

        if (timeout == 0) {
            break;
        }

        if (event_count > 0) {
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

    if (timeout != 0) {
        uint64_t rflags = spin_lock(&data->lock);
        for (int i = 0; i < data->wait_queue.size(); i++) {
            if (data->wait_queue.get(i) == self) {
                data->wait_queue.remove_at(i);
                break;
            }
        }
        spin_unlock(&data->lock, rflags);
    }

    unregister_poll_table(&pt);

    if (status < 0 && event_count == 0) {
        delete[] kevents;
        return status;
    }

    if (event_count > 0) {
        if (self->write_to_userspace(events, kevents, event_count * sizeof(struct epoll_event)) < 0) {
            delete[] kevents;
            return -EFAULT;
        }
    }

    delete[] kevents;
    return event_count;
}

REGISTER_SYSCALL(SYS_epoll_wait, epoll_wait);
REGISTER_SYSCALL(SYS_epoll_pwait, epoll_wait);
#include <syscalls/syscalls.h>
#include <syscalls/epoll.h>
#include <drivers/timers/common.h>

void epoll_wait_cb(poll_table_t *pt) {
    if (!pt || !pt->ctx) return;
    
    epoll_data_t *data = (epoll_data_t*)pt->ctx;
    
    // Wake up ALL tasks blocked in epoll_wait on this epoll instance
    uint64_t rflags = spin_lock(&data->lock);
    for (int i = 0; i < data->wait_queue.size(); i++) {
        data->wait_queue.get(i)->unblock();
    }
    spin_unlock(&data->lock, rflags);
}

long epoll_wait(int epfd, struct epoll_event *events, int maxevents, int timeout) {
    task_t *self = task_scheduler::get_current_task();
    
    if (maxevents <= 0) return -EINVAL;

    file_t *epoll_file = self->fd_table->get_file(epfd);
    if (!epoll_file || !epoll_file->node->fs_data) return -EBADF;
    if (epoll_file->node->operations != &epoll_file_operations) return -EINVAL;

    epoll_data_t *data = (epoll_data_t*)epoll_file->node->fs_data;

    // Allocate kernel buffer for resulting events
    struct epoll_event *kevents = new struct epoll_event[maxevents];
    int event_count = 0;

    poll_table_t pt;
    pt.callback = epoll_wait_cb;
    pt.ctx = data; 
    pt.events = 0;

    uint64_t deadline = 0;
    if (timeout > 0) deadline = time_since_boot + timeout;

    while (true) {
        event_count = 0;
        
        uint64_t rflags = spin_lock(&data->lock);
        
        // Register this task to be woken up if data arrives while we check
        bool registered_waiter = false;
        for (int i = 0; i < data->wait_queue.size(); i++) {
            if (data->wait_queue.get(i) == self) {
                registered_waiter = true;
                break;
            }
        }
        if (!registered_waiter) data->wait_queue.add(self);

        // Scan all registered items
        for (int i = 0; i < data->items.size(); i++) {
            epoll_item_t *item = data->items.get(i);
            
            // Query the underlying vnode. Pass the poll table only on the first pass.
            int revents = item->file->node->poll(item->event.events, (event_count == 0 && timeout != 0) ? &pt : nullptr);
            
            // Mask against requested events, plus always check for errors/hangups
            revents &= (item->event.events | POLLERR | POLLHUP);

            if (revents != 0) {
                kevents[event_count].events = revents;
                kevents[event_count].data = item->event.data; // Pass the userspace data pointer back
                event_count++;
                
                if (event_count >= maxevents) break;
            }
        }
        spin_unlock(&data->lock, rflags);

        if (event_count > 0 || timeout == 0) break;
        
        int time_left = timeout;
        if (timeout > 0) {
            uint64_t now = time_since_boot;
            if (now >= deadline) break;
            time_left = deadline - now;
        }

        // Sleep until a callback fires or the timeout expires
        self->block(time_left, nullptr);
    }

    // --- Cleanup ---
    // 1. Remove ourselves from the epoll wait queue
    uint64_t rflags = spin_lock(&data->lock);
    for (int i = 0; i < data->wait_queue.size(); i++) {
        if (data->wait_queue.get(i) == self) {
            data->wait_queue.remove(i);
            break;
        }
    }
    spin_unlock(&data->lock, rflags);

    // 2. Unregister the poll_table from all underlying vnodes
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

    // Copy results to userspace
    if (event_count > 0) {
        self->write_to_userspace(events, kevents, event_count * sizeof(struct epoll_event));
    }

    delete[] kevents;
    return event_count;
}

REGISTER_SYSCALL(SYS_epoll_wait, epoll_wait);
REGISTER_SYSCALL(SYS_epoll_pwait, epoll_wait); // Temporary, should be written to support sigmasks
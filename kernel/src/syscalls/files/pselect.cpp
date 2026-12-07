#include <syscalls/syscalls.h>
#include <drivers/timers/common.h>
#include <sys/select.h>
#include <sys/poll.h>
#include <kerrno.h>
#include <time.h>

void sys_poll_cb(poll_table_t *pt);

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

long sys_pselect6(int nfds, fd_set *readfds, fd_set *writefds, fd_set *exceptfds, const struct timespec *timeout, const void *sigmask_struct) {
    task_t *self = task_scheduler::get_current_task();
    if (!self || !self->fd_table) return -EFAULT;

    if (nfds < 0 || nfds > FD_SETSIZE) return -EINVAL;

    fd_set in_read, in_write, in_except;
    fd_set out_read, out_write, out_except;

    memset(&in_read, 0, sizeof(fd_set));
    memset(&in_write, 0, sizeof(fd_set));
    memset(&in_except, 0, sizeof(fd_set));
    memset(&out_read, 0, sizeof(fd_set));
    memset(&out_write, 0, sizeof(fd_set));
    memset(&out_except, 0, sizeof(fd_set));

    if (readfds && self->read_from_userspace(&in_read, readfds, sizeof(fd_set)) < 0) return -EFAULT;
    if (writefds && self->read_from_userspace(&in_write, writefds, sizeof(fd_set)) < 0) return -EFAULT;
    if (exceptfds && self->read_from_userspace(&in_except, exceptfds, sizeof(fd_set)) < 0) return -EFAULT;

    long timeout_ms = -1; // -1 means infinite block
    if (timeout) {
        struct timespec ts;
        if (self->read_from_userspace(&ts, (void *)timeout, sizeof(timespec)) < 0) return -EFAULT;
        if (ts.tv_sec < 0 || ts.tv_nsec < 0 || ts.tv_nsec >= 1000000000L) return -EINVAL;

        if (ts.tv_sec == 0 && ts.tv_nsec == 0) {
            timeout_ms = 0;
        } else {
            timeout_ms = (ts.tv_sec * 1000L) + ((ts.tv_nsec + 999999L) / 1000000L);
            if (timeout_ms == 0) timeout_ms = 1;
        }
    }

    uint64_t old_sigmask = self->blocked_signals;
    bool has_sigmask = false;
    if (sigmask_struct) {
        pselect6_sigmask mask_data;
        if (self->read_from_userspace(&mask_data, (void *)sigmask_struct, sizeof(pselect6_sigmask)) < 0) {
            return -EFAULT;
        }
        if (mask_data.ss) {
            uint64_t new_mask = 0;
            if (self->read_from_userspace(&new_mask, mask_data.ss, sizeof(uint64_t)) < 0) {
                return -EFAULT;
            }
            self->blocked_signals = new_mask;
            has_sigmask = true;
        }
    }

    poll_table_t pt;
    pt.callback = sys_poll_cb;
    pt.ctx = self;
    pt.events = 0;

    for (int i = 0; i < nfds; i++) {
        if (FD_ISSET(i, &in_read))   pt.events |= (POLLIN | POLLERR | POLLHUP);
        if (FD_ISSET(i, &in_write))  pt.events |= (POLLOUT | POLLERR | POLLHUP);
        if (FD_ISSET(i, &in_except)) pt.events |= (POLLPRI | POLLERR | POLLHUP);
    }

    int ready_count = 0;
    poll_table_t *current_pt = (timeout_ms != 0) ? &pt : nullptr;

    uint64_t deadline = 0;
    if (timeout_ms > 0) deadline = time_since_boot + (uint64_t)timeout_ms;

    long ret = 0;

    while (true) {
        ready_count = 0;

        if (timeout_ms != 0) {
            self->prepare_sleep();
        }

        memset(&out_read, 0, sizeof(fd_set));
        memset(&out_write, 0, sizeof(fd_set));
        memset(&out_except, 0, sizeof(fd_set));

        for (int i = 0; i < nfds; i++) {
            bool wants_read = FD_ISSET(i, &in_read);
            bool wants_write = FD_ISSET(i, &in_write);
            bool wants_except = FD_ISSET(i, &in_except);

            if (!wants_read && !wants_write && !wants_except) continue;

            file_t *file = self->fd_table->get_file(i);
            if (!file || !file->node) {
                if (timeout_ms != 0) self->cancel_sleep();
                ret = -EBADF;
                goto cleanup;
            }

            int events = 0;
            if (wants_read) events |= POLLIN;
            if (wants_write) events |= POLLOUT;
            if (wants_except) events |= POLLPRI;

            int revents = file->node->poll(events, current_pt);
            if (revents < 0) {
                if (revents == -EOPNOTSUPP) {
                    revents = POLLIN | POLLOUT;
                } else {
                    revents = POLLERR;
                }
            }

            if (wants_read && (revents & (POLLIN | POLLERR | POLLHUP))) {
                FD_SET(i, &out_read);
                ready_count++;
            }
            if (wants_write && (revents & (POLLOUT | POLLERR | POLLHUP))) {
                FD_SET(i, &out_write);
                ready_count++;
            }
            if (wants_except && (revents & (POLLPRI | POLLERR | POLLHUP))) {
                FD_SET(i, &out_except);
                ready_count++;
            }
        }

        if (timeout_ms == 0) {
            ret = ready_count;
            break;
        }

        if (ready_count > 0) {
            self->cancel_sleep();
            ret = ready_count;
            break;
        }

        uint64_t sleep_ms = 0;
        if (timeout_ms > 0) {
            uint64_t now = time_since_boot;
            if (now >= deadline) {
                self->cancel_sleep();
                ret = 0;
                break;
            }
            sleep_ms = deadline - now;
        }

        // Catch unmasked signals that arrived before commit_sleep() set BLOCKED
        if ((self->pending_signals & ~self->blocked_signals) != 0) {
            self->cancel_sleep();
            ret = -EINTR;
            break;
        }

        current_pt = nullptr;

        int status = self->commit_sleep(IO, sleep_ms);
        if (status < 0 && status != -ETIMEDOUT) {
            ret = status; // -EINTR
            break;
        }
    }

cleanup:
    unregister_poll_table(&pt);

    if (has_sigmask) {
        self->blocked_signals = old_sigmask;
    }

    if (ret >= 0) {
        if (readfds && self->write_to_userspace(readfds, &out_read, sizeof(fd_set)) < 0) return -EFAULT;
        if (writefds && self->write_to_userspace(writefds, &out_write, sizeof(fd_set)) < 0) return -EFAULT;
        if (exceptfds && self->write_to_userspace(exceptfds, &out_except, sizeof(fd_set)) < 0) return -EFAULT;
    }

    return ret;
}

REGISTER_SYSCALL(SYS_pselect6, sys_pselect6);
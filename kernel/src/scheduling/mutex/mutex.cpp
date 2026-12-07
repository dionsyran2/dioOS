#include <scheduling/mutex/mutex.h>
#include <task_scheduler/task_scheduler.h>
#include <kerrno.h>
#include <drivers/timers/common.h>

bool mutex_t::lock(uint64_t timeout_ms) {
    task_t *self = task_scheduler::get_current_task();
    if (!self) return false;

    uint64_t flags = spin_lock(&this->spinlock);

    // Fast path: mutex is free
    if (this->owner == nullptr) {
        this->owner = self;
        spin_unlock(&this->spinlock, flags);
        return true;
    }

    uint64_t deadline = (timeout_ms > 0) ? ((get_monotonic_counter() / 1000000) + timeout_ms) : 0;
    this->wait_queue.add(self);

    while (this->owner != self) {
        uint64_t remaining = 0;
        if (deadline > 0) {
            uint64_t now = time_since_boot;
            if (now >= deadline) {
                for (int i = 0; i < this->wait_queue.size(); i++) {
                    if (this->wait_queue.get(i) == self) {
                        this->wait_queue.remove_at(i);
                        break;
                    }
                }
                spin_unlock(&this->spinlock, flags);
                return false;
            }
            remaining = deadline - now;
        }

        self->prepare_sleep();
        spin_unlock(&this->spinlock, flags);

        int status = self->commit_sleep(MUTEX, remaining);

        flags = spin_lock(&this->spinlock);

        if (this->owner == self) {
            break;
        }

        if (status == -ETIMEDOUT) {
            for (int i = 0; i < this->wait_queue.size(); i++) {
                if (this->wait_queue.get(i) == self) {
                    this->wait_queue.remove_at(i);
                    break;
                }
            }
            spin_unlock(&this->spinlock, flags);
            return false;
        }
    }

    spin_unlock(&this->spinlock, flags);
    return true;
}

void mutex_t::unlock() {
    uint64_t flags = spin_lock(&this->spinlock);

    task_t *self = task_scheduler::get_current_task();
    if (this->owner != self) {
        spin_unlock(&this->spinlock, flags);
        return;
    }

    if (this->wait_queue.size() == 0) {
        this->owner = nullptr;
        spin_unlock(&this->spinlock, flags);
        return;
    }

    task_t *next_owner = this->wait_queue.get(0);
    this->wait_queue.remove_at(0);
    this->owner = next_owner;

    spin_unlock(&this->spinlock, flags);

    next_owner->unblock();
}
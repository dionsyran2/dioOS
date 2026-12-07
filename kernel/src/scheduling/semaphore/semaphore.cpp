#include <scheduling/semaphore/semaphore.h>
#include <task_scheduler/task_scheduler.h>
#include <drivers/timers/common.h>
#include <scheduling/apic/lapic.h>
#include <kerrno.h>

void semaphore_t::post() {
    uint64_t flags = spin_lock(&this->lock);

    // If there are threads waiting, perform a direct token handoff
    if (this->wait_queue.size() > 0) {
        task_t* next_task = this->wait_queue.get(0);
        this->wait_queue.remove_at(0);

        // DIRECT HANDOFF: We don't increment this->count because the token 
        // goes straight to the waking task. This prevents priority inversion and barging.
        spin_unlock(&this->lock, flags);

        next_task->unblock();
        return;
    }

    // No one is waiting; increment the raw token count
    this->count++;
    spin_unlock(&this->lock, flags);
}

bool semaphore_t::wait(uint64_t timeout_ms) {
    task_t *self = task_scheduler::get_current_task();

    if (self == nullptr) {
        uint64_t start_ms = time_since_boot;

        while (true) {
            uint64_t flags = spin_lock(&this->lock);
            if (this->count > 0) {
                this->count--;
                spin_unlock(&this->lock, flags);
                return true;
            }
            spin_unlock(&this->lock, flags);

            if (timeout_ms == 0) {
                return false;
            }

            if (timeout_ms != (uint64_t)-1 && (time_since_boot - start_ms) >= timeout_ms) {
                return false;
            }

            asm volatile("pause");
        }
    }

    uint64_t flags = spin_lock(&this->lock);

    if (this->count > 0) {
        this->count--;
        spin_unlock(&this->lock, flags);
        return true;
    }

    // Non-blocking try-wait
    if (timeout_ms == 0) {
        spin_unlock(&this->lock, flags);
        return false;
    }

    bool has_timeout = (timeout_ms != (uint64_t)-1);
    uint64_t deadline = has_timeout ? (time_since_boot + timeout_ms) : 0;

    this->wait_queue.add(self);

    while (true) {
        uint64_t remaining = 0;
        if (has_timeout) {
            uint64_t now = time_since_boot;
            if (now >= deadline) {
                for (int i = 0; i < this->wait_queue.size(); i++) {
                    if (this->wait_queue.get(i) == self) {
                        this->wait_queue.remove_at(i);
                        spin_unlock(&this->lock, flags);
                        return false;
                    }
                }
                spin_unlock(&this->lock, flags);
                return true;
            }
            remaining = deadline - now;
        }

        self->prepare_sleep();
        spin_unlock(&this->lock, flags);

        int status = self->commit_sleep(BLOCK, remaining);

        flags = spin_lock(&this->lock);

        int queue_idx = -1;
        for (int i = 0; i < this->wait_queue.size(); i++) {
            if (this->wait_queue.get(i) == self) {
                queue_idx = i;
                break;
            }
        }

        if (queue_idx == -1) {
            spin_unlock(&this->lock, flags);
            return true;
        }

        if (status == -ETIMEDOUT) {
            this->wait_queue.remove_at(queue_idx);
            spin_unlock(&this->lock, flags);
            return false;
        }
    }
}
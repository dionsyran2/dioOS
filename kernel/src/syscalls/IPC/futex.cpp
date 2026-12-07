#include <syscalls/syscalls.h>
#include <sys/futex.h>
#include <drivers/timers/common.h>
#include <structures/trees/avl_tree.h>
#include <structures/lists/linked_list.h>
#include <scheduling/spinlock/spinlock.h>
#include <kerrno.h>
#include <kstdio.h>

#ifndef FUTEX_WAIT_BITSET
#define FUTEX_WAIT_BITSET 9
#endif
#ifndef FUTEX_WAKE_BITSET
#define FUTEX_WAKE_BITSET 10
#endif
#ifndef FUTEX_CLOCK_REALTIME
#define FUTEX_CLOCK_REALTIME 256
#endif
#ifndef FUTEX_BITSET_MATCH_ANY
#define FUTEX_BITSET_MATCH_ANY 0xffffffffU
#endif

struct futex_waiter_t {
    task_t *task;
    uint32_t bitset;
};

struct futex_t {
    spinlock_t lock = 0;
    kstd::linked_list_t<futex_waiter_t> waiters;
};

spinlock_t futex_tree_lock = 0;
kstd::avl_tree_t<futex_t *> futex_tree;

futex_t *get_futex(uint64_t key, bool create) {
    uint64_t rflags = spin_lock(&futex_tree_lock);

    futex_t *ret = futex_tree.search(key);

    if (!ret && create) {
        ret = new futex_t();
        if (ret) {
            futex_tree.insert(key, ret);
        }
    }

    spin_unlock(&futex_tree_lock, rflags);
    return ret;
}

uint64_t get_futex_key(task_t *task, uint32_t *uaddr, int futex_op) {
    uint64_t mm_tag = (((uintptr_t)task->vmm >> 4) * 0x9E3779B97F4A7C15ULL) & 0x7FFFULL;
    uint64_t addr_bits = ((uintptr_t)uaddr >> 2) & 0x1FFFFFFFFFFFULL; // Full 47-bit user VA

    if (futex_op & FUTEX_PRIVATE_FLAG) {
        return (1ULL << 61) | (mm_tag << 45) | addr_bits;
    }

    uint64_t phys = task->vmm->_page_table_manager->getPhysicalAddress(uaddr);
    if (phys == 0) {
        uint32_t touch = 0;
        if (task->read_from_userspace(&touch, uaddr, sizeof(uint32_t)) < 0) {
            return 0;
        }
        phys = task->vmm->_page_table_manager->getPhysicalAddress(uaddr);
    }

    if (phys != 0) {
        return (phys & ~0xFFFULL) | ((uintptr_t)uaddr & 0xFFFULL);
    }

    return (1ULL << 60) | (mm_tag << 45) | addr_bits;
}

long futex_wait(uint32_t *uaddr, int futex_op, uint32_t val, const timespec *timeout, uint32_t bitset, bool is_bitset) {
    task_t *self = task_scheduler::get_current_task();
    if (!self) return -EINVAL;

    if (bitset == 0) return -EINVAL;
    if (!uaddr || ((uintptr_t)uaddr & (sizeof(uint32_t) - 1)) != 0) {
        return -EINVAL;
    }

    timespec time;
    bool has_timeout = false;

    if (timeout) {
        if (self->read_from_userspace(&time, timeout, sizeof(timespec)) < 0) {
            return -EFAULT;
        }
        if (time.tv_sec < 0 || time.tv_nsec < 0 || time.tv_nsec >= 1000000000L) {
            return -EINVAL;
        }
        has_timeout = true;
    }

    uint32_t current_val = 0;
    if (self->read_from_userspace(&current_val, uaddr, sizeof(uint32_t)) < 0) {
        return -EFAULT;
    }

    uint64_t key = get_futex_key(self, uaddr, futex_op);
    if (key == 0) return -EFAULT;

    futex_t *entry = get_futex(key, true);
    if (!entry) return -ENOMEM;

    bool already_timed_out = false;
    uint64_t ms_timeout = 0;

    if (has_timeout) {
        uint64_t target_ms = ((uint64_t)time.tv_sec * 1000ULL) + (((uint64_t)time.tv_nsec + 999999ULL) / 1000000ULL);
        if (is_bitset) {
            // FUTEX_WAIT_BITSET passes an absolute deadline
            uint64_t now_ms = time_since_boot;
            if ((futex_op & FUTEX_CLOCK_REALTIME) && target_ms > now_ms + 31536000000ULL) {
                ms_timeout = 100;
            } else if (target_ms <= now_ms) {
                already_timed_out = true;
            } else {
                ms_timeout = target_ms - now_ms;
            }
        } else {
            // FUTEX_WAIT passes a relative duration
            if (time.tv_sec == 0 && time.tv_nsec == 0) {
                already_timed_out = true;
            } else {
                ms_timeout = (target_ms == 0) ? 1 : target_ms;
            }
        }
    }

    self->prepare_sleep();

    uint64_t rflags = spin_lock(&entry->lock);

    if (self->read_from_userspace(&current_val, uaddr, sizeof(uint32_t)) < 0) {
        spin_unlock(&entry->lock, rflags);
        self->cancel_sleep();
        return -EFAULT;
    }

    if (current_val != val) {
        spin_unlock(&entry->lock, rflags);
        self->cancel_sleep();
        return -EAGAIN;
    }

    if (already_timed_out) {
        spin_unlock(&entry->lock, rflags);
        self->cancel_sleep();
        return -ETIMEDOUT;
    }

    entry->waiters.add({ self, bitset });
    spin_unlock(&entry->lock, rflags);

    int ret = self->commit_sleep(IO, ms_timeout);

    rflags = spin_lock(&entry->lock);
    for (int i = 0; i < entry->waiters.size(); i++) {
        if (entry->waiters.get(i).task == self) {
            entry->waiters.remove_at(i);
            break;
        }
    }
    spin_unlock(&entry->lock, rflags);

    return ret;
}

long futex_wake_address(uint64_t key, uint32_t val, uint32_t bitset) {
    if (bitset == 0) return -EINVAL;

    futex_t *entry = get_futex(key, false);
    if (!entry) return 0;

    uint64_t rflags = spin_lock(&entry->lock);

    uint32_t woken = 0;
    int i = 0;
    while (woken < val && i < entry->waiters.size()) {
        futex_waiter_t w = entry->waiters.get(i);
        if ((w.bitset & bitset) != 0) {
            entry->waiters.remove_at(i);
            w.task->unblock(0);
            woken++;
        } else {
            i++;
        }
    }

    spin_unlock(&entry->lock, rflags);

    return woken;
}

long futex_wake(uint32_t *uaddr, int futex_op, uint32_t val, uint32_t bitset) {
    task_t *self = task_scheduler::get_current_task();
    if (!self) return -EINVAL;

    if (bitset == 0) return -EINVAL;
    if (!uaddr || ((uintptr_t)uaddr & (sizeof(uint32_t) - 1)) != 0) {
        return -EINVAL;
    }

    uint64_t key = get_futex_key(self, uaddr, futex_op);
    if (key == 0) return -EFAULT;

    return futex_wake_address(key, val, bitset);
}

long futex(uint32_t *uaddr, int futex_op, uint32_t val, const timespec *timeout, uint32_t *uaddr2, uint32_t val3) {
    (void)uaddr2;

    int operation = futex_op & FUTEX_CMD_MASK;

    switch (operation) {
        case FUTEX_WAIT:
            return futex_wait(uaddr, futex_op, val, timeout, FUTEX_BITSET_MATCH_ANY, false);
        case FUTEX_WAIT_BITSET:
            return futex_wait(uaddr, futex_op, val, timeout, val3, true);
        case FUTEX_WAKE:
            return futex_wake(uaddr, futex_op, val, FUTEX_BITSET_MATCH_ANY);
        case FUTEX_WAKE_BITSET:
            return futex_wake(uaddr, futex_op, val, val3);
        default:
            serialf("[FUTEX] OP (%d) NOT SUPPORTED\n", operation);
            return -ENOSYS;
    }
}

REGISTER_SYSCALL(SYS_futex, futex);
#include <syscalls/syscalls.h>
#include <sys/futex.h>
#include <drivers/timers/common.h>
#include <structures/trees/avl_tree.h>
#include <structures/lists/linked_list.h>
#include <scheduling/spinlock/spinlock.h>

struct futex_t {
    spinlock_t lock;
    kstd::linked_list_t<task_t*> waiters;
};

// Global lock to protect the futex map from concurrent tree modifications
spinlock_t futex_tree_lock;
kstd::avl_tree_t<futex_t*> futex_tree;

futex_t *get_futex(uint64_t key, bool create) {
    uint64_t rflags = spin_lock(&futex_tree_lock);
    
    futex_t *ret = futex_tree.search(key);

    if (!ret && create) {
        ret = new futex_t();
        futex_tree.insert(key, ret);
    }

    spin_unlock(&futex_tree_lock, rflags);
    return ret;
}

uint64_t get_futex_key(task_t *task, uint32_t *uaddr, int futex_op) {
    // If it's a private futex, the virtual address + PID is uniquely identifying and immune to swap/demand-paging physical address changes.
    if (futex_op & FUTEX_PRIVATE_FLAG) {
        uint64_t key = (uint64_t)task->pid;
        key <<= 32;
        key |= ((uint64_t)uaddr & 0xFFFFFFFF);
        return key;
    }
    
    // For shared futexes, attempt physical address translation
    uint64_t phys = task->vmm->_page_table_manager->getPhysicalAddress(uaddr);
    if (phys == 0) {
        // Force a page fault to map it if it's lazily allocated
        volatile uint32_t touch = *uaddr;
        (void)touch;
        phys = task->vmm->_page_table_manager->getPhysicalAddress(uaddr);
    }
    return phys;
}

long futex_wait(uint32_t *uaddr, int futex_op, uint32_t val, const timespec *timeout) {
    task_t *self = task_scheduler::get_current_task();
    
    timespec time;
    bool has_timeout = false;
    
    if (timeout) {
        if (!self->read_from_userspace(&time, timeout, sizeof(timespec))) {
            return -EFAULT;
        }
        has_timeout = true;
    }

    // Force read to map the page before grabbing locks
    uint32_t current_val;
    if (!self->read_from_userspace(&current_val, uaddr, sizeof(uint32_t))) {
        return -EFAULT;
    }

    uint64_t key = get_futex_key(self, uaddr, futex_op);
    if (key == 0) return -EFAULT;

    futex_t *entry = get_futex(key, true);
    
    uint64_t rflags = spin_lock(&entry->lock);

    // Verify value under lock
    if (!self->read_from_userspace(&current_val, uaddr, sizeof(uint32_t))) {
        spin_unlock(&entry->lock, rflags);
        return -EFAULT;
    }

    if (current_val != val) {
        spin_unlock(&entry->lock, rflags);
        return -EAGAIN;
    }

    entry->waiters.add(self);
    self->current_state = INTERRUPTABLE;

    spin_unlock(&entry->lock, rflags);

    int ret = 0;
    if (has_timeout) {
        uint64_t ms_timeout = (time.tv_sec * 1000) + (time.tv_nsec / 1000000);
        self->block(ms_timeout, nullptr);
    } else {
        self->block(); 
    }

    if (self->block_status != 0) {
        ret = -EINTR;
    }

    rflags = spin_lock(&entry->lock);
    for (int i = 0; i < entry->waiters.size(); i++) {
        if (entry->waiters.get(i) == self) {
            entry->waiters.remove(i);
            break;
        }
    }
    spin_unlock(&entry->lock, rflags);
    
    return ret;
}

long futex_wake_address(uint64_t key, uint32_t val) {
    futex_t *entry = get_futex(key, false);
    if (!entry) return 0;

    uint64_t rflags = spin_lock(&entry->lock);

    int woken = 0;
    while (woken < val && entry->waiters.size() > 0) {
        task_t *waiter = entry->waiters.get(0);
        entry->waiters.remove(0);
        
        waiter->unblock();
        woken++;
    }

    spin_unlock(&entry->lock, rflags);

    return woken; 
}

long futex_wake(uint32_t *uaddr, int futex_op, uint32_t val) {
    task_t *self = task_scheduler::get_current_task();
    
    uint64_t key = get_futex_key(self, uaddr, futex_op);
    if (key == 0) return -EFAULT;

    return futex_wake_address(key, val);
}

long futex(uint32_t *uaddr, int futex_op, uint32_t val, const timespec *timeout, uint32_t *uaddr2, uint32_t val3) {
    int operation = futex_op & FUTEX_CMD_MASK;

    switch (operation) {
        case FUTEX_WAIT:
            return futex_wait(uaddr, futex_op, val, timeout);
        case FUTEX_WAKE:
            return futex_wake(uaddr, futex_op, val);
        default:
            serialf("[FUTEX] OP (%d) NOT SUPPORTED\n", operation);
            return -EOPNOTSUPP;
    }
}

REGISTER_SYSCALL(SYS_futex, futex);
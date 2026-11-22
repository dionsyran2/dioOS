#include <syscalls/syscalls.h>
#include <sys/futex.h>
#include <drivers/timers/common.h>
#include <structures/trees/avl_tree.h>
#include <scheduling/spinlock/spinlock.h>

struct futex_t{
    spinlock2_t lock;
    kstd::avl_tree_t<task_t*> waiters;
};

kstd::avl_tree_t<futex_t*> futex_tree;

futex_t *get_futex(uint64_t key, bool create){
    futex_t *ret = futex_tree.search(key);

    if (!ret && create){
        ret = new futex_t();

        futex_tree.insert(key, ret);
    }

    return ret;
}

long futex_wait(uint32_t *uaddr, int futex_op, uint32_t val, const timespec *timeout){
    task_t *self = task_scheduler::get_current_task();
    uint64_t key = self->vmm->_page_table_manager->getPhysicalAddress(uaddr);

    // Get/Create the entry (Locked globally)
    futex_t *entry = get_futex(key, true);

    // Lock the specific futex entry
    entry->lock.lock();

    // Check the value
    uint32_t current_val;
    if (!self->read_from_userspace(&current_val, uaddr, sizeof(uint32_t))) {
        entry->lock.unlock();
        return -EFAULT;
    }

    if (current_val != val) {
        entry->lock.unlock();
        return -EAGAIN;
    }

    entry->waiters.insert(self->pid, self);

    asm ("cli");

    entry->lock.unlock();

    int ret = 0;

    // Block
    if (timeout){
        timespec time;
        if (!self->read_from_userspace(&time, timeout, sizeof(timespec))){
            entry->lock.lock();

            
            entry->lock.unlock();
            return -EFAULT;
        }

        uint64_t start_time = GetTicks();
        uint64_t ms_timeout = (time.tv_sec * 1000) + (time.tv_nsec / 1000000);
        
        self->block(ms_timeout, nullptr);
    } else {
        task_scheduler::swap_tasks();
    }

    if (self->block_status != 0){
        ret = -EINTR;
    }

    entry->waiters.remove(self->pid);
    
    return ret;
}

int futex_wake_avl_cb(task_t *entry, void *ctx) {
    int *woken = (int *)ctx;
    if (*woken == 0) return -1; // Will break recursion

    entry->unblock();
    (*woken)--;

    return AVL_REC_CONT; // Continue the recursion
}

long futex_wake_address(uint64_t key, uint32_t val) {
    // Get the futex entry
    futex_t *entry = get_futex(key, false);

    if (!entry) return 0;

    entry->lock.lock();

    int woken = val; // Since we can only pass one ctx
                     // Instead of counting up to val which
                     // the handler doesn't know, we count
                     // down to zero
    
    entry->waiters.inorder(futex_wake_avl_cb, &woken);

    entry->lock.unlock();

    return val - woken; // calculate the amount of threads woken
}

long futex_wake(uint32_t *uaddr, int futex_op, uint32_t val){
    task_t *self = task_scheduler::get_current_task();

    // Get the physical address (the key)
    uint64_t key = self->vmm->_page_table_manager->getPhysicalAddress(uaddr);

    return futex_wake_address(key, val);
}

long futex(uint32_t *uaddr, int futex_op, uint32_t val, const timespec *timeout, uint32_t *uaddr2, uint32_t val3){
    uint32_t val2 = (uint32_t)((uint64_t)timeout);

    int operation = futex_op & FUTEX_CMD_MASK;

    switch (operation){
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
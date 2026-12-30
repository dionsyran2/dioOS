#include <task_scheduler/task_scheduler.h>
#include <paging/PageFrameAllocator.h>
#include <interrupts/interrupts.h>
#include <memory.h>
#include <memory/heap.h>
#include <math.h>
#include <cstr.h>
#include <local.h>
#include <drivers/timers/common.h>
#include <drivers/serial/serial.h>
#include <structures/trees/avl_tree.h>
#include <kerrno.h>
#include <vfs/vnode.h>
#include <task_scheduler/cpu.h>

namespace task_scheduler {
    extern kstd::linked_list_t<task_t *> task_search_list;
    extern kstd::linked_list_t<task_t *> pending_cleanup;
    extern task_t *cleanup_task;
    
    extern kstd::linked_list_t<task_t *> blocked_task_list;
    extern void __run_task(task_t *task);
}

uint64_t get_futex_key(task_t *task, uint32_t *uaddr, int futex_op);
long futex_wake_address(uint64_t key, uint32_t val, uint32_t bitset);
#define FUTEX_WAKE		1
#define FUTEX_PRIVATE_FLAG	128

// Initializes the fpu state buffer
void _init_task_fpu(task_t* task) {
    uint64_t required_pages = DIV_ROUND_UP(g_fpu_storage_size, PAGE_SIZE);
    task->saved_fpu_state = GlobalAllocator.RequestPages(required_pages);
    task->vmm_saved_fpu_state = GlobalAllocator.RequestPages(required_pages);
    task->_scheduler_saved_fpu_state = GlobalAllocator.RequestPages(required_pages);

    memset(task->saved_fpu_state, 0, g_fpu_storage_size);
    memset(task->vmm_saved_fpu_state, 0, g_fpu_storage_size);
    memset(task->_scheduler_saved_fpu_state, 0, g_fpu_storage_size);

    //  Set the Legacy Control Word (FCW) at offset 0
    //  Default value: 0x037F (Round to nearest, Mask all exceptions)
    uint16_t* fcw = (uint16_t*)task->saved_fpu_state;
    *fcw = 0x037F;

    // Set the MXCSR (SSE Control/Status) at offset 24 (0x18)
    uint32_t* mxcsr = (uint32_t*)((uint8_t*)task->saved_fpu_state + 24);
    *mxcsr = 0x1F80;


    fcw = (uint16_t*)task->vmm_saved_fpu_state;
    *fcw = 0x037F;

    mxcsr = (uint32_t*)((uint8_t*)task->vmm_saved_fpu_state + 24);
    *mxcsr = 0x1F80;

    fcw = (uint16_t*)task->_scheduler_saved_fpu_state;
    *fcw = 0x037F;

    mxcsr = (uint32_t*)((uint8_t*)task->_scheduler_saved_fpu_state + 24);
    *mxcsr = 0x1F80;
}

/* Task stuff */
task_t::task_t(function entry, pid_t pid, tid_t tgid, bool is_userspace){
    this->task_entry_point = entry;
    this->pid = pid;
    this->pgid = pid;
    this->tgid = tgid;
    this->is_userspace = is_userspace;

    this->kernel_stack = ((uint64_t)GlobalAllocator.RequestPages(KERNEL_STACK_PAGES)) + (KERNEL_STACK_PAGES * PAGE_SIZE);

    if (is_userspace){
        /* Other Stacks Here!!!! */
        vmm = new mm_struct_t();
        this->syscall_stack = ((uint64_t)GlobalAllocator.RequestPages(KERNEL_STACK_PAGES)) + (KERNEL_STACK_PAGES * PAGE_SIZE);
        
        int errno = 0;
        this->userspace_stack = (uint64_t)vmm->mmap(0x7FFFFFFF000 - DEFAULT_STACK_SIZE, DEFAULT_STACK_SIZE, VM_WRITE, nullptr, 0, errno) + DEFAULT_STACK_SIZE;

        this->fd_table = new fd_table_t();
        this->fd_table->open();
        this->fd_table->cwd = vfs::resolve_path_dentry("/");
    }

    _init_task_fpu(this);

    this->current_state = NOT_STARTED;

    this->priority = SCHED_MLFQ_DEF_LEVEL;
    this->quantum = SCHED_MLFQ_QUANTUMS[SCHED_MLFQ_DEF_LEVEL];

}

task_t::~task_t() {

}

/* Task Exit. Needs rewriting */
void task_t::exit(int exit_code) {
    if (this->clear_child_tid != nullptr) {
        int zero = 0;
        if (this->write_to_userspace(this->clear_child_tid, &zero, sizeof(int)) == 0) {
            uint64_t shared_key = get_futex_key(this, (uint32_t *)this->clear_child_tid, FUTEX_WAKE);
            if (shared_key != 0) {
                futex_wake_address(shared_key, 1, 0xffffffff);
            }

            uint64_t priv_key = get_futex_key(this, (uint32_t *)this->clear_child_tid, FUTEX_WAKE | FUTEX_PRIVATE_FLAG);
            if (priv_key != 0 && priv_key != shared_key) {
                futex_wake_address(priv_key, 1, 0xffffffff);
            }
        }
        this->clear_child_tid = nullptr;
    }

    disable_interrupts();
    this->exit_code = exit_code;
    this->ready_to_reap = false;
    this->current_state = ZOMBIE;

    task_scheduler::pending_cleanup.lock();
    task_scheduler::pending_cleanup.add(this);
    task_scheduler::pending_cleanup.unlock();

    task_scheduler::cleanup_task->unblock();

    enable_interrupts();
    if (task_scheduler::get_current_task() == this) {
        task_scheduler::yield(NONE);
    }
}

/* @brief It reads from userspace */
int task_t::read_from_userspace(void *kbuffer, const void *uaddress, size_t size){
    if (!this->vmm) return -EFAULT;
    if (size == 0) return 0;

    uintptr_t start = (uintptr_t)uaddress;
    uintptr_t end = start + size;

    uint64_t current_cr3 = 0;
    uint64_t task_cr3 = this->vmm->get_root_page_table();
    asm volatile ("mov %%cr3, %0" : "=r" (current_cr3));
    if (current_cr3 != task_cr3) {
        asm volatile ("mov %0, %%cr3" :: "r" (task_cr3));
    }

    uintptr_t curr_page = ALIGN_DOWN(start, PAGE_SIZE);
    while (curr_page < end) {
        uint64_t phys = this->vmm->resolve_physical_address(curr_page);
        
        if (phys == 0) {
            bool success = this->vmm->handle_page_fault(curr_page, 0x0, true);
            if (!success) {
                if (current_cr3 != task_cr3) asm volatile ("mov %0, %%cr3" :: "r" (current_cr3));
                return -EFAULT;
            }
        }
        curr_page += PAGE_SIZE;
    }

    memcpy(kbuffer, uaddress, size);

    if (current_cr3 != task_cr3){
        asm volatile ("mov %0, %%cr3" :: "r" (current_cr3));
    }

    return 0;
}

/* @brief It writes to userspace*/
int task_t::write_to_userspace(void *uaddress, const void *kbuffer, size_t size){
    if (!this->vmm) return -EFAULT;
    if (size == 0) return 0;

    uint64_t start = (uint64_t)uaddress;
    uint64_t end = start + size;

    uint64_t current_cr3 = 0;
    uint64_t task_cr3 = this->vmm->get_root_page_table();
    asm volatile ("mov %%cr3, %0" : "=r" (current_cr3));
    if (current_cr3 != task_cr3) {
        asm volatile ("mov %0, %%cr3" :: "r" (task_cr3));
    }

    uint64_t curr_page = ALIGN_DOWN(start, PAGE_SIZE);
    while (curr_page < end) {
        __m_area_t *vma = this->vmm->find_vma(curr_page);
        if (!vma || !(vma->flags & VM_WRITE)) {
            if (current_cr3 != task_cr3) asm volatile ("mov %0, %%cr3" :: "r" (current_cr3));
            return -EFAULT; // Standard POSIX response for a bad/RO pointer
        }

        uint64_t phys = this->vmm->resolve_physical_address(curr_page);
        bool hw_writable = this->vmm->_page_table_manager->GetFlag((void*)curr_page, PT_Flag::Write);

        // If it's not mapped (Demand Paging) OR mapped but Read-Only (CoW)
        if (phys == 0 || !hw_writable) {
            
            bool success = this->vmm->handle_page_fault(curr_page, 0x2, false); 
            
            if (!success) {
                if (current_cr3 != task_cr3) asm volatile ("mov %0, %%cr3" :: "r" (current_cr3));
                return -EFAULT;
            }
        }
        curr_page += PAGE_SIZE;
    }

    // Now that all pages are guaranteed to be mapped AND writable in hardware, safe to copy!
    memcpy(uaddress, kbuffer, size);

    if (current_cr3 != task_cr3){
        asm volatile ("mov %0, %%cr3" :: "r" (current_cr3));
    }

    return 0;
}

/* @brief It reads a null-terminated string from userspace */
char *task_t::read_string(const char *uaddress){
    if (!this->vmm) return nullptr;

    uint64_t current_cr3 = 0;
    uint64_t task_cr3 = this->vmm->get_root_page_table();
    asm volatile ("mov %%cr3, %0" : "=r" (current_cr3));
    if (current_cr3 != task_cr3) {
        asm volatile ("mov %0, %%cr3" :: "r" (task_cr3));
    }

    size_t length = 0;
    bool found_null = false;
    const char *p = uaddress;

    while (length < 1024) {
        uintptr_t page = ALIGN_DOWN((uintptr_t)p, PAGE_SIZE);
        uint64_t phys = this->vmm->resolve_physical_address(page);
        
        if (phys == 0) {
            bool success = this->vmm->handle_page_fault(page, 0x0, true);
            if (!success) {
                if (current_cr3 != task_cr3) asm volatile ("mov %0, %%cr3" :: "r" (current_cr3));
                return nullptr;
            }
        }

        if (*p == '\0') {
            found_null = true;
            break;
        }

        p++;
        length++;
    }

    if (!found_null) {
        if (current_cr3 != task_cr3) asm volatile ("mov %0, %%cr3" :: "r" (current_cr3));
        return nullptr;
    }

    char *buffer = (char *)malloc(length + 1);
    if (!buffer) {
        if (current_cr3 != task_cr3) asm volatile ("mov %0, %%cr3" :: "r" (current_cr3));
        return nullptr;
    }

    memcpy(buffer, uaddress, length);
    buffer[length] = '\0';

    if (current_cr3 != task_cr3){
        asm volatile ("mov %0, %%cr3" :: "r" (current_cr3));
    }

    return buffer;
}

/* Blocking */
void task_t::prepare_sleep() {
    this->block_lock.lock(); // Acquire the blocking lock
    this->wakeup_pending = false;
    this->block_lock.unlock();
}

void task_t::cancel_sleep() {
    this->block_lock.lock(); // Acquire the blocking lock
    this->wakeup_pending = false;
    this->block_lock.unlock();
}

int task_t::commit_sleep(__sched_yield_reason reason, uint64_t timeout) {
    disable_interrupts();
    this->block_lock.lock();

    if (this->wakeup_pending) {
        this->wakeup_pending = false;
        this->block_lock.unlock();
        enable_interrupts();
        return this->block_result;
    }

    // Reset any flags
    this->block_deadline = 0;
    this->block_result = 0; // Reset to success. If a timeout / signal occurs, it changes this

    this->current_state = BLOCKED;

    // Add this to the blocked task list
    task_scheduler::blocked_task_list.lock();
    task_scheduler::blocked_task_list.add(this);
    task_scheduler::blocked_task_list.unlock();

    if (timeout > 0) {
        timer_register_sleeper(this, timeout);
    }

    this->block_lock.unlock();

    while (this != task_scheduler::get_current_task() &&
           __atomic_load_n(&this->on_cpu, __ATOMIC_ACQUIRE)) {
        asm volatile("pause" ::: "memory");
    }

    task_scheduler::yield(reason); // It will enable interrupts

    /* Anything after this comment, is run after the task is unblocked */
    return this->block_result;
}

void task_t::unblock(int result) {
    this->block_lock.lock();

    // Task hasn't reached commit_sleep() yet: flag the wakeup so commit_sleep() aborts
    if (this->current_state != BLOCKED) {
        this->wakeup_pending = true;
        this->block_result = result;
        this->block_lock.unlock();
        return;
    }

    if (this->in_sleep_queue) {
        timer_cancel_sleeper(this);
    }

    task_scheduler::blocked_task_list.lock();
    task_scheduler::blocked_task_list.remove(this);
    task_scheduler::blocked_task_list.unlock();

    this->block_result = result;
    this->current_state = PAUSED;

    task_scheduler::mark_as_ready(this);

    this->block_lock.unlock();
}

/* Signal stuff */
bool task_t::check_pending_signals() {
    uint64_t deliverable = this->pending_signals & (~this->blocked_signals);
    if (!deliverable) return false;

    int signum = __builtin_ffsll(deliverable) -1;

    this->pending_signals &= ~(1UL << signum);

    this->deliver_signal(signum);
    return true;
}

void task_t::deliver_signal(int signum) {
    sigaction action = this->signal_actions[signum];
    
    // If the signum is sigchld, and sa_nocldwait is set, delete the task
    if (signum == SIGCHLD && (action.sa_flags & SA_NOCLDWAIT)) {
        task_scheduler::task_search_list.lock();
        for (int i = 0; i < task_scheduler::task_search_list.size();) {
            task_t *task = task_scheduler::task_search_list.get(i);

            if (this->pid == task->ppid && task->current_state == ZOMBIE &&
                !__atomic_load_n(&task->on_cpu, __ATOMIC_ACQUIRE)) {
                task_scheduler::task_search_list.remove_at(i);
                delete task;
                continue;
            }
            i++;
        }
        task_scheduler::task_search_list.unlock();
    }

    if (action.sa_handler == SIG_IGN) return;
    if (action.sa_handler == SIG_DFL) {
        if (signum == SIGCHLD || signum == SIGURG) return; // DFLT IGNORE

        // Add termination/core-dump/stop/continue
        this->exit(-signum); // Does not return
    }
    // Calculate a new rsp
    uint64_t user_rsp = this->registers.rsp - 128; // start beyond the red zone
    uint64_t rsi = this->registers.rsi;

    if (action.sa_flags & SA_SIGINFO){
        task_t *sender = task_scheduler::search_by_pid(this->signal_source[signum]);
        int uid = -1;

        if (sender) {
            uid = sender->euid;
        }


        siginfo_t siginfo = {
            .si_signo = signum,
        };

        if (signum == SIGCHLD) {
            /* Handle it */
        } else {
            siginfo._sifields._kill = {
                ._pid = this->signal_source[signum],
                ._uid = uid
            };
        }

        user_rsp -= sizeof(siginfo_t);
        rsi = user_rsp;

        this->write_to_userspace((void*)user_rsp, &siginfo, sizeof(siginfo_t));
    }
    
    user_rsp -= sizeof(__registers_t);
    user_rsp &= ~0xFUL;

    // Push the old register state
    this->write_to_userspace((void*)user_rsp, &this->registers, sizeof(__registers_t));

    // Push the sa_restorer address
    if (action.sa_restorer) {
        user_rsp -= sizeof(uint64_t);
        this->write_to_userspace((void*)user_rsp, &action.sa_restorer, sizeof(uint64_t));
    }

    this->registers.rdi = signum;
    this->registers.rsi = rsi;
    this->registers.rsp = user_rsp;
    this->registers.rip = (uint64_t)action.sa_handler;
}


void task_t::restore_signal(){
    uint64_t saved_state = this->registers.rsp;
    __registers_t regs;

    this->read_from_userspace(&regs, (void*)saved_state, sizeof(__registers_t));

    this->registers = regs;

    this->is_executing_syscall = false;
    
    task_scheduler::__run_task(this);
}

void task_t::signal(int signum) {
    if (signum <= 0 || signum >= NSIG) return;

    __atomic_fetch_or(&this->pending_signals, (1ULL << signum), __ATOMIC_SEQ_CST);

    if ((this->blocked_signals & (1ULL << signum)) == 0) {
        this->last_signal = signum;
        if ((this->signal_actions[signum].sa_handler != SIG_DFL && this->signal_actions[signum].sa_handler != SIG_IGN) ||
            (signum == SIGCHLD && this->waiting_on_child)) {
            this->unblock(-EINTR);
        }
    }
}

void task_t::signal(int signum, pid_t source) {
    if (this->pending_signals & (1UL << signum)) return; // already pending

    this->signal_source[signum] = source;
    signal(signum);
}
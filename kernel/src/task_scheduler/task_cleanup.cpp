#include <task_scheduler/task_scheduler.h>
#include <paging/PageFrameAllocator.h>
#include <dbits/signals.h>
#include <kstdio.h>

#include <drivers/timers/common.h>
namespace task_scheduler {
    extern kstd::linked_list_t<task_t *> pending_cleanup;
    extern kstd::linked_list_t<task_t *> task_search_list;
    
    void task_cleaner() {
        task_t *self = task_scheduler::get_current_task();
        const uint64_t fpu_pages = DIV_ROUND_UP(g_fpu_storage_size, PAGE_SIZE);
        const uint64_t stack_bytes = KERNEL_STACK_PAGES * PAGE_SIZE;

        while (true) {
            self->prepare_sleep();

            pending_cleanup.lock();
            if (pending_cleanup.size() == 0) {
                pending_cleanup.unlock();
                self->commit_sleep(BLOCK);
                continue;
            }

            task_t *victim = pending_cleanup.get(0);
            pending_cleanup.remove(0);
            pending_cleanup.unlock();

            self->cancel_sleep();

            uint64_t rflags = spin_lock(&victim->cleanup_lock);

            if (victim->vmm) victim->vmm->close();
            if (victim->fd_table) victim->fd_table->close();

            GlobalAllocator.FreePages(victim->saved_fpu_state, fpu_pages);
            GlobalAllocator.FreePages(victim->vmm_saved_fpu_state, fpu_pages);
            GlobalAllocator.FreePages(victim->_scheduler_saved_fpu_state, fpu_pages);

            task_scheduler::task_search_list.lock();

            task_t *parent = nullptr;
            int victim_index = -1;

            for (int i = 0; i < task_scheduler::task_search_list.size(); i++) {
                task_t *t = task_scheduler::task_search_list.get(i);

                if (t == victim) {
                    victim_index = i;
                } else if (t->ppid == victim->pid) {
                    t->ppid = 1;
                }

                if (victim->ppid > 0 && t->pid == victim->ppid) {
                    parent = t;
                }
            }

            if (parent) {
                parent->signal(SIGCHLD, victim->pid);
            }

            bool is_user = victim->is_userspace;
            if (!is_user && victim_index != -1) {
                task_scheduler::task_search_list.remove(victim_index);
            }

            task_scheduler::task_search_list.unlock();

            GlobalAllocator.FreePages((void *)(victim->kernel_stack - stack_bytes), KERNEL_STACK_PAGES);

            if (is_user) {
                GlobalAllocator.FreePages((void *)(victim->syscall_stack - stack_bytes), KERNEL_STACK_PAGES);
                spin_unlock(&victim->cleanup_lock, rflags);
            } else {
                delete victim;
                set_cpu_flags(rflags);
            }
        }
    }
}
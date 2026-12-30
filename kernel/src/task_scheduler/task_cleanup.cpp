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
            pending_cleanup.remove_at(0);
            pending_cleanup.unlock();

            self->cancel_sleep();

            while (__atomic_load_n(&victim->on_cpu, __ATOMIC_ACQUIRE)) {
                asm volatile("pause" ::: "memory");
            }

            if (victim->vmm) {
                victim->vmm->close();
                victim->vmm = nullptr;
            }
            if (victim->fd_table) {
                victim->fd_table->close();
                victim->fd_table = nullptr;
            }

            GlobalAllocator.FreePages(victim->saved_fpu_state, fpu_pages);
            GlobalAllocator.FreePages(victim->vmm_saved_fpu_state, fpu_pages);
            GlobalAllocator.FreePages(victim->_scheduler_saved_fpu_state, fpu_pages);

            // Only userspace thread-group leaders (pid == tgid) remain as wait4() zombies;
            // kernel tasks and CLONE_THREAD sub-threads are reaped immediately.
            bool keep_zombie = victim->is_userspace && (victim->pid == victim->tgid) && (victim->ppid > 0);
            bool reparented_to_init = false;

            task_scheduler::task_search_list.lock();

            task_t *parent = nullptr;
            task_t *init_task = nullptr;
            int victim_index = -1;

            for (int i = 0; i < task_scheduler::task_search_list.size(); i++) {
                task_t *t = task_scheduler::task_search_list.get(i);

                if (t == victim) {
                    victim_index = i;
                } else if (keep_zombie && t->ppid == victim->pid) {
                    t->ppid = 1;
                    reparented_to_init = true;
                }

                if (t->pid == 1) {
                    init_task = t;
                }

                if (keep_zombie && victim->ppid > 0 && t->pid == victim->ppid) {
                    parent = t;
                }
            }

            if (parent) {
                parent->signal(SIGCHLD, victim->pid);
            }
            if (reparented_to_init && init_task && init_task != parent) {
                init_task->signal(SIGCHLD, 1);
            }

            if (keep_zombie) {
                __atomic_store_n(&victim->ready_to_reap, true, __ATOMIC_RELEASE);
            } else if (victim_index != -1) {
                task_scheduler::task_search_list.remove_at(victim_index);
            }

            if (parent) {
                parent->signal(SIGCHLD, victim->pid);
            }
            if (reparented_to_init && init_task && init_task != parent) {
                init_task->signal(SIGCHLD, 1);
            }

            task_scheduler::task_search_list.unlock();

            GlobalAllocator.FreePages((void *)(victim->kernel_stack - stack_bytes), KERNEL_STACK_PAGES);
            if (victim->is_userspace) {
                GlobalAllocator.FreePages((void *)(victim->syscall_stack - stack_bytes), KERNEL_STACK_PAGES);
            }

            if (!keep_zombie) {
                delete victim;
            }
        }
    }
}
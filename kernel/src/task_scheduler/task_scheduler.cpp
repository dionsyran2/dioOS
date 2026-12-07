#include <task_scheduler/task_scheduler.h>
#include <paging/PageFrameAllocator.h>
#include <interrupts/interrupts.h>
#include <memory.h>
#include <memory/heap.h>
#include <math.h>
#include <cstr.h>
#include <local.h>
#include <drivers/timers/common.h>
#include <drivers/timers/tsc/tsc.h>
#include <panic.h>
#include <structures/trees/avl_tree.h>
#include <structures/lists/linked_list.h>
#include <task_scheduler/cpu.h>
extern "C" [[noreturn]] void _execute_task(__registers_t *); // Defined in task_scheduler.asm

namespace task_scheduler {
    kstd::linked_list_t<task_t *> task_search_list; // Stores all active tasks (So we can search for them)
    kstd::linked_list_t<task_t *> blocked_task_list; // Stores all of the blocked tasks (So we can search & unblock them)
    kstd::linked_list_t<task_t *> pending_cleanup; // Stores any task that has exited and should be cleaned
    kstd::linked_list_t<cpu_task_queue_t *> cpu_task_queues[SCHED_MLFQ_LEVELS]; // Stores all of the cpu queues

    task_t *cleanup_task = nullptr; // An instance to the cleanup task (task_cleanup.cpp)
    pid_t current_pid = 1000; // The current pid counter.

    /* @brief It adds a task to the scheduler queues */
    void mark_as_ready(task_t *task) {
        if (!task) {
            panic("Scheduler fault: mark_as_ready(nullptr)!");
        }

        int prio = task->priority;
        if (prio < 0 || prio >= SCHED_MLFQ_LEVELS) {
            kprintf("[SCHED] Invalid priority %d on task %p (pid=%d, state=%d, name=%s)\n",
                    prio, task, task->pid, task->current_state, task->name);
            prio = SCHED_MLFQ_DEF_LEVEL;
            task->priority = prio;
        }

        sched_cpu_t *local_core = get_current_cpu();
        cpu_task_queue_t *queue = nullptr;

        cpu_task_queues[prio].lock();

        if (local_core && local_core->current_task == local_core->idle_task) {
            queue = local_core->scheduler_queue[prio];
        } else {
            for (int i = 0; i < cpu_task_queues[prio].size(); i++) {
                cpu_task_queue_t *q = cpu_task_queues[prio].get(i);
                if (!queue || q->entry_count < queue->entry_count) {
                    queue = q;
                }
            }
        }

        cpu_task_queues[prio].unlock();

        if (!queue) {
            panic("Scheduler fault: mark_as_ready() found no queues!");
        }

        queue->push(task);
    }

    task_t *search_by_pid(pid_t pid){
        task_search_list.lock(); // Acquire the list lock

        for (int i = 0; i < task_search_list.size(); i++) {
            task_t *t = task_search_list.get(i);
            
            if (t->pid != pid) continue;

            task_search_list.unlock();
            return t;
        }

        task_search_list.unlock();
        return nullptr;
    }

    task_t *create_process(const char *name, function entry, bool userspace, bool init) {
        pid_t pid = init ? 1 : __atomic_fetch_add(&current_pid, 1, __ATOMIC_SEQ_CST);
        task_t *r = new task_t(entry, pid, pid, userspace);

        strncpy(r->name, name, sizeof(r->name));

        task_search_list.lock();
        task_search_list.add(r);
        task_search_list.unlock();

        return r;
    }

    void __update_task_priority(__sched_yield_reason reason);
    void yield(__sched_yield_reason reason) {
        __update_task_priority(reason);

        // Call scheduler_tick with the regs. Its the only way i could think
        // of preserving the state of the task (In the way the scheduler
        // is currently written).
        asm ("sti; int %0" :: "i" (SCHEDULER_SWAP_TASKS_VECTOR));
    }

    void __prepare_task_registers(task_t *task) {
        if (task->registers.rip == 0) {
            task->registers.rip = (uint64_t)task->task_entry_point;
        }

        if (task->registers.rsp == 0) {
            task->registers.rsp = task->is_userspace ? task->userspace_stack : task->kernel_stack;
        }

        if (!task->registers.rflags) {
            task->registers.rflags = 0x202; // IF set
        }

        if (task->is_userspace) {
            task->registers.CS = (0x18 | 0x3);
            task->registers.SS = (0x20 | 0x3);
        } else {
            task->registers.CS = 0x08;
            task->registers.SS = 0x10;
        }

        task->registers.cr3 = task->vmm ? task->vmm->get_root_page_table() : global_ptm_cr3;
        task->start_time = time_since_boot;
    }

    [[noreturn]] void __run_task(task_t *task) {
        cpu_local_data *local = get_cpu_local_data();
        sched_cpu_t *core = get_current_cpu();

        if (!task->is_executing_syscall) {
            task->check_pending_signals();
        }

        bool has_run = (task->current_state != NOT_STARTED);
        task->current_state = RUNNING;
        set_current_task(task);
        set_tss_rsp0(task->kernel_stack);

        if (!has_run) {
            __prepare_task_registers(task);
        }

        write_msr(IA32_FS_BASE, task->fs_pointer);
        local->current_task_syscall_stack = task->syscall_stack;

        // Idle task never uses FPU/SSE registers
        if (!core || task != core->idle_task) {
            restore_fpu_state(task->_scheduler_saved_fpu_state);
        }

        task->quantum_start = TSC::get_uptime_ns() / 1000;
        __atomic_store_n(&task->on_cpu, true, __ATOMIC_SEQ_CST);
        _execute_task(&task->registers);
    }

    void __save_task(__registers_t *regs, task_t *task) {
        sched_cpu_t *core = get_current_cpu();

        /* Save the current fpu state */
        if (!core || task != core->idle_task) {
            save_fpu_state(task->_scheduler_saved_fpu_state);
        }

        /* Save the register state */
        memcpy(&task->registers, regs, sizeof(__registers_t));

        /* Update the task's state (If not blocked) */
        if (task->current_state == RUNNING) {
            task->current_state = PAUSED;
        }

        /* Refill its quantum */
        task->quantum = SCHED_MLFQ_QUANTUMS[task->priority];
    }

    task_t *__steal_tasks(){
        sched_cpu_t *core = get_current_cpu();

        /* Start from the highest priority (0) */
        for (int level = 0; level < SCHED_MLFQ_LEVELS; level++) {
            cpu_task_queue_t *victim_queue = nullptr;

            /* Acquire the lock for that level of the cpu queue lists */
            cpu_task_queues[level].lock(); 

            /* Loop through all of the queues in the list */
            for (int c = 0; c < cpu_task_queues[level].size(); c++) {
                /* Get the queue */
                cpu_task_queue_t *q = cpu_task_queues[level].get(c);

                /* If its the queue of this cpu, skip it... */
                if (q == core->scheduler_queue[level]) continue; 

                /* Consider it if the victim has more than 1 task */
                if (q->entry_count > 1) {
                    if (!victim_queue || q->entry_count > victim_queue->entry_count) {
                        victim_queue = q;
                    }
                }
            }

            /* Unlock the queue lists */
            cpu_task_queues[level].unlock(); 

            /* If we found a valid victim at this priority level, steal and execute! */
            if (victim_queue) {
                /* Steal from the victim */
                task_t *stolen = core->scheduler_queue[level]->steal(victim_queue);

                /* If we successfully stole, return the first task (returned by steal) */
                if (stolen) return stolen;
            }
        }
        
        /* No valid victims found */
        return nullptr;
    }

    task_t *__search_cpu_queues() {
        sched_cpu_t *core = get_current_cpu();

        /* Search the local queues */
        for (int i = 0; i < SCHED_MLFQ_LEVELS; i++) {
            task_t *r = core->scheduler_queue[i]->pop();
            if (r) return r;
        }

        // No tasks found
        return nullptr;
    }
    
    task_t *__find_runnable_task(){
        sched_cpu_t *core = get_current_cpu();

        /* Search the local queues for available tasks */
        task_t *r = __search_cpu_queues();
        if (r) return r;

        /* If there are no tasks in our queues, try to steal some */
        r = __steal_tasks();

        /* If for some reason the task is invalid, retry */
        if (r && r->current_state == ZOMBIE) return __find_runnable_task();

        /* If we did successfully steal a task, return it */
        if (r) return r;

        /* No tasks were found, return the idle one */
        return core->idle_task;
    }

    [[noreturn]] void __execute_next_task(__registers_t* regs){
        /* Disable interrupts to avoid any issues */
        disable_interrupts();

        /* Get the local data */
        sched_cpu_t *core = get_current_cpu();
        task_t *current = get_current_task();
        
        if (current) {
            /* Track whether it should be pushed back on the queue */
            /* Edit: Do not push the idle task... thats gonna make everything really slow */
            bool should_push = (current != core->idle_task) && (current->current_state == RUNNING);

            /* Save the state of the current task */
            __save_task(regs, current);

            __atomic_store_n(&current->on_cpu, false, __ATOMIC_RELEASE);

            /* Push it back on the queue */
            if (should_push){
                core->scheduler_queue[current->priority]->push(current);
            }
        }
        
        /* Find the next task */
        task_t *next = __find_runnable_task();

        /* Run the next task */
        __run_task(next);
    }

    void __update_task_priority(__sched_yield_reason reason) {
        sched_cpu_t *core = get_current_cpu();
        task_t *current_task = get_current_task();

        if (!current_task || (core && current_task == core->idle_task)) return;

        /* Adjust priority according to the reason */
        if (reason == QUANTUM) {
            /* Decrease priority - Clamp to last valid level (SCHED_MLFQ_LEVELS - 1)*/
            current_task->priority = min(current_task->priority + 1, SCHED_MLFQ_LEVELS - 1);
        } else if (reason == IO) {
            /* Increase priority - Clamp to min valid level (0) */
            current_task->priority = max(current_task->priority - 1, 0);
        }
    }

    void __account_cpu_times(sched_cpu_t* core, task_t* task) {
        /* Calculate the actual time passed */
        uint64_t actual_quantum = (TSC::get_uptime_ns() / 1000) - task->quantum_start;

        /* If its the idle task, add it to its count */
        if (task == core->idle_task) {
            core->idle_time += actual_quantum;
            return;
        }

        /* Increase the corresponding counters (userspace/kernel)*/
        if (task->is_userspace) {
            core->time_in_userspace += actual_quantum;
        } else {
            core->time_in_kernel += actual_quantum;
        }
        
        /* Increase the overall execution time */
        task->execution_time += actual_quantum;
    }

    
    /* @brief This is called by 2 places. Every millisecond by the timer interrupt and via an INT from yield() */
    void scheduler_tick(__registers_t* regs, bool change_task){
        sched_cpu_t *core = get_current_cpu();
        task_t *current = get_current_task();

        // If the cpu has not been set up yet or scheduling is disabled return...
        // we don't want to cause a fault
        if (!core || core->disable_scheduling) return;

        // Increment time since boost
        core->time_since_boost++;

        // Check if it passed the quantum
        if (core->time_since_boost >= SCHED_MLFQ_BOOST_QUANTUM) {
            // If yes, reset it
            core->time_since_boost -= SCHED_MLFQ_BOOST_QUANTUM;

            // Boost the tasks to avoid starvation
            __mlfq_boost_tasks();
        }

        // If we are running a task, decrease its quantum
        if (current){
            current->quantum--;

            /* Update the time counters */
            __account_cpu_times(core, current);

            /* If we have run out of quantum and this is not called by yield *
             * Then update the priority */
            if (current->quantum == 0 && !change_task) {
                __update_task_priority(QUANTUM);
            }
        }

        // Check if we should force a task swap
        if (!current || current->quantum == 0 || change_task){
            /* Because we have optimisations turned off and the way this code compiles               *
             * it should be safe to swap to out scheduler task to avoid other cpus trying to         *
             * execute the current_task (In case a core steals it before we execute the next one)    *
             * So before we save it we should swap. Since the methods never return it should be fine */
            __asm__ __volatile__ (
                "mov %1, %%rdi\n\t"
                "mov %0, %%rsp\n\t"
                "jmp *%2\n\t"
                :
                : "r" (core->scheduler_stack), "r" (regs), "r" (__execute_next_task)
                : "rdi", "memory"
            );

            
            __builtin_unreachable();
        }
    }
}
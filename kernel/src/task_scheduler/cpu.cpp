#include <task_scheduler/cpu.h>
#include <task_scheduler/task_scheduler.h>
#include <paging/PageFrameAllocator.h>
#include <drivers/timers/common.h>
#include <local.h>

// The idle method
void idle(){
    while (1) {
        asm ("sti; hlt"); // Just halt to reduce cpu power
    }
}

namespace task_scheduler{
    extern kstd::linked_list_t<cpu_task_queue_t *> cpu_task_queues[SCHED_MLFQ_LEVELS];
    extern task_t *cleanup_task;

    void task_cleaner();

    sched_cpu_t *get_current_cpu() {
        cpu_local_data *local = get_cpu_local_data();
        if (!local) return nullptr;
        return local->sched_info;
    }

    // Initialize the scheduler for the local core
    spinlock2_t initialization_lock = { };
    void initialize_core(){
        initialization_lock.lock();
        // Get a reference to the local core data
        cpu_local_data *local = get_cpu_local_data();

        // Create the scheduler structure
        sched_cpu_t *core = new sched_cpu_t();

        // Initialize the queues
        for (int i = 0; i < SCHED_MLFQ_LEVELS; i++) {
            // Allocate the queue
            core->scheduler_queue[i] = new cpu_task_queue_t(TASK_QUEUE_SIZE);

            // Add it to the queue table
            cpu_task_queues[i].lock();
            cpu_task_queues[i].add(core->scheduler_queue[i]);
            cpu_task_queues[i].unlock();
        }

        // Allocate a scheduler stack (Used while swapping tasks)
        core->scheduler_stack = ((uint64_t)GlobalAllocator.RequestPage()) + PAGE_SIZE;

        core->idle_task = create_process("sched_idle", idle, false);

        if (cleanup_task == nullptr) {
            cleanup_task = create_process("sched_cleanup_thread", task_cleaner, false, false);
            mark_as_ready(cleanup_task);
        }

        core->disable_scheduling = true;

        local->sched_info = core;

        initialization_lock.unlock();
    }

    task_t *get_current_task(){
        sched_cpu_t *core = get_current_cpu();
        if (!core) return nullptr;

        return core->current_task;
    }

    void set_current_task(task_t *task) {
        sched_cpu_t *core = get_current_cpu();
        if (!core) return;
        
        core->current_task = task;
    }

    void __mlfq_boost_tasks() {
        sched_cpu_t *core = get_current_cpu();

        // Boost the task's priorities to avoid starvation
        // (Move each task to the next higher one)

        for (int i = SCHED_MLFQ_LEVELS - 1; i > 0; i--) {
            task_t *t = core->scheduler_queue[i]->pop();

            while (t) {
                // Update its priority
                t->priority -= 1;

                // Push to the higher priority queue
                core->scheduler_queue[i - 1]->push(t);

                // Get the next task
                t = core->scheduler_queue[i]->pop();
            }
        }
    } 
}
#pragma once
#include <stdint.h>

#define SCHED_MLFQ_LEVELS       5                           /* Amount of queues */
#define SCHED_MLFQ_DEF_LEVEL    0                           /* Default queue (At the birth of a task)*/
inline static const uint64_t SCHED_MLFQ_QUANTUMS[SCHED_MLFQ_LEVELS] = { 1, 2, 4, 8, 16 };

struct cpu_task_queue_t;
struct task_t;

class sched_cpu_t {
    public:
    cpu_task_queue_t *scheduler_queue[SCHED_MLFQ_LEVELS];

    task_t* current_task;
    task_t* idle_task;

    bool disable_scheduling;
    
    uint64_t scheduler_stack;

    uint64_t idle_time;
    uint64_t time_in_userspace;
    uint64_t time_in_kernel;

    uint64_t time_since_boost;
};

namespace task_scheduler {
    sched_cpu_t *get_current_cpu();

    void initialize_core();
    void set_current_task(task_t *task);
    task_t *get_current_task();



    void __mlfq_boost_tasks();
}
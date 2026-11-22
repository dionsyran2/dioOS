#include <syscalls/syscalls.h>

int gettid(){
    task_t *self = task_scheduler::get_current_task();

    return self->pid;
}

REGISTER_SYSCALL(SYS_gettid, gettid);
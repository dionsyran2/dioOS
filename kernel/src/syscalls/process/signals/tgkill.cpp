#include <syscalls/syscalls.h>

long tgkill(pid_t tgid, pid_t pid, int sig) {
    task_t *self = task_scheduler::get_current_task();

    // (tid (pid) is unique. If it is not part of the tgid then the task its trying to signal does not exist)
    task_t *task = task_scheduler::search_by_pid(pid);
    if (task->tgid != tgid) return -ESRCH;

    task->signal(sig, self->pid);

    return 0;
}

REGISTER_SYSCALL(SYS_tgkill, tgkill);
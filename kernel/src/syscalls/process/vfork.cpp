#include <syscalls/syscalls.h>

long sys_vfork() {
    task_t *self = task_scheduler::get_current_task();
    if (!self) return -EINVAL;

    task_t *child = task_scheduler::clone(CLONE_VM | CLONE_FS, 0, self->syscall_registers);
    if (!child) return -ENOMEM;

    int r = child->pid;

    task_scheduler::mark_as_ready(child);

    while (true) {
        self->prepare_sleep();

        if (child->current_state == ZOMBIE) {
            self->cancel_sleep();
            break;
        }

        self->waiting_on_child = true;
        int status = self->commit_sleep(IO, 0);
        self->waiting_on_child = false;
        
        if (status == -EINTR && self->last_signal != SIGCHLD) {
            return -EINTR;
        }
    }

    return r;
}

REGISTER_SYSCALL(SYS_vfork, sys_vfork);
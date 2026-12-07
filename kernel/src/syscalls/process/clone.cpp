#include <syscalls/syscalls.h>

#include <syscalls/syscalls.h>

long sys_clone(unsigned long flags, void *child_stack, int *ptid, int *ctid, unsigned long newtls) {
    task_t *self = task_scheduler::get_current_task();
    if (!self) return -EINVAL;

    task_t *child = task_scheduler::clone(flags, (uint64_t)child_stack, self->syscall_registers);
    if (!child) return -ENOMEM;

    if (flags & CLONE_THREAD) {
        child->tgid = self->tgid;
        child->ppid = self->ppid;
    }

    if (flags & CLONE_CHILD_SETTID) {
        if (ctid != nullptr) {
            child->write_to_userspace(ctid, &child->pid, sizeof(int));
        }
    }

    if (flags & CLONE_CHILD_CLEARTID) {
        child->clear_child_tid = ctid;
    }

    if (flags & CLONE_PARENT_SETTID) {
        if (ptid != nullptr) {
            self->write_to_userspace(ptid, &child->pid, sizeof(int));
        }
    }

    if (flags & CLONE_SETTLS) {
        child->fs_pointer = newtls;
    }

    int r = child->pid;

    task_scheduler::mark_as_ready(child);

    if (flags & CLONE_VFORK) {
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
    }

    return r;
}
REGISTER_SYSCALL(SYS_clone, sys_clone);
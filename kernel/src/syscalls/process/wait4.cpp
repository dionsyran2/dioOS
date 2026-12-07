#include <syscalls/syscalls.h>
#include <dbits/signals.h>
#include <drivers/timers/common.h>
#include <structures/lists/linked_list.h>
#include <kerrno.h>

#define WNOHANG         1       /* Don't block waiting.  */
#define WUNTRACED       2       /* Report status of stopped children.  */
#define SA_RESTART      0x10000000

namespace task_scheduler {
    extern kstd::linked_list_t<task_t *> task_search_list;
    extern task_t *cleanup_task;
}

struct wait4_ctx {
    bool found_any_child;
    bool found_zombie;
    int pid;
    task_t *child;
};

static void scan_children(task_t *self, int pid, wait4_ctx &ctx) {
    ctx.found_any_child = false;
    ctx.found_zombie = false;
    ctx.child = nullptr;
    ctx.pid = pid;

    task_scheduler::task_search_list.lock();
    for (int i = 0; i < task_scheduler::task_search_list.size(); i++) {
        task_t *task = task_scheduler::task_search_list.get(i);
        if (!task || task == self) continue;
        if (task->pid != task->tgid) continue;
        if (task->ppid != self->pid) continue;

        bool match = false;
        if (pid == -1) {
            match = true;
        } else if (pid > 0) {
            match = (task->pid == pid);
        } else if (pid == 0) {
            match = (task->pgid == self->pgid);
        } else if (pid < -1) {
            match = (task->pgid == -pid);
        }

        if (!match) continue;
        ctx.found_any_child = true;

        if (task->current_state == ZOMBIE && 
            __atomic_load_n(&task->ready_to_reap, __ATOMIC_ACQUIRE)) {
            ctx.found_zombie = true;
            ctx.pid = task->pid;
            ctx.child = task;
            break;
        }
    }
    task_scheduler::task_search_list.unlock();
}

static bool was_interrupted_by_non_restartable_signal(task_t *self) {
    int sig = self->last_signal;
    if (sig == 0 || sig == SIGCHLD) return false;

    if (sig > 0 && sig < 64) {
        auto &act = self->signal_actions[sig];
        if (act.sa_handler == SIG_IGN || act.sa_handler == SIG_DFL) return false;
        if (act.sa_flags & SA_RESTART) return false;
    }

    return true;
}

long sys_wait4(int pid, int *wstatus, int options, struct rusage *rusage) {
    (void)rusage;

    task_t *self = task_scheduler::get_current_task();
    if (!self) return -EINVAL;

    wait4_ctx ctx = {
        .found_any_child = false,
        .found_zombie = false,
        .pid = pid,
        .child = nullptr
    };

    while (true) {
        self->waiting_on_child = true;
        self->prepare_sleep();

        scan_children(self, pid, ctx);

        if (!ctx.found_any_child) {
            self->waiting_on_child = false;
            self->cancel_sleep();
            return -ECHILD;
        }

        if (ctx.found_zombie) {
            self->waiting_on_child = false;
            self->cancel_sleep();

            if (wstatus) {
                int status = (ctx.child->exit_code & 0xFF) << 8;
                if (self->write_to_userspace(wstatus, &status, sizeof(int)) < 0) {
                    return -EFAULT;
                }
            }

            bool removed = false;
            task_scheduler::task_search_list.lock();
            for (int i = 0; i < task_scheduler::task_search_list.size(); i++) {
                if (task_scheduler::task_search_list.get(i) == ctx.child) {
                    task_scheduler::task_search_list.remove_at(i);
                    removed = true;
                    break;
                }
            }
            task_scheduler::task_search_list.unlock();

            if (!removed) {
                continue;
            }

            delete ctx.child;
            return ctx.pid;
        }

        if (options & WNOHANG) {
            self->waiting_on_child = false;
            self->cancel_sleep();
            return 0;
        }

        int status = self->commit_sleep(IO, 0);
        self->waiting_on_child = false;

        if (status == -EINTR && was_interrupted_by_non_restartable_signal(self)) {
            scan_children(self, pid, ctx);
            if (ctx.found_zombie) continue;
            return -EINTR;
        }
    }
}

REGISTER_SYSCALL(SYS_wait4, sys_wait4);
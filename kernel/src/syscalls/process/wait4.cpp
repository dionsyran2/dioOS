#include <syscalls/syscalls.h>
#include <dbits/signals.h>
#include <drivers/timers/common.h>

#define WNOHANG         1       /* Don't block waiting.  */
#define WUNTRACED       2       /* Report status of stopped children.  */
#define SA_RESTART      0x10000000

namespace task_scheduler {
    extern kstd::avl_tree_t<task_t *> task_search_tree;
    extern task_t *cleanup_task;
}

struct wait4_ctx {
    bool found_any_child;
    bool found_zombie;
    int pid;
    task_t *child;
};

int wait4_avl_cb(task_t *task, void *c) {
    task_t *self = task_scheduler::get_current_task();
    wait4_ctx *ctx = (wait4_ctx*)c;
    int pid = ctx->pid;

    if (self == task) return AVL_REC_CONT;

    if (task->ppid != self->pid) return AVL_REC_CONT;

    bool match = false;
    if (pid == -1)
        match = true;
    else if (pid > 0)
        match = (task->pid == pid);
    else if (pid == 0)
        match = (task->pgid == self->pgid);
    else if (pid < -1)
        match = (task->pgid == -pid);

    if (!match) return AVL_REC_CONT;
    ctx->found_any_child = true;

    if (task->current_state == ZOMBIE) {
        ctx->found_zombie = true;
        ctx->pid = task->pid;
        ctx->child = task;
        return 0; // Stop traversal
    }

    return AVL_REC_CONT;
}

static bool was_interrupted_by_non_restartable_signal(task_t *self) {
    if (self->block_status != -EINTR) return false;

    int sig = self->block_intr_info;
    // Never fail wait4 due to SIGCHLD or a wakeup with no signal number recorded
    if (sig == 0 || sig == SIGCHLD) return false;

    // If the signal has a custom handler with SA_RESTART, keep waiting
    // (Adjust field names to match your task_t signal handler table)
    if (sig > 0 && sig < 64) {
        auto &act = self->signal_actions[sig];
        if (act.sa_handler == SIG_IGN || act.sa_handler == SIG_DFL) return false;
        if (act.sa_flags & SA_RESTART) return false;
    }

    return true;
}

long sys_wait4(int pid, int *wstatus, int options, struct rusage *rusage) {
    task_t *self = task_scheduler::get_current_task();

    wait4_ctx ctx = {
        .found_any_child = false,
        .found_zombie = false,
        .pid = pid,
        .child = nullptr
    };

    while (true) {
        ctx.found_any_child = false;
        ctx.found_zombie = false;
        ctx.child = nullptr;
        ctx.pid = pid;

        // Set INTERRUPTABLE before scanning so a child exiting concurrently
        // transitions us back to RUNNING and isn't missed before block()
        self->current_state = INTERRUPTABLE;
        task_scheduler::task_search_tree.inorder(wait4_avl_cb, &ctx);

        if (!ctx.found_any_child) {
            self->current_state = RUNNING;
            return -ECHILD;
        }

        if (ctx.found_zombie) {
            self->current_state = RUNNING;
            break;
        }

        if (options & WNOHANG) {
            self->current_state = RUNNING;
            return 0;
        }

        self->block_status = 0;
        self->block_intr_info = 0;

        if (self->current_state == INTERRUPTABLE) {
            self->block();
        }
        self->current_state = RUNNING;

        if (was_interrupted_by_non_restartable_signal(self)) {
            // Do one final check in case a child became a zombie concurrently
            ctx.found_zombie = false;
            ctx.child = nullptr;
            ctx.pid = pid;
            task_scheduler::task_search_tree.inorder(wait4_avl_cb, &ctx);
            if (ctx.found_zombie) break;

            return -EINTR;
        }
    }

    if (ctx.child) {
        if (wstatus) {
            // Normal exit: (code & 0xFF) << 8.
            // If your task_t tracks exit_signal when killed by a signal, OR it into bits 0..6:
            // int status = (ctx.child->exit_signal & 0x7F) ? (ctx.child->exit_signal & 0x7F) : ((ctx.child->exit_code & 0xFF) << 8);
            int status = (ctx.child->exit_code & 0xFF) << 8;
            if (self->write_to_userspace(wstatus, &status, sizeof(int)) < 0) {
                return -EFAULT;
            }
        }

        uint64_t rflags = spin_lock(&ctx.child->cleanup_lock);
        task_scheduler::task_search_tree.remove(ctx.child->pid);
        delete ctx.child;
        set_cpu_flags(rflags);
    }

    return ctx.pid;
}

REGISTER_SYSCALL(SYS_wait4, sys_wait4);
#include <task_scheduler/task_scheduler.h>
#include <paging/PageFrameAllocator.h>
#include <interrupts/interrupts.h>
#include <memory.h>
#include <memory/heap.h>
#include <math.h>
#include <cstr.h>
#include <local.h>
#include <drivers/timers/common.h>
#include <drivers/serial/serial.h>
#include <structures/trees/avl_tree.h>
#include <kerrno.h>
#include <vfs/vnode.h>
#include <task_scheduler/cpu.h>

namespace task_scheduler {
    extern kstd::linked_list_t<task_t *> task_search_list;
    extern kstd::linked_list_t<task_t *> pending_cleanup;
    extern task_t *cleanup_task;
    task_t *clone(uint64_t flags, uint64_t rsp, __registers_t *registers){
        task_t *parent = task_scheduler::get_current_task();
        
        task_t *child = create_process(parent->name, (function)registers->rip, true, false);
        child->ppid = parent->pid;
        child->sid = parent->sid;
        child->pgid = parent->pgid;

        child->sid = parent->sid;
        child->rgid = parent->rgid;
        child->ruid = parent->ruid;
        child->egid = parent->egid;
        child->euid = parent->euid;
        child->sgid = parent->sgid;
        child->suid = parent->suid;

        child->controlling_tty = parent->controlling_tty;
        
        memcpy(child->saved_fpu_state, parent->saved_fpu_state, g_fpu_storage_size);

        child->fd_table->close();
        if (flags & CLONE_FILES) {
            child->fd_table = parent->fd_table;
            parent->fd_table->open();
        } else {
            child->fd_table = parent->fd_table->clone();
        }

        child->vmm->close();

        if (flags & CLONE_VM) {
            child->vmm = parent->vmm;
            child->vmm->open();
        } else {
            child->vmm = parent->vmm->fork();
        }

        memcpy(&child->supplementary_groups, parent->supplementary_groups, sizeof(parent->supplementary_groups));
        child->num_supplementary_groups = parent->num_supplementary_groups;
        
        memcpy(&child->registers, registers, sizeof(__registers_t));
        child->registers.rax = 0;
        child->fs_pointer = parent->fs_pointer;

        if (rsp != 0) {
            child->registers.rsp = rsp;
        }

        return child;
    }
}



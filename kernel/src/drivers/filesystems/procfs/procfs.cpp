#include <drivers/filesystems/procfs/procfs.h>
#include <task_scheduler/task_scheduler.h>
#include <kerrno.h>
#include <cstr.h>
#include <local.h>
#include <paging/PageFrameAllocator.h>
#include <drivers/timers/common.h>

namespace task_scheduler {
    extern kstd::linked_list_t<task_t *> task_search_list;
}

inline void* pack_procfs_data(uint16_t type, int16_t fd, int32_t pid) {
    uint64_t data = 0;
    data |= ((uint64_t)type & 0xFFFF) << 48;
    data |= ((uint64_t)fd   & 0xFFFF) << 32;
    data |= ((uint64_t)pid  & 0xFFFFFFFF);
    return (void*)(uintptr_t)data;
}

inline uint16_t procfs_get_type(void* data) {
    return (uint16_t)(((uintptr_t)data >> 48) & 0xFFFF);
}

inline int16_t procfs_get_fd(void* data) {
    return (int16_t)(((uintptr_t)data >> 32) & 0xFFFF);
}

inline int32_t procfs_get_pid(void* data) {
    return (int32_t)((uintptr_t)data & 0xFFFFFFFF);
}

namespace procfs {
    struct procfs_static_file_t {
        const char *name;
        uint16_t type;
        int inode_num;
    };

    procfs_static_file_t proc_root_files[] = {
        {"stat", PROCFS_STAT, 2},
        {"meminfo", PROCFS_MEMINFO, 3}
    };

    procfs_static_file_t proc_pid_files[] = {
        {"cmdline", PROCFS_PID_CMDLINE, 0},
        {"stat",    PROCFS_PID_STAT, 0},
        {"fd",      PROCFS_FD_DIR, 0}
    };
    const int NUM_PID_FILES = sizeof(proc_pid_files) / sizeof(procfs_static_file_t);
    const int NUM_ROOT_FILES = sizeof(proc_root_files) / sizeof(procfs_static_file_t);

    dentry_t *root = nullptr;
    int fs_id = 0;
    int cinode = 0;

    extern vnode_file_operations_t fops;

    vnode_t *fs_fetch_vnode(dentry_t *entry) {
        uint16_t type = procfs_get_type(entry->fs_data);
        vnode_t *node = new vnode_t();
        node->inode = entry->inode;
        node->fs_id = entry->fs_id;
        node->fs_data = entry->fs_data;
        uint16_t mode = S_IFREG;

        if (type == PROCFS_ROOT || type == PROCFS_PID_DIR || type == PROCFS_FD_DIR) mode = S_IFDIR;
        if (type == PROCFS_FD_LINK) mode = S_IFLNK;

        int pid = procfs_get_pid(entry->fs_data);
        task_t *task = task_scheduler::search_by_pid(pid);
        if (task && type == PROCFS_PID_DIR) {
            node->attributes.uid = task->ruid;
            node->attributes.gid = task->rgid;
        }

        node->attributes.mode = mode | 0777;
        node->operations = &fops;
        node->kflag_bitfield = VNODE_KFLAG_NO_CACHE;

        return node;
    }

    int allocate_inode() {
        return __atomic_add_fetch(&cinode, 1, __ATOMIC_SEQ_CST);
    }

    void init() {
        fs_id = vfs::allocate_filesystem_id();
        root = new dentry_t("procfs_root", allocate_inode(), fs_id);
        root->kflags = VNODE_KFLAG_NO_CACHE;
        root->__fs_fetch_vnode = fs_fetch_vnode;
        root->fs_data = pack_procfs_data(PROCFS_ROOT, -1, -1);
    }

    dentry_t *get_root() {
        if (!root) init();
        return root;
    }

    dentry_t *lookup_procfs_root(vnode_t *node, const char *name) {
        for (int i = 0; i < NUM_ROOT_FILES; i++) {
            if (strcmp(name, proc_root_files[i].name) == 0) {
                dentry_t *ret = new dentry_t();
                stringf(ret->name, sizeof(ret->name), "%s", proc_root_files[i].name);
                ret->inode = proc_root_files[i].inode_num;
                ret->fs_id = fs_id;
                ret->kflags = VNODE_KFLAG_NO_CACHE;
                ret->__fs_fetch_vnode = fs_fetch_vnode;
                ret->fs_data = pack_procfs_data(proc_root_files[i].type, -1, -1);
                return ret;
            }
        }

        if (name[0] < '0' || name[0] > '9') return nullptr;
        int num = atoi(name);

        task_t *task = task_scheduler::search_by_pid(num);
        if (!task || !task->is_userspace) return nullptr;

        dentry_t *ret = new dentry_t();
        stringf(ret->name, sizeof(ret->name), "%s", name);
        ret->inode = num;
        ret->fs_id = fs_id;
        ret->kflags = VNODE_KFLAG_NO_CACHE;
        ret->__fs_fetch_vnode = fs_fetch_vnode;
        ret->fs_data = pack_procfs_data(PROCFS_PID_DIR, -1, num);

        return ret;
    }

    dentry_t *lookup_procfs_pid(vnode_t *node, const char *name) {
        int pid = procfs_get_pid(node->fs_data);
        task_t *task = task_scheduler::search_by_pid(pid);
        if (!task) return nullptr;

        for (int i = 0; i < NUM_PID_FILES; i++) {
            if (strcmp(name, proc_pid_files[i].name) == 0) {
                dentry_t *ret = new dentry_t();
                stringf(ret->name, sizeof(ret->name), "%s", proc_pid_files[i].name);
                ret->inode = (pid * 0x1000) + i;
                ret->fs_id = fs_id;
                ret->kflags = VNODE_KFLAG_NO_CACHE;
                ret->__fs_fetch_vnode = fs_fetch_vnode;
                ret->fs_data = pack_procfs_data(proc_pid_files[i].type, -1, pid);
                return ret;
            }
        }
        return nullptr;
    }

    dentry_t *lookup(vnode_t *node, const char *name) {
        if (procfs_get_type(node->fs_data) == PROCFS_ROOT) return lookup_procfs_root(node, name);
        if (procfs_get_type(node->fs_data) == PROCFS_PID_DIR) return lookup_procfs_pid(node, name);
        return nullptr;
    }

    int proc_get_listing(vnode_t *node, dentry_t *&out, size_t offset, size_t limit) {
        if (procfs_get_type(node->fs_data) != PROCFS_ROOT) return -ENOTDIR;

        int raw_count = task_scheduler::task_search_list.size();
        int *pids = (raw_count > 0) ? new int[raw_count] : nullptr;
        int user_task_count = 0;

        for (int i = 0; i < raw_count; i++) {
            task_t *t = task_scheduler::task_search_list.get(i);
            if (!t || !t->is_userspace) continue;
            if (pids) pids[user_task_count] = t->pid;
            user_task_count++;
        }

        size_t total_entries = NUM_ROOT_FILES + (size_t)user_task_count;
        if (offset >= total_entries) {
            delete[] pids;
            out = nullptr;
            return 0;
        }

        size_t rem = total_entries - offset;
        if (rem > limit) rem = limit;

        dentry_t *ret = new dentry_t[rem];

        for (size_t i = 0; i < rem; i++) {
            size_t current_idx = offset + i;
            dentry_t *e = &ret[i];

            if (current_idx < NUM_ROOT_FILES) {
                stringf(e->name, sizeof(e->name), "%s", proc_root_files[current_idx].name);
                e->inode = proc_root_files[current_idx].inode_num;
                e->fs_id = fs_id;
                e->kflags = VNODE_KFLAG_NO_CACHE;
                e->__fs_fetch_vnode = fs_fetch_vnode;
                e->fs_data = pack_procfs_data(proc_root_files[current_idx].type, -1, -1);
            } else {
                int pid_idx = (int)(current_idx - NUM_ROOT_FILES);
                int pid = pids[pid_idx];

                stringf(e->name, sizeof(e->name), "%d", pid);
                e->inode = pid;
                e->fs_id = fs_id;
                e->kflags = VNODE_KFLAG_NO_CACHE;
                e->__fs_fetch_vnode = fs_fetch_vnode;
                e->fs_data = pack_procfs_data(PROCFS_PID_DIR, -1, pid);
            }
        }

        delete[] pids;
        out = ret;
        return (int)rem;
    }

    int pid_get_listing(vnode_t *node, dentry_t *&out, size_t offset, size_t limit) {
        int pid = procfs_get_pid(node->fs_data);
        task_t *task = task_scheduler::search_by_pid(pid);
        if (!task) return -ENOENT;

        size_t total_entries = NUM_PID_FILES;
        if (offset >= total_entries) {
            out = nullptr;
            return 0;
        }

        size_t rem = total_entries - offset;
        if (rem > limit) rem = limit;

        dentry_t *ret = new dentry_t[rem];

        for (size_t i = 0; i < rem; i++) {
            size_t idx = offset + i;
            dentry_t *e = &ret[i];

            stringf(e->name, sizeof(e->name), "%s", proc_pid_files[idx].name);
            e->inode = (pid * 0x1000) + idx;
            e->fs_id = fs_id;
            e->kflags = VNODE_KFLAG_NO_CACHE;
            e->__fs_fetch_vnode = fs_fetch_vnode;
            e->fs_data = pack_procfs_data(proc_pid_files[idx].type, -1, pid);
        }

        out = ret;
        return (int)rem;
    }

    int get_listing(vnode_t *node, dentry_t *&out, size_t offset, size_t limit) {
        if (procfs_get_type(node->fs_data) == PROCFS_ROOT) return proc_get_listing(node, out, offset, limit);
        if (procfs_get_type(node->fs_data) == PROCFS_PID_DIR) return pid_get_listing(node, out, offset, limit);
        return -ENOTDIR;
    }

    int read_proc_stat(vnode_t *node, void *out, size_t size, size_t offset) {
        char *buffer = (char*)malloc(4096);
        if (!buffer) return -ENOMEM;
        memset(buffer, 0, 4096);

        uint64_t total_user = 0, total_system = 0, total_idle = 0;

        cpu_local_data *current = bsp_local;
        while (current) {
            total_user   += current->sched_info->time_in_userspace / 10000;
            total_system += current->sched_info->time_in_kernel / 10000;
            total_idle   += current->sched_info->idle_time / 10000;
            current = current->next;
        }

        int written = 0;
        written += stringf(buffer + written, 4096 - written,
            "cpu  %lu 0 %lu %lu 0 0 0 0 0 0\n",
            total_user, total_system, total_idle);

        current = bsp_local;
        while (current) {
            uint64_t user = current->sched_info->time_in_userspace / 10000;
            uint64_t system = current->sched_info->time_in_kernel / 10000;
            uint64_t idle = current->sched_info->idle_time / 10000;

            written += stringf(buffer + written, 4096 - written,
                "cpu%d %lu 0 %lu %lu 0 0 0 0 0 0\n",
                current->cpu_id, user, system, idle);

            current = current->next;
        }

        written += stringf(buffer + written, 4096 - written,
            "btime: %lu\n",
            boot_time
        );

        if (written > 4095) written = 4095;

        int bytes_read = 0;
        if (offset < (size_t)written) {
            bytes_read = min(size, (size_t)written - offset);
            memcpy(out, buffer + offset, bytes_read);
        }

        free(buffer);
        return bytes_read;
    }

    int read_proc_meminfo(vnode_t *node, void *out, size_t size, size_t offset) {
        char *buffer = (char*)malloc(4096);
        if (!buffer) return -ENOMEM;
        memset(buffer, 0, 4096);

        int written = stringf(buffer, 4096,
            "MemTotal:       %8llu kB\n"
            "MemFree:        %8llu kB\n"
            "MemAvailable:   %8llu kB\n"
            "Buffers:               0 kB\n"
            "Cached:                0 kB\n"
            "SwapTotal:             0 kB\n"
            "SwapFree:              0 kB\n",
            GlobalAllocator.total_memory / 1024,
            GlobalAllocator.free_memory / 1024,
            GlobalAllocator.free_memory / 1024
        );

        if (written > 4095) written = 4095;

        int bytes_read = 0;
        if (offset < (size_t)written) {
            bytes_read = min(size, (size_t)written - offset);
            memcpy(out, buffer + offset, bytes_read);
        }

        free(buffer);
        return bytes_read;
    }

    int read_proc_cmdline(vnode_t *node, void *out, size_t size, size_t offset) {
        int pid = procfs_get_pid(node->fs_data);
        task_t *task = task_scheduler::search_by_pid(pid);
        if (!task || !task->vmm) return -ENOENT;

        uint64_t arg_start = task->arg_start;
        uint64_t arg_end = task->arg_end;

        if (task->current_state == ZOMBIE || arg_start == 0 || arg_end <= arg_start || (arg_end - arg_start) > 4096) {
            char buffer[256];
            memset(buffer, 0, sizeof(buffer));
            int written = stringf(buffer, sizeof(buffer), "%s\n", task->name);
            if (written > 255) written = 255;

            int bytes_read = 0;
            if (offset < (size_t)written) {
                bytes_read = min(size, (size_t)written - offset);
                memcpy(out, buffer + offset, bytes_read);
            }
            return bytes_read;
        }

        uint64_t total_length = arg_end - arg_start;
        if (offset >= total_length) return 0;

        size_t bytes_to_read = min((size_t)(total_length - offset), size);
        uint64_t target_vaddr = arg_start + offset;

        if (task->read_from_userspace(out, (void*)target_vaddr, bytes_to_read) < 0) return -EFAULT;

        return (int)bytes_to_read;
    }

    int read_proc_pid_stat(vnode_t *node, void *out, size_t size, size_t offset) {
        int pid = procfs_get_pid(node->fs_data);
        task_t *task = task_scheduler::search_by_pid(pid);
        if (!task || !task->is_userspace) return -ENOENT;

        char buffer[512];
        memset(buffer, 0, sizeof(buffer));

        char state = 'S';
        switch (task->current_state) {
            case RUNNING:
                state = 'R';
                break;
            case BLOCKED:
                state = 'S';
                break;
            case ZOMBIE:
                state = 'Z';
                break;
            case PAUSED:
                state = 'T';
                break;
            default:
                state = 'S';
                break;
        }

        uint64_t minorpf = task->vmm ? task->vmm->get_minor_page_faults() : 0;
        uint64_t majorpf = task->vmm ? task->vmm->get_major_page_faults() : 0;
        uint64_t vm_size = task->vmm ? task->vmm->get_vm_size() : 0;
        uint64_t utime = task->execution_time / 10000;

        int written = stringf(buffer, sizeof(buffer),
            "%d (%s) %c %d %d %d %d %d %u %lu %lu %lu %lu %lu %lu %ld %ld %ld %ld %ld %ld %llu %lu %ld\n",
            pid, task->name, state, task->ppid, task->pgid, task->sid, 0, 0,
            0, minorpf, 0, majorpf,
            0, utime, 0, 0, 20, 0, 0, 0, task->start_time, vm_size,
            vm_size / PAGE_SIZE
        );

        if (written > (int)sizeof(buffer) - 1) written = (int)sizeof(buffer) - 1;

        int bytes_read = 0;
        if (offset < (size_t)written) {
            bytes_read = min(size, (size_t)written - offset);
            memcpy(out, buffer + offset, bytes_read);
        }

        return bytes_read;
    }

    int read(vnode_t *node, void *buffer, size_t size, size_t offset) {
        uint16_t type = procfs_get_type(node->fs_data);

        if (type == PROCFS_STAT) return read_proc_stat(node, buffer, size, offset);
        if (type == PROCFS_MEMINFO) return read_proc_meminfo(node, buffer, size, offset);
        if (type == PROCFS_PID_CMDLINE) return read_proc_cmdline(node, buffer, size, offset);
        if (type == PROCFS_PID_STAT) return read_proc_pid_stat(node, buffer, size, offset);
        return -EISDIR;
    }

    vnode_file_operations_t fops = {
        .read = read,
        .lookup = lookup,
        .get_listing = get_listing,
    };
}
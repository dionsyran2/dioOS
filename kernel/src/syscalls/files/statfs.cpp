#include <syscalls/syscalls.h>

int statfs(const char *fn, struct statfs_t *buf) {
    task_t* self = task_scheduler::get_current_task();

    char* kpath = self->read_string((char*)fn);
    if (!kpath) return -EFAULT;

    int err = 0;
    vnode_t* node = vfs::resolve_path(kpath, 0, err);
    free(kpath);

    if (!node) return err;

    statfs_t statfs = node->statfs();

    int ret = 0;

    if (self->write_to_userspace(buf, &statfs, sizeof(statfs)) < 0) {
        ret = -EFAULT;
    }

    node->close();
    return ret;
}

REGISTER_SYSCALL(SYS_statfs, statfs);

int fstatfs(int fd, struct statfs_t *buf) {
    task_t* self = task_scheduler::get_current_task();
    file_t *file = self->fd_table->get_file(fd);

    if (file == nullptr) return -EBADF;
    statfs_t statfs = file->node->statfs();

    int ret = 0;

    if (self->write_to_userspace(buf, &statfs, sizeof(statfs)) < 0) {
        ret = -EFAULT;
    }

    return ret;
}
REGISTER_SYSCALL(SYS_fstatfs, fstatfs);

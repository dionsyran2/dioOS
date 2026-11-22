#include <syscalls/syscalls.h>

int truncate(const char *fn, uint64_t length) {
    task_t* self = task_scheduler::get_current_task();

    char* kpath = self->read_string((char*)fn);
    if (!kpath) return -EFAULT;

    int err = 0;
    vnode_t* node = vfs::resolve_path(kpath, MAY_WRITE, err);
    free(kpath);

    if (!node) return err;

    node->truncate(length);

    node->close();
    return 0;
}

REGISTER_SYSCALL(SYS_truncate, truncate);

int ftruncate(int fd, uint64_t length) {
    task_t* self = task_scheduler::get_current_task();
    file_t *file = self->fd_table->get_file(fd);

    if (file == nullptr) return -EBADF;
    
    if ((file->flags & O_WRONLY == 0) && (file->flags & O_RDWR) == 0) return -EPERM;

    file->node->truncate(length);

    return 0;
}

REGISTER_SYSCALL(SYS_ftruncate, ftruncate);
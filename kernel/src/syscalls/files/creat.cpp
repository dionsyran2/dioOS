#include <syscalls/syscalls.h>


long sys_creat(const char* ustring, int mode){
    task_t* self = task_scheduler::get_current_task();

    char *path = self->read_string(ustring);
    int ret = vfs::mkfile(path, mode);

    if (ret < 0) {
        free(path);
        return ret;
    }

    int fd = self->fd_table->open_file(AT_FDCWD, path, O_WRONLY, -1);
    free(path);

    return fd;
}

REGISTER_SYSCALL(SYS_creat, sys_creat);
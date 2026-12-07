#include <syscalls/syscalls.h>

long sys_rmdir(const char *fn){
    task_t* self = task_scheduler::get_current_task();

    char *path = self->read_string(fn);
    int ret = vfs::rmdir(path);

    free(path);

    return ret;
}
REGISTER_SYSCALL(SYS_rmdir, sys_rmdir);
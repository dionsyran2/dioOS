#include <syscalls/syscalls.h>

long sys_unlink(const char *fn){
    task_t* self = task_scheduler::get_current_task();

    char *path = self->read_string(fn);
    int ret = vfs::unlink(path);

    free(path);

    return ret;
}
REGISTER_SYSCALL(SYS_unlink, sys_unlink);
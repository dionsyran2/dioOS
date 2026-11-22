#include <syscalls/syscalls.h>

long sys_mkdir(char *fn, unsigned long mode){
    task_t* self = task_scheduler::get_current_task();

    char *path = self->read_string(fn);
    int ret = vfs::mkdir(path, mode);

    free(path);

    return ret;
}
REGISTER_SYSCALL(SYS_mkdir, sys_mkdir);
#include <syscalls/syscalls.h>


long link(const char* oldpath, const char* newpath){
    task_t* self = task_scheduler::get_current_task();

    char *opath = self->read_string(oldpath);
    char *npath = self->read_string(newpath);
    int ret = vfs::link(opath, npath);

    free(opath);
    free(npath);
    return ret;
}

REGISTER_SYSCALL(SYS_link, link);
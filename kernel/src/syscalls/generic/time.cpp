#include <syscalls/syscalls.h>
#include <drivers/timers/common.h>
#include <kerrno.h>
#include <time.h>

time_t time(time_t *tloc) {
    task_t *self = task_scheduler::get_current_task();
    if (!self) return -EINVAL;

    time_t t = get_current_time();
    if (tloc) {
        if (self->write_to_userspace(tloc, &t, sizeof(time_t)) < 0) {
            return -EFAULT;
        }
    }

    return t;
}

REGISTER_SYSCALL(SYS_time, time);
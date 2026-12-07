#include <syscalls/syscalls.h>
#include <drivers/timers/common.h>
#include <drivers/timers/tsc/tsc.h>
#include <kerrno.h>
#include <time.h>

long sys_gettimeofday(timeval *tv, timezone *tz) {
    (void)tz;
    task_t *self = task_scheduler::get_current_task();
    if (!self) return -EINVAL;

    if (tv) {
        timeval t;
        t.tv_sec = get_current_time();
        uint64_t subsec_us = TSC::get_time_ns() / 1000ULL;
        if (subsec_us >= 1000000ULL) {
            subsec_us = 999999ULL;
        }
        t.tv_usec = (suseconds_t)subsec_us;

        if (self->write_to_userspace(tv, &t, sizeof(t)) < 0) {
            return -EFAULT;
        }
    }

    return 0;
}
REGISTER_SYSCALL(SYS_gettimeofday, sys_gettimeofday);
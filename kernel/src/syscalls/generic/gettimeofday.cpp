#include <syscalls/syscalls.h>
#include <drivers/timers/common.h>
#include <time.h>

long sys_gettimeofday(timeval *tv, timezone *tz){
    task_t *self = task_scheduler::get_current_task();

    timeval t;
    t.tv_sec = current_time;
    t.tv_usec = (TSC::get_uptime_ns() / 1000ULL) % 1000000ULL;

    if (tv) self->write_to_userspace(tv, &t, sizeof(t));
    return 0;
}
REGISTER_SYSCALL(SYS_gettimeofday, sys_gettimeofday);
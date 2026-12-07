#include <syscalls/syscalls.h>
#include <drivers/timers/common.h>
#include <drivers/timers/tsc/tsc.h>
#include <kerrno.h>
#include <time.h>

#define CLOCK_REALTIME           0
#define CLOCK_MONOTONIC          1
#define CLOCK_MONOTONIC_RAW      4
#define CLOCK_REALTIME_COARSE    5
#define CLOCK_MONOTONIC_COARSE   6
#define CLOCK_BOOTTIME           7

int clock_gettime(int clockid, struct timespec *tp) {
    if (!tp) return -EFAULT;

    task_t *self = task_scheduler::get_current_task();
    if (!self) return -EINVAL;

    timespec t = { 0, 0 };

    switch (clockid) {
        case CLOCK_REALTIME:
        case CLOCK_REALTIME_COARSE: {
            t.tv_sec = get_current_time();
            uint64_t subsec_ns = TSC::get_time_ns();
            if (subsec_ns >= 1000000000ULL) {
                subsec_ns = 999999999ULL;
            }
            t.tv_nsec = (long)subsec_ns;
            break;
        }

        case CLOCK_MONOTONIC:
        case CLOCK_MONOTONIC_RAW:
        case CLOCK_MONOTONIC_COARSE:
        case CLOCK_BOOTTIME: {
            uint64_t mono_ns = get_monotonic_counter();
            t.tv_sec = (time_t)(mono_ns / 1000000000ULL);
            t.tv_nsec = (long)(mono_ns % 1000000000ULL);
            break;
        }

        default:
            return -EINVAL;
    }

    if (self->write_to_userspace(tp, &t, sizeof(timespec)) < 0) {
        return -EFAULT;
    }

    return 0;
}

REGISTER_SYSCALL(SYS_clock_gettime, clock_gettime);
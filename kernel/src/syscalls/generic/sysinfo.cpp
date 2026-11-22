#include <syscalls/syscalls.h>
#include <paging/PageFrameAllocator.h>
#include <drivers/timers/common.h>

struct sysinfo {
    long uptime;             // Seconds since boot
    unsigned long loads[3];  // 1, 5, and 15 minute load averages
    unsigned long totalram;  // Total usable main memory size
    unsigned long freeram;   // Available memory size
    unsigned long sharedram; // Amount of shared memory
    unsigned long bufferram; // Memory used by buffers
    unsigned long totalswap; // Total swap space size
    unsigned long freeswap;  // swap space still available
    unsigned short procs;    // Number of current processes
    unsigned short pad;      // Padding
    unsigned long totalhigh; // Total high memory size
    unsigned long freehigh;  // Available high memory size
    unsigned int mem_unit;   // Memory unit size in bytes
    char _f[20-2*sizeof(long)-sizeof(int)]; // Padding to 64 bytes
};

#include <syscalls/syscalls.h>

int sys_sysinfo(struct sysinfo *info) {
    task_t *self = task_scheduler::get_current_task();
    
    struct sysinfo kinfo;
    memset(&kinfo, 0, sizeof(struct sysinfo)); // Wipe the garbage data

    kinfo.uptime = time_since_boot / 1000;
    kinfo.totalram = GlobalAllocator.total_memory;
    kinfo.freeram = GlobalAllocator.free_memory;
    kinfo.procs = 0;
    kinfo.mem_unit = 1;

    if (self->write_to_userspace(info, &kinfo, sizeof(struct sysinfo)) < 0) {
        return -EFAULT;
    }

    return 0;
}

REGISTER_SYSCALL(SYS_sysinfo, sys_sysinfo);
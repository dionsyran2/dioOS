#include <syscalls/syscalls.h>
#include <drivers/timers/common.h>
#include <cpu.h>
#include <kstdio.h>

#define SYSCALL_STAT_TABLE_LENGTH       500
struct syscall_stat_t {
    int execution_count;
    long average_time;
};

syscall_stat_t syscall_stat_table[SYSCALL_STAT_TABLE_LENGTH] = { 0 };

syscall_function find_syscall(int id){
    for (syscall_definition_t* def = __start_syscalls; 
        def < __stop_syscalls; 
        def++) 
    {   
        if (def->number == id) return def->entry;
    }
    
    return nullptr;
}

spinlock2_t loglock;
extern "C" void handle_syscall(__registers_t* registers){
    task_t* self = task_scheduler::get_current_task();
    save_fpu_state(self->saved_fpu_state);
    
    self->is_executing_syscall = true;
    self->syscall_registers = registers;

    uint64_t start_time = get_monotonic_counter();

    syscall_function entry = find_syscall(registers->rax);
    if (entry == nullptr){
        serialf("\e[0;31m[SYSCALL] (%d) #%d(%d, %d, %d, %d, %d, %d)\e[0m\n\r", self->pid, registers->rax, registers->rdi, 
            registers->rsi, registers->rdx, registers->r10, registers->r8, registers->r9);
        
        registers->rax = -ENOSYS;
        return;
    }

    unsigned long ret = entry(registers->rdi, registers->rsi, registers->rdx,
        registers->r10, registers->r8, registers->r9);

    syscall_stat_table[registers->rax].average_time += (get_monotonic_counter() - start_time);

    if (syscall_stat_table[registers->rax].execution_count > 0) {
        syscall_stat_table[registers->rax].average_time /= 2;
    }

    syscall_stat_table[registers->rax].execution_count++;

    /************* TO BE REMOVED **************/
    loglock.lock();
    uint64_t args[6] = {registers->rdi, registers->rsi, registers->rdx,
        registers->r10, registers->r8, registers->r9}; 

    serialf("%d | %s(", self->pid, syscall_to_name(registers->rax));
    int arg_type[6];
    memset(arg_type, 0, 6 * sizeof(int));
    syscall_args(registers->rax, arg_type);

    for (int i = 0; i < 6; i++){
        if (arg_type[i] == 0) break;
        switch (arg_type[i]){
            case 1:
                serialf("%p", args[i]);
                break;
            case 2:{
                char *string = self->read_string((char*)args[i]);
                serialf("'%s'", string ? string : "");


                if (string) {
                    free(string);
                }
                break;
            }
            case 3:
                serialf("%d", args[i]);
                break;
        }

        if (i != 6 && arg_type[i + 1]) serialf(", ");
    }

    serialf(") = %ld %s\n\r", ret, ((int) ret) >= 0 ? "" : ERRNO_NAME(- ((int)ret)));
    loglock.unlock();
    /********************************************/
    
    registers->rax = ret;

    asm ("cli");
    restore_fpu_state(self->saved_fpu_state);

    if (self->pending_signals & ~self->blocked_signals) {
        registers->rip = registers->rcx;
        registers->rflags = registers->r11;

        memcpy(&self->registers, registers, sizeof(__registers_t));

        if (!self->check_pending_signals()) return;

        self->registers.r11 = self->registers.rflags;
        self->registers.rcx = self->registers.rip;
        memcpy(registers, &self->registers, sizeof(__registers_t));
    }
    
    self->is_executing_syscall = false;
    return;
}

void syscall_stat_dump_task() {
    task_t *self = task_scheduler::get_current_task();

    vnode_t *ext2 = nullptr;

    while (ext2 == nullptr) {
        ext2 = vfs::resolve_path("/ext2");
        self->prepare_sleep();
        self->commit_sleep(NONE, 10000);
    }

    ext2->close();
    
    vnode_t *file = vfs::resolve_path("/ext2/syscall_log");

    if (file) {
        vfs::unlink("/ext2/syscall_log_old");
        vfs::link("/ext2/syscall_log", "/ext2/syscall_log_old");
        vfs::unlink("/ext2/syscall_log");
        file->close();
    }

    vfs::mkfile("/ext2/syscall_log", 0777);
    file = vfs::resolve_path("/ext2/syscall_log");

    char *buffer = (char*)malloc(0x10000);
    while (1) {
        stringf(buffer, 0x10000, "Syscall ID, Syscall Name, Times Called, Average Execution Time\n");

        for (int i = 0; i < SYSCALL_STAT_TABLE_LENGTH; i++) {
            if (!find_syscall(i)) continue;

            stringf(buffer, 0x10000, "%s%d, %s, %d, %ld\n", buffer, i, syscall_to_name(i), syscall_stat_table[i].execution_count, syscall_stat_table[i].average_time);
        }

        file->truncate(0);
        file->write(buffer, strlen(buffer), 0);

        self->prepare_sleep();
        self->commit_sleep(NONE, 30000);
    }
};

void setup_syscalls() {
    uint64_t efer = read_msr(IA32_EFER);
    write_msr(IA32_EFER, efer | 1);

    write_msr(IA32_LSTAR, (uint64_t)syscall_entry);

    uint64_t star = (0x08UL << 32) | (0x10UL << 48);
    write_msr(IA32_STAR, star);

    write_msr(IA32_SFMASK, 0x200);
}
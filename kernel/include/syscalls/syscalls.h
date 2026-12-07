#pragma once
#include <stdint.h>
#include <stddef.h>
#include <kerrno.h>
#include <syscalls/syscall_ids.h>
#include <syscalls/syscall_name.h>
#include <task_scheduler/task_scheduler.h>

struct registers_t;

typedef long (*syscall_function)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);

typedef struct syscall_definition{
    syscall_function entry;
    int number;
} syscall_definition_t;

#define SYSCALL_SECTION_NAME ".syscalls"

#define REGISTER_SYSCALL(id, function) \
    const syscall_definition_t __reg_entry_##id \
        __attribute__((section(SYSCALL_SECTION_NAME))) \
        __attribute__((aligned(8))) \
        __attribute__((used)) \
        = { (syscall_function)function, id }

extern syscall_definition_t __start_syscalls[];
extern syscall_definition_t __stop_syscalls[];

extern "C" void syscall_entry();
extern "C" void handle_syscalls(registers_t *registers);

void setup_syscalls();
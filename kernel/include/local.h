#pragma once
#include <stdint.h>
#include <stddef.h>
#include <cpu.h>
#include <scheduling/apic/common.h>
#include <interrupts/idt.h>
#include <gdt/gdt.h>
#include <kstdio.h>

struct task_t;
struct local_apic_t;
struct sched_cpu_t;


struct __attribute__((packed)) cpu_local_data {
    cpu_local_data* self_reference; // So we can do GS:0 to retrieve the address

    /* Syscall Stuff, DO NOT MOVE OR ADD ABOVE IT */
    uint64_t temporary_userspace_stack_scratch; // Offset 0x8
    uint64_t current_task_syscall_stack; // Offset 0x10
    /* AAAH */

    uint64_t cpu_id;
    local_apic_t* lapic;
    bool apic_timer_initialized;
    
    interrupt_descriptor_table_t* interrupt_descriptor_table;

    gdt_t* global_descriptor_table;
    tss_t* tss;
    
    sched_cpu_t *sched_info;

    // Chain
    cpu_local_data *next;
};

extern spinlock_t _cpu_local_data_chain_lock;
extern cpu_local_data* _last_local_data_entry;
extern cpu_local_data* bsp_local;


// @brief retrieves the cpu local data struct
inline cpu_local_data* get_cpu_local_data(){
    cpu_local_data* result;
    asm volatile("movq %%gs:0, %0" : "=r"(result)); // Reads the self reference

    if (result == nullptr || result->self_reference != result) return nullptr;
    return result;
}

// @brief Sets an ISR for the local processor
inline void _set_interrupt_service_routine(void* ISR, uint8_t vector, uint8_t type_attr, uint8_t selector){
    cpu_local_data* local = get_cpu_local_data();

    if (!local || local != local->self_reference) return kprintf("\e[0;31m[SET_ISR]\e[0m The Core Local Data structure is pointing to an invalid memory region!\n");

    local->interrupt_descriptor_table->set_interrupt_handler(ISR, vector, type_attr, selector);
}

// @brief Sets an ISR for the local processor
inline void _set_bsp_interrupt_service_routine(void* ISR, uint8_t vector, uint8_t type_attr, uint8_t selector){
    cpu_local_data* local = bsp_local;

    if (!local || local != local->self_reference) return kprintf("\e[0;31m[SET_ISR]\e[0m The Core Local Data structure is pointing to an invalid memory region!\n");

    local->interrupt_descriptor_table->set_interrupt_handler(ISR, vector, type_attr, selector);
}

inline void _set_interrupt_service_routine_for_all(void *ISR, uint8_t vector, uint8_t type_attr, uint8_t selector){
    uint64_t rflags = spin_lock(&_cpu_local_data_chain_lock);

    cpu_local_data *current_cpu = bsp_local;

    while (current_cpu){
        current_cpu->interrupt_descriptor_table->set_interrupt_handler(ISR, vector, type_attr, selector);
        current_cpu = current_cpu->next;
    }

    spin_unlock(&_cpu_local_data_chain_lock, rflags);
}

// @brief Signals EOI (End Of Interrupt) to the local apic
inline void EOI(){
    cpu_local_data* local = get_cpu_local_data();

    if (!local || local != local->self_reference) return kprintf("\e[0;31m[EOI]\e[0m The Core Local Data structure is pointing to an invalid memory region!\n");

    local->lapic->EOI();
}

inline void set_tss_rsp0(uint64_t rsp){
    cpu_local_data* local = get_cpu_local_data();

    if (!local || local != local->self_reference) return kprintf("\e[0;31m[set_tss_rsp0]\e[0m The Core Local Data structure is pointing to an invalid memory region!\n");

    local->tss->rsp0 = rsp;
}
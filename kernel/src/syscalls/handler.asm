[bits 64]
default rel

section .text

global syscall_entry
extern handle_syscall

syscall_entry:
    swapgs

    ; Temporarily store user RSP in local->temporary_userspace_stack_scratch (offset 0x8)
    mov [gs:8], rsp

    ; Switch to current_task_syscall_stack (offset 0x10)
    mov rsp, [gs:16]

    ; Build iretq frame on the task's syscall stack
    push qword ((4 * 8) | 3)    ; SS  (user data selector)
    push qword [gs:8]           ; RSP (original untouched user stack pointer)
    push r11                    ; RFLAGS (saved by syscall)
    push qword ((3 * 8) | 3)    ; CS  (user code selector)
    push rcx                    ; RIP (saved by syscall)

    ; Save all 15 general-purpose registers (matches registers_t)
    push rax
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi
    push rbp
    push r8
    push r9
    push r10                    ; 4th syscall argument
    push r11                    ; saved user RFLAGS
    push r12
    push r13
    push r14
    push r15

    ; Save current CR3
    mov rax, cr3
    push rax

    sti

    mov rdi, rsp                ; Arg 1: registers_t *regs
    sub rsp, 8                  ; Align stack to 16 bytes before CALL
    call handle_syscall
    add rsp, 8

    cli

    ; Restore CR3 only if it changed (avoids flushing the TLB on every syscall)
    pop rax
    mov rcx, cr3
    cmp rax, rcx
    je .skip_cr3
    mov cr3, rax
.skip_cr3:

    ; Restore general-purpose registers
    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rbp
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rbx
    pop rax

    swapgs
    iretq
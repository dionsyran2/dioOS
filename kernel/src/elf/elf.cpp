#include <elf/elf.h>
#include <filepath.h>
#include <kerrno.h>
#include <elf/hwcap.h>
#include <alloca.h>
#include <memory.h>
#include <paging/PageFrameAllocator.h>
#include <random.h>

const char ELF_MAGIC[] = {0x7f, 'E', 'L', 'F'};

void setup_stack(task_t* task, __registers_t *registers, int argc, char* argv[], char* envp[], auxv_t auxv_entries[]){
    if (registers->rsp == 0) registers->rsp = task->userspace_stack;
    
    int num_of_env_strings = 0;
    for (int i = 0; envp[i] != nullptr; i++) num_of_env_strings++;

    char** copied_args = (char**)alloca(sizeof(char*) * argc);
    char** copied_envs = (char**)alloca(sizeof(char*) * num_of_env_strings);

    uint64_t total_string_bytes = 0;
    for (int i = 0; i < argc; i++) total_string_bytes += strlen(argv[i]) + 1;
    for (int i = 0; i < num_of_env_strings; i++) total_string_bytes += strlen(envp[i]) + 1;

    registers->rsp -= total_string_bytes;
    uint64_t current_ptr = registers->rsp;

    task->arg_start = current_ptr;

    for (int i = 0; i < argc; i++) {
        int size = strlen(argv[i]) + 1;
        task->write_to_userspace((void *)current_ptr, argv[i], size);
        copied_args[i] = (char*)current_ptr;
        current_ptr += size;
    }
    
    task->arg_end = current_ptr;

    // Copy ENVP contiguously right after
    for (int i = 0; i < num_of_env_strings; i++) {
        int size = strlen(envp[i]) + 1;
        task->write_to_userspace((void *)current_ptr, envp[i], size);
        copied_envs[i] = (char*)current_ptr;
        current_ptr += size;
    }

    registers->rsp &= ~0xFUL;
    uint8_t* sp = (uint8_t*)registers->rsp;
    
    // Count AUXV entries
    int num_of_auxv_entries = 0;
    for (int i = 0; auxv_entries[i].a_type != AT_NULL; i++) num_of_auxv_entries++;

    uint64_t total_size =   ((num_of_auxv_entries + 1) * sizeof(uint64_t) * 2)/*AUXV*/ +
                            ((num_of_env_strings + 1) * sizeof(uint64_t))/*ENVP*/ +
                            ((argc + 1) * sizeof(uint64_t))/*ARGV*/ +
                            sizeof(uint64_t)/*ARGC*/;


    if (total_size & 0xF) sp -= sizeof(uint64_t); // Push 8 bytes to the stack to ensure the final rsp is aligned

    PUSH_TO_STACK(task, sp, uint64_t, 0);
    PUSH_TO_STACK(task, sp, uint64_t, AT_NULL);

    for (int i = num_of_auxv_entries - 1; i >= 0; i--){
        auxv_t auxv = auxv_entries[i];
        PUSH_TO_STACK(task, sp, uint64_t, auxv.a_val);
        PUSH_TO_STACK(task, sp, uint64_t, auxv.a_type);
    }

    // Push ENVP pointers
    PUSH_TO_STACK(task, sp, uint64_t, 0);
    for (int i = num_of_env_strings - 1; i >= 0; i--){
        PUSH_TO_STACK(task, sp, uint64_t, (uint64_t)copied_envs[i]);
    }
    registers->rdx = (uint64_t)sp; // RDX points to the first ENV pointer (Expected by ABI)

    // Push ARGV pointers
    PUSH_TO_STACK(task, sp, uint64_t, 0);
    for (int i = argc - 1; i >= 0; i--){
        PUSH_TO_STACK(task, sp, uint64_t, (uint64_t)copied_args[i]);
    }
    registers->rsi = (uint64_t)sp; // RSI points to the first ARGV pointer (Expected by ABI)

    // Push ARGC
    PUSH_TO_STACK(task, sp, uint64_t, argc);
    registers->rdi = argc;

    // Set Final RSP
    registers->rsp = (uint64_t)sp;
}


bool verify_header(elf64_ehdr* hdr){
    if (hdr == nullptr || memcmp(hdr->e_ident, ELF_MAGIC, EI_NIDENT)) return false;
    return true;
}

void load_pheader(task_t *task, vnode_t *node, program_header64 *pheader, uint64_t base) {
    uint64_t vaddr = base + pheader->p_vaddr;
    uint64_t offset = pheader->p_offset;
    uint64_t filesz = pheader->p_filesz;
    uint64_t memsz = pheader->p_memsz;

    uint64_t start_page = ALIGN_DOWN(vaddr, PAGE_SIZE);
    uint64_t page_offset = vaddr - start_page; // Distance from page start
    uint64_t file_start = offset - page_offset; // Aligned file offset

    uint64_t file_end = vaddr + filesz;
    uint64_t file_end_page = ALIGN(file_end, PAGE_SIZE);

    uint64_t mem_end = vaddr + memsz;
    uint64_t mem_end_page = ALIGN(mem_end, PAGE_SIZE);

    uint64_t flags = VM_FIXED;
    if (pheader->p_flags & PF_R) flags |= VM_READ;
    if (pheader->p_flags & PF_W) flags |= VM_WRITE;
    if (pheader->p_flags & PF_X) flags |= VM_EXEC;

    int errno;

    if (filesz > 0) {
        uint64_t map_size = file_end_page - start_page;

        task->vmm->mmap(start_page, map_size, flags | VM_WRITE, node, file_start, errno);

        if (memsz > filesz) {
            uint64_t tail_zero_size = file_end_page - file_end;
            if (tail_zero_size > (memsz - filesz)) {
                tail_zero_size = memsz - filesz;
            }

            if (tail_zero_size > 0) {
                
                uint64_t overlap_page_start = file_end_page - PAGE_SIZE;
                uint64_t overlap_file_offset = file_start + (overlap_page_start - start_page);
                uint64_t bytes_from_file = file_end - overlap_page_start;
                
                uint8_t *temp_page = new uint8_t[PAGE_SIZE]();
                
                if (bytes_from_file > 0) {
                    node->read(temp_page, bytes_from_file, overlap_file_offset);
                }
                
                task->write_to_userspace((void*)overlap_page_start, temp_page, PAGE_SIZE);
                delete[] temp_page;
            }
        }

        task->vmm->mprotect(start_page, map_size, flags);
    }

    if (mem_end_page > file_end_page) {
        uint64_t anon_size = mem_end_page - file_end_page;
        task->vmm->mmap(file_end_page, anon_size, VM_FIXED | VM_ANON | VM_WRITE | VM_READ, nullptr, 0, errno);
    }

    if (task->vmm->initial_brk < mem_end_page) {
        task->vmm->initial_brk = task->vmm->current_brk = mem_end_page;
    }
}

int load_elf(task_t *task, vnode_t *node, elf64_ehdr *header, int argc, char *argv[], const char* envp[], const char *exec_path){
    char parent_path[512];
    split_path(exec_path, parent_path, task->name);

    uint64_t exec_base = (header->e_type == 3 /* ET_DYN */) ? 0x400000 : 0;

    // Load Program Headers
    program_header64 *phdrs = new program_header64[header->e_phnum];
    node->read(phdrs, sizeof(program_header64) * header->e_phnum, header->e_phoff);

    bool interpreter_found = false;
    char interp_path[256];

    uint64_t phdr_vaddr = 0;

    for (int i = 0; i < header->e_phnum; i++) {
        if (phdrs[i].p_type == PT_LOAD) {
            load_pheader(task, node, &phdrs[i], exec_base);
        } else if (phdrs[i].p_type == PT_INTERP) {
            interpreter_found = true;
            node->read(interp_path, phdrs[i].p_filesz, phdrs[i].p_offset);
            interp_path[phdrs[i].p_filesz] = '\0'; // Ensure null-termination!
        } else if (phdrs[i].p_type == PT_PHDR) {
            phdr_vaddr = exec_base + phdrs[i].p_vaddr;
        }
    }
    delete[] phdrs;

    uint64_t entry_point = exec_base + header->e_entry;

    // Handle Interpreter (ld-linux.so)
    if (interpreter_found){
        vnode_t *interpreter = vfs::resolve_path(interp_path);
        if (!interpreter) return -ENOENT;

        elf64_ehdr iheader;
        interpreter->read(&iheader, sizeof(elf64_ehdr), 0);

        if (!verify_header(&iheader)) {
            interpreter->close();
            return -ENOEXEC;
        }

        uint64_t base = 0x100000000000;
        entry_point = base + iheader.e_entry;

        program_header64 *iphdrs = new program_header64[iheader.e_phnum];
        interpreter->read(iphdrs, sizeof(program_header64) * iheader.e_phnum, iheader.e_phoff);

        for (int i = 0; i < iheader.e_phnum; i++) {
            if (iphdrs[i].p_type == PT_LOAD) {
                load_pheader(task, interpreter, &iphdrs[i], base);
            }
        }
        delete[] iphdrs;
        interpreter->close();
    }

    
    // AT_RANDOM bytes
    __registers_t regs;
    memset(&regs, 0, sizeof(regs));

    uint8_t random_bytes[16];
    for (int i = 0; i < 16; i++) random_bytes[i] = random(UINT8_MAX);

    regs.rsp = task->userspace_stack;
    
    regs.rsp -= 16;
    task->write_to_userspace((void*)regs.rsp, random_bytes, 16);
    uint64_t at_random_ptr = regs.rsp;

    int path_len = strlen(exec_path) + 1;
    regs.rsp -= path_len;
    task->write_to_userspace((void*)regs.rsp, (void*)exec_path, path_len);
    uint64_t at_execfn_ptr = regs.rsp;

    auxv_t auxv_entries[] = {
        {AT_HWCAP, get_hwcap_x86()},
        {AT_PAGESZ, 0x1000},
        {AT_PHDR, phdr_vaddr},
        {AT_PHENT, header->e_phentsize},
        {AT_PHNUM, header->e_phnum},
        {AT_BASE, interpreter_found ? 0x100000000000 : 0},
        {AT_FLAGS, 0},
        {AT_ENTRY, exec_base + header->e_entry},
        {AT_UID, (uint64_t)task->ruid},
        {AT_EUID, (uint64_t)task->euid},
        {AT_GID, (uint64_t)task->rgid},
        {AT_EGID, (uint64_t)task->egid},
        {AT_SECURE, 0},
        {AT_RANDOM, at_random_ptr},
        {AT_EXECFN, at_execfn_ptr},
        {AT_NULL, 0}
    };
    
    setup_stack(task, &regs, argc, argv, (char**)envp, auxv_entries);

    regs.rip = entry_point;
    
    // If we are writing to the current task, ensure the scheduler doesnt overwrite out registers (kexecve)
    if (task == task_scheduler::get_current_task()) disable_interrupts();
    task->registers = regs;
    
    return 0;
}

namespace task_scheduler {
    extern void __run_task(task_t *task);
}
#include <kstdio.h>

int kexecve(const char* pathname, int argc, char* argv[], const char* envp[]){
    disable_interrupts();

    int errno = 0;
    vnode_t *file = vfs::resolve_path(pathname, MAY_EXEC, errno);
    if (errno < 0) return errno;

    elf64_ehdr header;
    if (file->read(&header, sizeof(elf64_ehdr), 0) < sizeof(elf64_ehdr) || !verify_header(&header)) {
        file->close();
        return -ENOEXEC;
    }

    task_t *self = task_scheduler::get_current_task();

    asm ("mov %0, %%cr3" :: "r" (global_ptm_cr3));
    self->vmm->close();
    self->vmm = new mm_struct_t();
    
    // Map the new stack
    self->userspace_stack = (uint64_t)self->vmm->mmap(
        0x7FFFFFFF000 - DEFAULT_STACK_SIZE, 
        DEFAULT_STACK_SIZE, 
        VM_WRITE,
        nullptr, 0, errno
    ) + DEFAULT_STACK_SIZE;

    fd_table_t *newtb = self->fd_table->clone(true);
    self->fd_table->close();
    self->fd_table = newtb;

    memset(self->signal_actions, 0, sizeof(self->signal_actions));
    self->pending_signals = 0; 
    self->fs_pointer = 0;

    load_elf(self, file, &header, argc, argv, envp, pathname);

    file->close();

    self->current_state = NOT_STARTED;
    // Boot the new program
    task_scheduler::__run_task(self);
    __builtin_unreachable();
}
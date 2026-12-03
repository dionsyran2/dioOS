#include <kernel.h>
#include <limine.h>
#include <local.h>
#include <task_scheduler/cpu.h>

/* LIMINE */
/* Set the base revision */
__attribute__((used, section(".limine_requests")))
volatile LIMINE_BASE_REVISION(3);


/* KERNEL */
void main(){
    if (LIMINE_BASE_REVISION_SUPPORTED == false) {
        while(1) __asm__ __volatile__ ("cli; hlt");
    }

    if (framebuffer_request.response == NULL
     || framebuffer_request.response->framebuffer_count < 1) {
        //serialf("\e[0;31mNo framebuffer available\e[0m\n");
    }
    
    init_kernel();

    sched_cpu_t *core = task_scheduler::get_current_cpu();
    core->disable_scheduling = false;
    while(1);
}
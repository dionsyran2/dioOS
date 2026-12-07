#include <drivers/storage/nvme/nvme.h>
#include <drivers/storage/nvme/nvme_commands.h>
#include <drivers/timers/common.h>
#include <kerrno.h>
#include <kstdio.h>
#include <cstr.h>
#include <math.h>
#include <CONFIG.h>
#include <vfs/vfs.h>
#include <drivers/filesystems/devfs/devfs.h>
#include <local.h>
#include <task_scheduler/task_scheduler.h>
#include <drivers/partitioning/common.h>

extern int local_cpu_cnt;

int nvme_driver_count = 0; // Used for node creation (nvme0, nvme1, ...)

// Lock-protected free-list of reusable 4KB PRP list pages to avoid GlobalAllocator round-trips
static spinlock_t prp_pool_lock = 0;
static void *prp_page_pool[128];
static int prp_page_pool_count = 0;

static inline uint64_t *alloc_prp_page() {
    uint64_t rflags = spin_lock(&prp_pool_lock);
    if (prp_page_pool_count > 0) {
        uint64_t *page = (uint64_t *)prp_page_pool[--prp_page_pool_count];
        spin_unlock(&prp_pool_lock, rflags);
        return page;
    }
    spin_unlock(&prp_pool_lock, rflags);
    return (uint64_t *)GlobalAllocator.RequestPage();
}

static inline void free_prp_page(void *page) {
    uint64_t rflags = spin_lock(&prp_pool_lock);
    if (prp_page_pool_count < 128) {
        prp_page_pool[prp_page_pool_count++] = page;
        spin_unlock(&prp_pool_lock, rflags);
        return;
    }
    spin_unlock(&prp_pool_lock, rflags);
    GlobalAllocator.FreePage(page);
}

bool __nvme_driver_t_supports_device(pci_device_t* device) {
    if (device->header->class_code == 1 && device->header->subclass == 8) return true;
    return false;
}

base_driver_t* __create_nvme_driver_t_instance(pci_device_t* device) {
    return (base_driver_t*)(new drivers::nvme_driver_t(device));
}

DEFINE_DRIVER(nvme_driver_class) = {
    .name = "NVME driver",
    .supports_device = __nvme_driver_t_supports_device,
    .create_instance = __create_nvme_driver_t_instance
};

devfs_ops_t nvme_file_operations = {};

void nvme_irq_handler(void *ctx) {
    drivers::nvme_driver_t *drv = (drivers::nvme_driver_t*)ctx;
    drv->handle_interrupt();
}

namespace drivers {
    uint32_t nvme_driver_t::_read_register(uint32_t register_offset) {
        volatile uint32_t* reg = (volatile uint32_t*)(this->base_address + register_offset);
        return *reg;
    }

    uint64_t nvme_driver_t::_read_registerq(uint32_t register_offset) {
        volatile uint64_t* reg = (volatile uint64_t*)(this->base_address + register_offset);
        return *reg;
    }

    void nvme_driver_t::_write_register(uint32_t register_offset, uint32_t value) {
        volatile uint32_t* reg = (volatile uint32_t*)(this->base_address + register_offset);
        *reg = value;
    }

    void nvme_driver_t::_write_registerq(uint32_t register_offset, uint64_t value) {
        volatile uint64_t* reg = (volatile uint64_t*)(this->base_address + register_offset);
        *reg = value;
    }

    void nvme_driver_t::_log_caps() {
        #ifdef NVME_LOGGING
        kprintf("---------- NVME Capabilities ----------\n");
        kprintf("Max queue entries: %d\n", caps.bits.max_queue_entries_supported);
        kprintf("Contiguous queues required: %d\n", caps.bits.contiguous_queues_required);
        kprintf("Arbitration mechanism supported: %d\n", caps.bits.arbitration_mechanism_supported);
        kprintf("Timeout: %d ms\n", caps.bits.timeout * 500);
        kprintf("Doorbell stride: %d\n", caps.bits.doorbell_stride);
        kprintf("NVM subsystem reset supported: %d\n", caps.bits.nvm_subsystem_reset_supported);
        kprintf("Command sets supported: %s %s\n",
            caps.bits.command_sets_supported & NVME_CAPS_SET_ADMIN ? "Admin" : "",
            caps.bits.command_sets_supported & NVME_CAPS_SET_NVM   ? "NVM" : ""
        );
        kprintf("Boot partition support: %d\n", caps.bits.boot_partition_support);
        kprintf("Controller power scope: %d\n", caps.bits.controller_power_scope);
        kprintf("Memory page size min: %d\n", this->min_page_size);
        kprintf("Memory page size max: %d\n", this->max_page_size);
        kprintf("Persistant memory region supported: %d\n", caps.bits.persistant_memory_region_supported);
        kprintf("Controller memory buffer supported: %d\n", caps.bits.controller_memory_buffer_supported);
        kprintf("NVM subsystem shutdown supported: %d\n", caps.bits.nvm_subsystem_shutdown_supported);
        kprintf("Controller ready with media support: %d\n\n", caps.bits.controller_ready_with_media_support);
        #endif
    }

    void nvme_driver_t::_log_controller_status() {
        #ifdef NVME_LOGGING
        uint32_t csts = _read_register(NVME_CSTS_REG);

        kprintf("---------- NVME Status ----------\n");
        kprintf("Ready: %d\n", csts & NVME_CSTS_RDY ? 1 : 0);
        kprintf("Fatal: %d\n", csts & NVME_CSTS_CFS ? 1 : 0);
        kprintf("Shutdown status: %d\n", (csts & NVME_CSTS_SHST) >> 2);
        kprintf("NVM subsystem reset: %d\n", csts & NVME_CSTS_NSSRO ? 1 : 0);
        kprintf("Processing Paused: %d\n\n", csts & NVME_CSTS_PP ? 1 : 0);
        #endif
    }

    bool nvme_driver_t::init_device() {
        uint64_t cmd = this->device_header->Header.command;
        cmd |= PCI_CMD_BUS_MASTER | PCI_CMD_MEMORY; // Enable bus mastering & memory space
        cmd |= PCI_CMD_INTERRUPT_DISABLE;           // Disable legacy INTx (MSI/MSI-X used)
        this->device_header->Header.command = cmd;

        this->base_address = pci::get_device_bar(this->device->header, 0);

        caps.raw = _read_registerq(NVME_CAP_REG);
        this->min_page_size = 1 << (12 + caps.bits.memory_page_size_min);
        this->max_page_size = 1 << (12 + caps.bits.memory_page_size_max);

        _log_caps();

        _disable_controller();
        _setup_interrupts();
        _create_admin_queues();

        this->nvme_driver_id = __atomic_fetch_add(&nvme_driver_count, 1, __ATOMIC_SEQ_CST);

        stringf(this->node_name, sizeof(this->node_name), "/nvme%d", this->nvme_driver_id);
        devfs::mknod(this->node_name, 0766 | S_IFBLK, &nvme_file_operations, this);

        kprintf("\e[0;32m[NVMe]\e[0m Driver initialized successfully!\n");
        return true;
    }

    bool nvme_driver_t::start_device() {
        _enable_controller();
        _log_controller_status();

        _identify_controller();
        _request_io_queues();
        _create_io_queues();
        _initialize_namespaces();

        return true;
    }

    bool nvme_driver_t::shutdown_device() {
        _disable_controller();
        return true;
    }

    bool nvme_driver_t::_disable_controller() {
        uint32_t csts = _read_register(NVME_CSTS_REG);
        uint32_t cc = _read_register(NVME_CC_REG);

        cc &= ~NVME_CC_EN;
        _write_register(NVME_CC_REG, cc);

        uint64_t timeout = caps.bits.timeout * 500;
        while (csts & NVME_CSTS_RDY) {
            Sleep(10);
            timeout -= 10;
            csts = _read_register(NVME_CSTS_REG);
            if (timeout == 0) break;
        }

        csts = _read_register(NVME_CSTS_REG);
        return (csts & NVME_CSTS_RDY) == 0;
    }

    bool nvme_driver_t::_enable_controller() {
        uint32_t csts = _read_register(NVME_CSTS_REG);
        uint32_t cc = _read_register(NVME_CC_REG);

        cc |= NVME_CC_EN;
        _write_register(NVME_CC_REG, cc);

        uint64_t timeout = caps.bits.timeout * 500;
        while ((csts & NVME_CSTS_RDY) == 0) {
            Sleep(10);
            timeout -= 10;
            csts = _read_register(NVME_CSTS_REG);
            if (timeout == 0) break;
        }

        csts = _read_register(NVME_CSTS_REG);
        return (csts & NVME_CSTS_RDY) != 0;
    }

    bool nvme_driver_t::_request_io_queues() {
        nvme_submission_entry_t entry;
        memset(&entry, 0, sizeof(entry));

        entry.command = 0x09;         // NVME_ADMIN_CMD_SET_FEATURES
        entry.cmd_specific[0] = 0x07; // FID = Number of Queues

        uint32_t requested = local_cpu_cnt;
        entry.cmd_specific[1] = ((requested - 1) << 16) | (requested - 1);

        uint32_t cdw0_result = 0;
        int status = _send_admin_command(&entry, &cdw0_result);

        if (status != 0) {
            kprintf("[NVMe] Set Features (Queues) failed with status: %d\n", status);
            return false;
        }

        uint16_t allocated_sqs = (cdw0_result & 0xFFFF) + 1;
        uint16_t allocated_cqs = ((cdw0_result >> 16) & 0xFFFF) + 1;

        int hardware_max_pairs = min((int)allocated_sqs, (int)allocated_cqs);
        io_queue_count = min((int)local_cpu_cnt, hardware_max_pairs);

        kprintf("[NVMe] Requested %d queues, controller granted SQs: %d, CQs: %d (Using %d Pairs)\n", requested, allocated_sqs, allocated_cqs, io_queue_count);

        return true;
    }

    bool nvme_driver_t::_create_io_queues() {
        this->io_queues = new nvme_queue_set[io_queue_count];

        for (int i = 0; i < io_queue_count; i++) {
            nvme_queue_set* io_q = &io_queues[i];
            memset(io_q, 0, sizeof(nvme_queue_set));

            io_q->submission_queue = (nvme_submission_entry_t*)GlobalAllocator.RequestPage();
            io_q->completion_queue = (nvme_completion_entry_t*)GlobalAllocator.RequestPage();

            uint64_t sq_phys = virtual_to_physical((uint64_t)io_q->submission_queue);
            uint64_t cq_phys = virtual_to_physical((uint64_t)io_q->completion_queue);

            memset(io_q->submission_queue, 0, PAGE_SIZE);
            memset(io_q->completion_queue, 0, PAGE_SIZE);

            io_q->submission_queue_size = PAGE_SIZE / sizeof(nvme_submission_entry_t);
            io_q->completion_queue_size = PAGE_SIZE / sizeof(nvme_completion_entry_t);

            io_q->waiting_tasks = new task_t*[io_q->submission_queue_size + 1];
            io_q->command_status = new uint16_t[io_q->submission_queue_size + 1];
            io_q->command_specific = new uint32_t[io_q->submission_queue_size + 1];

            memset(io_q->waiting_tasks, 0, (io_q->submission_queue_size + 1) * sizeof(task_t*));
            for (uint32_t j = 0; j <= io_q->submission_queue_size; j++) {
                io_q->command_status[j] = 0xFFFF;
            }

            io_q->submission_queue_tail = 0;
            io_q->completion_queue_head = 0;
            io_q->completion_queue_phase = 1;
            io_q->queue_id = i + 1;
            io_q->command_id = 0;

            nvme_submission_entry_t create_cq_cmd;
            memset(&create_cq_cmd, 0, sizeof(create_cq_cmd));

            create_cq_cmd.command = NVME_ADMIN_CMD_CREATE_CQ;
            create_cq_cmd.data_pointers[0] = cq_phys;
            create_cq_cmd.cmd_specific[0] = (io_q->completion_queue_size - 1) << 16 | (i + 1);

            uint16_t interrupt_vector = 0;
            if (this->allocated_irqs > 1) {
                interrupt_vector = 1 + (i % (this->allocated_irqs - 1));
            }
            create_cq_cmd.cmd_specific[1] = (interrupt_vector << 16) | 3;

            int ret = _send_admin_command(&create_cq_cmd);
            if (ret != 0) {
                kprintf("NVMe: Failed to create I/O CQ %d. Status code: 0x%x\n", i + 1, ret);
                return false;
            }

            nvme_submission_entry_t create_sq_cmd;
            memset(&create_sq_cmd, 0, sizeof(create_sq_cmd));

            create_sq_cmd.command = NVME_ADMIN_CMD_CREATE_SQ;
            create_sq_cmd.data_pointers[0] = sq_phys;
            create_sq_cmd.cmd_specific[0] = (io_q->submission_queue_size - 1) << 16 | (i + 1);
            create_sq_cmd.cmd_specific[1] = ((i + 1) << 16) | 1;

            ret = _send_admin_command(&create_sq_cmd);
            if (ret != 0) {
                kprintf("NVMe: Failed to create I/O SQ %d. Status code: 0x%x\n", i + 1, ret);
                return false;
            }
        }

        return true;
    }

    void nvme_driver_t::_create_admin_queues() {
        nvme_aqa_t queue_attributes;
        queue_attributes.raw = 0;

        this->admin_queue.submission_queue = (nvme_submission_entry_t*)GlobalAllocator.RequestPage();
        uint64_t submission_queue_physical = virtual_to_physical((uint64_t)this->admin_queue.submission_queue);
        memset(this->admin_queue.submission_queue, 0, PAGE_SIZE);

        this->admin_queue.submission_queue_size = (PAGE_SIZE / sizeof(nvme_submission_entry_t));
        queue_attributes.bits.asq_depth = admin_queue.submission_queue_size - 1;

        this->admin_queue.completion_queue = (nvme_completion_entry_t*)GlobalAllocator.RequestPage();
        uint64_t completion_queue_physical = virtual_to_physical((uint64_t)this->admin_queue.completion_queue);
        memset(this->admin_queue.completion_queue, 0, PAGE_SIZE);

        this->admin_queue.completion_queue_size = (PAGE_SIZE / sizeof(nvme_completion_entry_t));
        queue_attributes.bits.acq_depth = this->admin_queue.completion_queue_size - 1;

        this->admin_queue.waiting_tasks = new task_t*[this->admin_queue.submission_queue_size];
        this->admin_queue.command_status = new uint16_t[this->admin_queue.submission_queue_size];
        this->admin_queue.command_specific = new uint32_t[this->admin_queue.submission_queue_size];

        memset(this->admin_queue.waiting_tasks, 0, this->admin_queue.submission_queue_size * sizeof(task_t*));
        for (uint32_t i = 0; i < this->admin_queue.submission_queue_size; i++) {
            this->admin_queue.command_status[i] = 0xFFFF;
        }

        _write_register(NVME_AQA_REG, queue_attributes.raw);
        _write_registerq(NVME_ASQ_REG, submission_queue_physical);
        _write_registerq(NVME_ACQ_REG, completion_queue_physical);

        uint32_t cc = NVME_CC_COMMAND_SET_NVM;
        cc |= NVME_CC_IO_SQES(log2(sizeof(nvme_submission_entry_t)));
        cc |= NVME_CC_IO_CQES(log2(sizeof(nvme_completion_entry_t)));

        _write_register(NVME_CC_REG, cc);

        this->admin_queue.submission_queue_tail = 0;
        this->admin_queue.completion_queue_head = 0;
        this->admin_queue.completion_queue_phase = 1;
    }

    void nvme_driver_t::_setup_interrupts() {
        int requested = local_cpu_cnt + 1; // 1 Admin + N IO

        this->allocated_irqs = this->device->allocate_interrupts(requested);
        if (this->allocated_irqs == 0) {
            kprintf("[NVMe] Could not allocate any interrupts!\n");
            return;
        }

        this->device->register_interrupt_handler(0, nvme_irq_handler, this, 0);

        for (int i = 0; i < this->allocated_irqs - 1; i++) {
            int vector_index = i + 1;
            this->device->register_interrupt_handler(vector_index, nvme_irq_handler, this, i);
        }
    }

    int nvme_driver_t::_submit_and_wait(nvme_queue_set *queue, uint16_t doorbell_qid, nvme_submission_entry_t *entry, uint32_t *result_cdw0) {
        task_t *self = task_scheduler::get_current_task();

        queue->submission_lock.lock();

        uint16_t cmd_id = queue->submission_queue_tail;
        uint16_t next_tail = (cmd_id + 1) % queue->submission_queue_size;

        while (__atomic_load_n(&queue->waiting_tasks[cmd_id], __ATOMIC_ACQUIRE) != nullptr ||
               __atomic_load_n(&queue->waiting_tasks[next_tail], __ATOMIC_ACQUIRE) != nullptr) {
            queue->submission_lock.unlock();
            task_scheduler::yield(IO);
            queue->submission_lock.lock();

            cmd_id = queue->submission_queue_tail;
            next_tail = (cmd_id + 1) % queue->submission_queue_size;
        }

        entry->command &= 0xFF;
        entry->command |= (cmd_id << 16);

        // x86_64 PCIe DMA is cache-coherent; sfence orders the SQ write before the MMIO doorbell
        memcpy(&queue->submission_queue[cmd_id], entry, sizeof(nvme_submission_entry_t));
        asm volatile("sfence" ::: "memory");

        queue->submission_queue_tail = next_tail;

        // Publish slot ownership lock-free before ringing the doorbell
        queue->command_specific[cmd_id] = 0;
        __atomic_store_n(&queue->command_status[cmd_id], 0xFFFF, __ATOMIC_RELAXED);
        __atomic_store_n(&queue->waiting_tasks[cmd_id], self, __ATOMIC_RELEASE);

        self->prepare_sleep();

        _write_register(NVME_SQTDBL(doorbell_qid, caps.bits.doorbell_stride), queue->submission_queue_tail);
        queue->submission_lock.unlock();

        // Fast-path hybrid poll (~10-20 us): avoids a full context switch + scheduler
        // timer-tick wait when the NVMe controller completes the request immediately.
        uint16_t status = 0xFFFF;
        for (int spin = 0; spin < 2000; spin++) {
            status = __atomic_load_n(&queue->command_status[cmd_id], __ATOMIC_ACQUIRE);
            if (status != 0xFFFF) {
                self->cancel_sleep();
                uint32_t cmd_specific = queue->command_specific[cmd_id];
                __atomic_store_n(&queue->waiting_tasks[cmd_id], nullptr, __ATOMIC_RELEASE);
                if (result_cdw0) *result_cdw0 = cmd_specific;
                return status;
            }
            asm volatile("pause" ::: "memory");
        }

        // Slow-path: sleep until the NVMe interrupt calls unblock(0)
        while (true) {
            status = __atomic_load_n(&queue->command_status[cmd_id], __ATOMIC_ACQUIRE);
            if (status != 0xFFFF) {
                self->cancel_sleep();
                break;
            }

            self->commit_sleep(IO, 0);
            self->prepare_sleep();
        }

        uint32_t cmd_specific = queue->command_specific[cmd_id];
        __atomic_store_n(&queue->waiting_tasks[cmd_id], nullptr, __ATOMIC_RELEASE);

        if (result_cdw0) *result_cdw0 = cmd_specific;
        return status;
    }

    int nvme_driver_t::_send_admin_command(nvme_submission_entry_t *entry, uint32_t *result_cdw0) {
        return _submit_and_wait(&this->admin_queue, 0, entry, result_cdw0);
    }

    int nvme_driver_t::_send_io_command(nvme_submission_entry_t *entry) {
        cpu_local_data *cpu = get_cpu_local_data();
        nvme_queue_set *io_queue = &this->io_queues[cpu->cpu_id % this->io_queue_count];
        return _submit_and_wait(io_queue, io_queue->queue_id, entry, nullptr);
    }

    void nvme_driver_t::_intr_check_admin() {
        this->admin_queue.completion_lock.lock();
        bool processed = false;

        while (true) {
            volatile nvme_completion_entry_t* cqe = &this->admin_queue.completion_queue[this->admin_queue.completion_queue_head];
            uint8_t p = cqe->phase_status & 1;

            if (p != this->admin_queue.completion_queue_phase) {
                break;
            }

            processed = true;

            this->admin_queue.completion_queue_head++;
            if (this->admin_queue.completion_queue_head >= this->admin_queue.completion_queue_size) {
                this->admin_queue.completion_queue_head = 0;
                this->admin_queue.completion_queue_phase = !this->admin_queue.completion_queue_phase;
            }

            uint16_t status = (uint16_t)(cqe->phase_status >> 1);
            uint16_t cmd_id = cqe->command_identifier;
            uint32_t cmd_specific = cqe->command_specific;

            this->admin_queue.command_specific[cmd_id] = cmd_specific;
            __atomic_store_n(&this->admin_queue.command_status[cmd_id], status, __ATOMIC_RELEASE);

            task_t *waiter = __atomic_load_n(&this->admin_queue.waiting_tasks[cmd_id], __ATOMIC_ACQUIRE);
            if (waiter) {
                waiter->unblock(0);
            }
        }

        // Batch CQ doorbell update to 1 MMIO write per interrupt
        if (processed) {
            _write_register(NVME_CQHDBL(0, caps.bits.doorbell_stride), this->admin_queue.completion_queue_head);
        }

        this->admin_queue.completion_lock.unlock();
    }

    void nvme_driver_t::_intr_check_queue(nvme_queue_set *queue_set) {
        if (!queue_set || !queue_set->completion_queue) return;

        queue_set->completion_lock.lock();
        bool processed = false;

        while (true) {
            volatile nvme_completion_entry_t* cqe = &queue_set->completion_queue[queue_set->completion_queue_head];
            uint8_t p = cqe->phase_status & 1;

            if (p != queue_set->completion_queue_phase) {
                break;
            }

            processed = true;

            queue_set->completion_queue_head++;
            if (queue_set->completion_queue_head >= queue_set->completion_queue_size) {
                queue_set->completion_queue_head = 0;
                queue_set->completion_queue_phase = !queue_set->completion_queue_phase;
            }

            uint16_t status = (uint16_t)(cqe->phase_status >> 1);
            uint16_t cmd_id = cqe->command_identifier;
            uint32_t cmd_specific = cqe->command_specific;

            queue_set->command_specific[cmd_id] = cmd_specific;
            __atomic_store_n(&queue_set->command_status[cmd_id], status, __ATOMIC_RELEASE);

            task_t *waiter = __atomic_load_n(&queue_set->waiting_tasks[cmd_id], __ATOMIC_ACQUIRE);
            if (waiter) {
                waiter->unblock(0);
            }
        }

        // Batch CQ doorbell update to 1 MMIO write per interrupt
        if (processed) {
            _write_register(NVME_CQHDBL(queue_set->queue_id, caps.bits.doorbell_stride), queue_set->completion_queue_head);
        }

        queue_set->completion_lock.unlock();
    }

    void nvme_driver_t::handle_interrupt() {
        cpu_local_data *local = get_cpu_local_data();
        int cpu = local->cpu_id;

        if (cpu == 0) {
            this->_intr_check_admin();
        }

        if (!this->io_queue_count) return;

        if (this->allocated_irqs > 1) {
            this->_intr_check_queue(&this->io_queues[cpu % this->io_queue_count]);
        } else {
            for (int queue = 0; queue < this->io_queue_count; queue++) {
                this->_intr_check_queue(&this->io_queues[queue]);
            }
        }
    }

    void nvme_driver_t::_identify_controller() {
        nvme_identify_controller_t* response = (nvme_identify_controller_t*)GlobalAllocator.RequestPage();

        nvme_submission_entry_t entry;
        memset(&entry, 0, sizeof(entry));

        entry.command = NVME_ADMIN_CMD_IDENTIFY;
        entry.data_pointers[0] = virtual_to_physical((uint64_t)response);
        entry.cmd_specific[0] = NVME_ADMIN_IDENTIFY_PARAM_CONTROLLER;

        int ret = _send_admin_command(&entry);

        if (ret != 0) {
            kprintf("\e[0;31m[NVMe]\e[0m Identify(Controller) command failed with status: %d\n", ret);
            goto cleanup;
        }

        memcpy(this->serial_number, response->serial_number, 24);
        this->serial_number[24] = '\0';

        memcpy(this->model_name, response->model_number, 40);
        this->model_name[40] = '\0';

        // Per NVMe spec, MDTS == 0 means unlimited transfer size (cap at 1 MB)
        if (response->mdts == 0) {
            this->max_data_transfer_size = 1024 * 1024;
        } else {
            this->max_data_transfer_size = (1U << (12 + response->mdts));
        }

        kprintf("[NVMe] Serial Number: %s\n", this->serial_number);
        kprintf("[NVMe] Model Number: %s\n", this->model_name);
        kprintf("[NVMe] Max data transfer size: %d\n", this->max_data_transfer_size);
    cleanup:
        GlobalAllocator.FreePage(response);
    }

    int nvme_driver_t::_identify_namespace(int identifier, void* buffer) {
        nvme_submission_entry_t entry;
        memset(&entry, 0, sizeof(entry));

        entry.command = NVME_ADMIN_CMD_IDENTIFY;
        entry.data_pointers[0] = virtual_to_physical((uint64_t)buffer);
        entry.cmd_specific[0] = NVME_ADMIN_IDENTIFY_PARAM_NS;
        entry.namespace_identifier = identifier;

        return _send_admin_command(&entry);
    }

    void nvme_driver_t::_initialize_namespaces() {
        volatile uint32_t* response = (volatile uint32_t*)GlobalAllocator.RequestPage();

        nvme_submission_entry_t entry;
        memset(&entry, 0, sizeof(entry));

        entry.command = NVME_ADMIN_CMD_IDENTIFY;
        entry.data_pointers[0] = virtual_to_physical((uint64_t)response);
        entry.cmd_specific[0] = NVME_ADMIN_IDENTIFY_PARAM_NSLIST;

        int ret = _send_admin_command(&entry);
        if (ret != 0) {
            kprintf("\e[0;31m[NVMe]\e[0m Identify(Namespace List) command failed with status: %d\n", ret);
            goto cleanup;
        }

        for (volatile uint32_t* ns = response; *ns != 0; ns++) {
            nvme_namespace_t* nvme_namespace = new nvme_namespace_t(*ns, this);
            nvme_namespace->next = nullptr;

            if (this->namespace_list == nullptr) {
                this->namespace_list = nvme_namespace;
            } else {
                this->last_namespace_entry->next = nvme_namespace;
            }

            this->last_namespace_entry = nvme_namespace;
        }

    cleanup:
        GlobalAllocator.FreePage((void*)response);
    }

    nvme_driver_t::nvme_driver_t(pci_device_t* device) : base_driver_t(device) {
        this->device_header = (pci::PCIHeader0*)device->header;
        this->namespace_list = nullptr;
    }

    nvme_driver_t::~nvme_driver_t() {}

    int nvme_ns_vnode_read(void *context, void *out, size_t length, size_t offset) {
        nvme_namespace_t* ns = (nvme_namespace_t*)context;
        if (ns == nullptr) return -EFAULT;
        if (length == 0) return 0;

        uint64_t byte_offset = offset % ns->lba_size;
        uint64_t start_lba = offset / ns->lba_size;
        uint64_t total_mem = ROUND_UP(length + byte_offset, ns->lba_size);
        uint64_t lba_count = total_mem / ns->lba_size;

        if (start_lba > ns->amount_of_lbas || (start_lba + lba_count) > ns->amount_of_lbas) return EOF;

        uint64_t pages = DIV_ROUND_UP(ROUND_UP(total_mem, ns->min_page_size), PAGE_SIZE);
        void* buffer = (pages == 1) ? alloc_prp_page() : GlobalAllocator.RequestPages(pages);
        if (!buffer) return -ENOMEM;

        bool ret = ns->read(start_lba, lba_count, buffer);
        if (ret) {
            memcpy(out, (uint8_t*)buffer + byte_offset, length);
        }

        if (pages == 1) {
            free_prp_page(buffer);
        } else {
            GlobalAllocator.FreePages(buffer, pages);
        }
        return ret ? (int)length : -EIO;
    }

    int nvme_ns_vnode_write(void *context, const void *input, size_t length, size_t offset) {
        nvme_namespace_t* ns = (nvme_namespace_t*)context;
        if (ns == nullptr) return -EFAULT;
        if (length == 0) return 0;

        uint64_t byte_offset = offset % ns->lba_size;
        uint64_t start_lba = offset / ns->lba_size;
        uint64_t total_mem = ROUND_UP(length + byte_offset, ns->lba_size);
        uint64_t lba_count = total_mem / ns->lba_size;

        if (start_lba > ns->amount_of_lbas || (start_lba + lba_count) > ns->amount_of_lbas) return EOF;

        uint64_t pages = DIV_ROUND_UP(ROUND_UP(total_mem, ns->min_page_size), PAGE_SIZE);
        void* buffer = (pages == 1) ? alloc_prp_page() : GlobalAllocator.RequestPages(pages);
        if (!buffer) return -ENOMEM;

        bool ret = false;
        bool exact_overwrite = (byte_offset == 0) && (length == total_mem);

        if (!exact_overwrite) {
            ret = ns->read(start_lba, lba_count, buffer);
            if (!ret) goto cleanup;
        }

        memcpy((uint8_t*)buffer + byte_offset, input, length);
        ret = ns->write(start_lba, lba_count, buffer);

    cleanup:
        if (pages == 1) {
            free_prp_page(buffer);
        } else {
            GlobalAllocator.FreePages(buffer, pages);
        }
        return ret ? (int)length : -EIO;
    }

    devfs_ops_t nvme_namespace_operations = {
        .read = nvme_ns_vnode_read,
        .write = nvme_ns_vnode_write
    };

    nvme_namespace_t::nvme_namespace_t(int identifier, nvme_driver_t* driver) {
        this->identifier = identifier;
        this->driver = driver;

        this->min_page_size = driver->min_page_size;
        this->max_page_size = driver->max_page_size;
        this->max_data_transfer_size = driver->max_data_transfer_size;

        nvme_identify_ns_t* response = (nvme_identify_ns_t*)GlobalAllocator.RequestPage();

        int ret = driver->_identify_namespace(identifier, response);
        if (ret != 0) {
            kprintf("\e[0;31m[NVMe]\e[0m Identify(Namespace %d) command failed with status: %d\n", identifier, ret);
            GlobalAllocator.FreePage(response);
            return;
        }

        uint8_t format_index = response->formatted_lba_size & 0x0F;
        nvme_lba_format_t format = response->lba_formats[format_index];

        this->lba_size = 1ULL << format.lba_data_size;
        this->amount_of_lbas = response->ns_size;
        GlobalAllocator.FreePage(response);

        char pathname[128];
        stringf(pathname, sizeof(pathname), "%sn%d", this->driver->node_name, this->identifier);

        devfs::mknod(pathname, 0766 | S_IFBLK, &nvme_namespace_operations, this);

        vnode_t *node = devfs::resolve_path(pathname);
        if (node) {
            intialize_disk_partitions(node, this->lba_size, pathname, true);
            node->close();
        }
    }

    nvme_namespace_t::~nvme_namespace_t() {}

    bool nvme_namespace_t::create_prps(nvme_submission_entry_t* cmd, void* buffer, size_t size) {
        uintptr_t virt_base = (uintptr_t)buffer;
        uint64_t offset = 0;
        uint64_t page_size = PAGE_SIZE;

        // PRP1
        cmd->data_pointers[0] = virtual_to_physical(virt_base);
        offset += page_size;

        if (size <= page_size) return true;

        // If 1 page (or less) remains, place directly in PRP2
        if (size - offset <= page_size) {
            cmd->data_pointers[1] = virtual_to_physical(virt_base + offset);
            return true;
        }

        uint64_t* last_link_ptr = &cmd->data_pointers[1];
        const uint64_t entries_per_page = page_size / sizeof(uint64_t); // 512

        while (offset < size) {
            uint64_t* page_list = alloc_prp_page();
            if (!page_list) return false;

            *last_link_ptr = virtual_to_physical((uint64_t)page_list);

            uint64_t bytes_remaining = size - offset;
            uint64_t pages_needed = DIV_ROUND_UP(bytes_remaining, page_size);
            uint64_t count = min(pages_needed, entries_per_page - 1);

            for (uint64_t i = 0; i < count; i++) {
                page_list[i] = virtual_to_physical(virt_base + offset);
                offset += min(page_size, (size - offset));
            }

            uint64_t rem = size - offset;
            if (rem <= page_size) {
                if (rem > 0) {
                    page_list[entries_per_page - 1] = virtual_to_physical(virt_base + offset);
                }
                return true;
            }

            last_link_ptr = &page_list[entries_per_page - 1];
        }

        return true;
    }

    void nvme_namespace_t::free_prps(nvme_submission_entry_t* cmd, uint64_t size) {
        uint64_t page_size = PAGE_SIZE;
        if (size <= (page_size * 2)) return;

        uint64_t bytes_processed = page_size;
        uint64_t next_list_phys = cmd->data_pointers[1];
        const uint64_t entries_per_page = page_size / sizeof(uint64_t);

        while (bytes_processed < size) {
            uint64_t* current_list_virt = (uint64_t*)physical_to_virtual(next_list_phys);

            uint64_t bytes_remaining = size - bytes_processed;
            uint64_t pages_remaining = DIV_ROUND_UP(bytes_remaining, page_size);
            bool is_chained = (pages_remaining > entries_per_page);

            uint64_t next_phys_temp = 0;
            if (is_chained) {
                next_phys_temp = current_list_virt[entries_per_page - 1];
                bytes_processed += (entries_per_page - 1) * page_size;
            } else {
                bytes_processed = size;
            }

            free_prp_page(current_list_virt);
            next_list_phys = next_phys_temp;
        }
    }

    bool nvme_namespace_t::read(uint64_t lba_start, uint32_t lba_count, void* buffer) {
        uint8_t* ptr = (uint8_t*)buffer;
        uint32_t chunk_size_in_blocks = this->max_data_transfer_size / this->lba_size;

        while (lba_count > 0) {
            uint32_t chunk_blocks = min(chunk_size_in_blocks, lba_count);
            uint64_t chunk_bytes = chunk_blocks * this->lba_size;

            nvme_submission_entry_t entry;
            memset(&entry, 0, sizeof(nvme_submission_entry_t));

            entry.cmd_specific[0] = (uint32_t)(lba_start & 0xFFFFFFFF);
            entry.cmd_specific[1] = (uint32_t)((lba_start >> 32) & 0xFFFFFFFF);
            entry.cmd_specific[2] = chunk_blocks - 1;

            if (!this->create_prps(&entry, ptr, chunk_bytes)) {
                this->free_prps(&entry, chunk_bytes);
                return false;
            }

            entry.namespace_identifier = this->identifier;
            entry.command = NVME_IO_CMD_READ;

            int ret = driver->_send_io_command(&entry);
            this->free_prps(&entry, chunk_bytes);

            if (ret != 0) return false;

            lba_count -= chunk_blocks;
            lba_start += chunk_blocks;
            ptr += chunk_bytes;
        }
        return true;
    }

    bool nvme_namespace_t::write(uint64_t lba_start, uint32_t lba_count, const void* buffer) {
        uint8_t* ptr = (uint8_t*)buffer;
        uint32_t chunk_size_in_blocks = this->max_data_transfer_size / this->lba_size;

        while (lba_count > 0) {
            uint32_t chunk_blocks = min(chunk_size_in_blocks, lba_count);
            uint64_t chunk_bytes = chunk_blocks * this->lba_size;

            nvme_submission_entry_t entry;
            memset(&entry, 0, sizeof(nvme_submission_entry_t));

            entry.cmd_specific[0] = (uint32_t)(lba_start & 0xFFFFFFFF);
            entry.cmd_specific[1] = (uint32_t)((lba_start >> 32) & 0xFFFFFFFF);
            entry.cmd_specific[2] = chunk_blocks - 1;

            if (!this->create_prps(&entry, (void*)ptr, chunk_bytes)) {
                this->free_prps(&entry, chunk_bytes);
                return false;
            }

            entry.namespace_identifier = this->identifier;
            entry.command = NVME_IO_CMD_WRITE;

            int ret = driver->_send_io_command(&entry);
            this->free_prps(&entry, chunk_bytes);

            if (ret != 0) return false;

            lba_count -= chunk_blocks;
            lba_start += chunk_blocks;
            ptr += chunk_bytes;
        }

        return true;
    }
}
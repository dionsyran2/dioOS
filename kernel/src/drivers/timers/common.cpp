#include <drivers/timers/common.h>
#include <drivers/timers/apic_timer/apic_timer.h>
#include <task_scheduler/task_scheduler.h>
#include <structures/lists/linked_list.h>
#include <drivers/timers/hpet/hpet.h>
#include <drivers/timers/pit/pit.h>
#include <drivers/timers/tsc/tsc.h>
#include <drivers/timers/rtc/rtc.h>
#include <interrupts/interrupts.h>
#include <local.h>
#include <kstdio.h>
#include <kerrno.h>

bool is_hpet_enabled = false;
bool is_pit_enabled = false;

uint64_t current_time = 0;
uint64_t boot_time = 0;
uint64_t time_since_boot = 0;

static kstd::linked_list_t<task_t *> sleep_queue;

void timer_register_sleeper(task_t *task, uint64_t timeout_ms) {
    sleep_queue.lock();

    if (!task->in_sleep_queue) {
        task->block_deadline = (get_monotonic_counter() / 1000000ULL) + timeout_ms;
        sleep_queue.add(task);
        task->in_sleep_queue = true;
    }

    sleep_queue.unlock();
}

void timer_cancel_sleeper(task_t *task) {
    sleep_queue.lock();

    if (task->in_sleep_queue) {
        sleep_queue.remove(task);
        task->in_sleep_queue = false;
    }

    sleep_queue.unlock();
}

void timer_tick_sleepers() {
    uint64_t now = get_monotonic_counter() / 1000000ULL;

    while (true) {
        task_t *expired[64];
        int expired_count = 0;

        sleep_queue.lock();

        for (int i = 0; i < sleep_queue.size() && expired_count < 64;) {
            task_t *task = sleep_queue.get(i);

            if (now >= task->block_deadline) {
                task->in_sleep_queue = false;
                sleep_queue.remove_at(i);
                expired[expired_count++] = task;
                continue;
            }

            i++;
        }

        sleep_queue.unlock();

        for (int i = 0; i < expired_count; i++) {
            expired[i]->unblock(-ETIMEDOUT);
        }

        if (expired_count < 64) {
            break;
        }
    }
}

void initialize_timers() {
    cpu_local_data *local = get_cpu_local_data();

    current_time = RTC::read_rtc_time();
    boot_time = current_time;

    is_hpet_enabled = HPET::initialize_hpet();
    if (!is_hpet_enabled) {
        kprintf("\e[0;33m[Timers]\e[0m HPET unavailable, falling back to PIT\n");
        is_pit_enabled = PIT::initialize();
    }

    local->apic_timer_initialized = APIC_TIMER::initialize_local_apic_timer();
    TSC::calibrate_tsc();
}

void wait_until_tick(const volatile uint64_t &counter, uint64_t target) {
    cpu_local_data *local = get_cpu_local_data();
    bool was_enabled = are_interrupts_enabled();
    enable_interrupts();

    // Only halt the BSP; halting APs during early bringup stalls initialization
    if (local && local->cpu_id == 0) {
        while (counter < target) asm volatile ("hlt");
    } else {
        while (counter < target) asm volatile ("pause");
    }

    if (!was_enabled) disable_interrupts();
}

void Sleep(uint64_t ms) {
    if (ms == 0) return;

    cpu_local_data *local = get_cpu_local_data();
    if (local && local->apic_timer_initialized) return APIC_TIMER::ApicSleep(ms);
    if (is_hpet_enabled) return HPET::Sleep(ms);
    if (is_pit_enabled) return PIT::Sleep(ms);
}

void nanosleep(uint64_t ns) {
    TSC::nanosleep(ns);
}

// @brief Returns a monotonic counter in 1ns increments
uint64_t get_monotonic_counter() {
    uint64_t ns = TSC::get_uptime_ns();
    if (ns != 0) {
        return ns;
    }

    // Fallback before TSC::calibrate_tsc() has run
    return time_since_boot * 1000000ULL;
}

uint64_t get_current_time() {
    return current_time;
}
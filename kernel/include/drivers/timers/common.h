#pragma once
#include <stdint.h>
#include <stddef.h>

struct task_t;


void initialize_timers();

// Busy-waits until `counter >= target`, preserving the caller's interrupt flag.
void wait_until_tick(const volatile uint64_t &counter, uint64_t target);

void Sleep(uint64_t ms);
void nanosleep(uint64_t ns);


void timer_register_sleeper(task_t *task, uint64_t timeout_ms);
void timer_cancel_sleeper(task_t *task);
void timer_tick_sleepers();

uint64_t get_monotonic_counter();
uint64_t get_current_time();

extern bool is_hpet_enabled;
extern bool is_pit_enabled;

extern uint64_t boot_time;       // UNIX timestamp (seconds)
extern uint64_t time_since_boot; // Monotonic uptime (milliseconds)
#include <drivers/timers/tsc/tsc.h>
#include <drivers/timers/common.h>
#include <drivers/timers/hpet/hpet.h>
#include <drivers/timers/pit/pit.h>
#include <local.h>

namespace TSC {
    static uint64_t ns_per_tick_fp32 = 0;
    static uint64_t ticks_per_ns_fp32 = 0;
    static uint64_t boot_tsc_count = 0;
    static uint64_t prev_tsc_count = 0;

    static inline uint64_t ticks_to_ns(uint64_t ticks) {
        if (ns_per_tick_fp32 == 0) return 0;
        return (uint64_t)(((__uint128_t)ticks * ns_per_tick_fp32) >> 32);
    }

    static inline uint64_t ns_to_ticks(uint64_t ns) {
        if (ticks_per_ns_fp32 == 0) return 0;
        return (uint64_t)(((__uint128_t)ns * ticks_per_ns_fp32) >> 32);
    }

    void calibrate_tsc() {
        constexpr uint64_t CALIBRATION_NS = 10000000ULL; // 10ms
        uint64_t tsc_ticks_10ms = 0;

        cpu_local_data *local = get_cpu_local_data();
        if (local && local->apic_timer_initialized) {
            // Align to a fresh 1ms APIC tick edge, then measure 10ms
            uint64_t start_tick = time_since_boot;
            wait_until_tick(time_since_boot, start_tick + 1);
            uint64_t tsc_start = _rdtsc();
            wait_until_tick(time_since_boot, start_tick + 11);
            tsc_ticks_10ms = _rdtsc() - tsc_start;
        } else if (is_hpet_enabled) {
            tsc_ticks_10ms = HPET::calibrate_tsc_10ms();
        } else if (is_pit_enabled) {
            tsc_ticks_10ms = PIT::calibrate_tsc_10ms();
        }

        if (tsc_ticks_10ms > 0) {
            ns_per_tick_fp32 = (CALIBRATION_NS << 32) / tsc_ticks_10ms;
            ticks_per_ns_fp32 = (tsc_ticks_10ms << 32) / CALIBRATION_NS;
            kprintf("[TSC] Calibrated: %lu MHz (%lu ticks / 10ms)\n",
                    tsc_ticks_10ms / 10000ULL, tsc_ticks_10ms);
        }

        boot_tsc_count = _rdtsc();
        prev_tsc_count = boot_tsc_count;
    }

    void update_prev_cnt() {
        prev_tsc_count = _rdtsc();
    }

    uint64_t get_time_ns() {
        uint64_t now = _rdtsc();
        uint64_t base = __atomic_load_n(&prev_tsc_count, __ATOMIC_ACQUIRE);
        return (now > base) ? ticks_to_ns(now - base) : 0;
    }

    uint64_t get_uptime_ns() {
        uint64_t now = _rdtsc();
        uint64_t base = __atomic_load_n(&boot_tsc_count, __ATOMIC_ACQUIRE);
        return (now > base) ? ticks_to_ns(now - base) : 0;
    }

    void nanosleep(uint64_t ns) {
        uint64_t start = _rdtsc();
        uint64_t target_delta = ns_to_ticks(ns);
        while ((_rdtsc() - start) < target_delta) asm volatile ("pause");
    }

    uint64_t get_ticks() {
        return _rdtsc();
    }

    uint64_t get_ticks_per_ns() {
        return ns_to_ticks(1);
    }
}
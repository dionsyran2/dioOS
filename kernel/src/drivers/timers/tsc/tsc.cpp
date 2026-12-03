#include <drivers/timers/tsc/tsc.h>
#include <drivers/timers/common.h>
#include <drivers/timers/hpet/hpet.h>
#include <drivers/timers/pit/pit.h>
#include <kimmintrin.h>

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

        if (is_hpet_enabled) {
            tsc_ticks_10ms = HPET::calibrate_tsc_10ms();
        } else if (is_pit_enabled) {
            tsc_ticks_10ms = PIT::calibrate_tsc_10ms();
        }

        if (tsc_ticks_10ms > 0) {
            // Pure 64-bit divisions: neither numerator exceeds 2^64 - 1
            ns_per_tick_fp32 = (CALIBRATION_NS << 32) / tsc_ticks_10ms;
            ticks_per_ns_fp32 = (tsc_ticks_10ms << 32) / CALIBRATION_NS;
        }

        boot_tsc_count = _rdtsc();
        prev_tsc_count = boot_tsc_count;
    }

    void update_prev_cnt() {
        prev_tsc_count = _rdtsc();
    }

    uint64_t get_time_ns() {
        return ticks_to_ns(_rdtsc() - prev_tsc_count);
    }

    uint64_t get_uptime_ns() {
        return ticks_to_ns(_rdtsc() - boot_tsc_count);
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
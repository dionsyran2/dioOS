#include <drivers/timers/apic_timer/apic_timer.h>
#include <drivers/timers/common.h>
#include <scheduling/apic/common.h>
#include <interrupts/interrupts.h>
#include <local.h>
#include <kstdio.h>

namespace APIC_TIMER {
    bool initialize_local_apic_timer() {
        constexpr uint32_t CALIBRATION_MS = 10;

        cpu_local_data *local = get_cpu_local_data();
        if (!local || !local->lapic) return false;

        _set_interrupt_service_routine((void*)apic_timer_handler, APIC_TIMER_INTERRUPT_VECTOR, IDT_TA_InterruptGate, 0x08);

        // Mask timer during calibration; CCR still counts down while masked
        local->lapic->write_register(APIC_TIMER_DCV, APIC_TIMER_DIV_16);
        local->lapic->write_register(APIC_TIMER_LVT, APIC_TIMER_INTERRUPT_VECTOR | APIC_LVT_MASKED);
        local->lapic->write_register(APIC_TIMER_ICR, 0xFFFFFFFF);

        Sleep(CALIBRATION_MS);

        uint32_t elapsed = 0xFFFFFFFF - local->lapic->read_register(APIC_TIMER_CCR);
        uint32_t counts_per_ms = elapsed / CALIBRATION_MS;
        if (counts_per_ms == 0) counts_per_ms = 1; // 0 stops the LAPIC timer

        local->lapic->tick_count = 0;
        local->lapic->ticks_per_ms = 1;

        // Arm periodic 1ms ticks using the configured interrupt vector
        local->lapic->write_register(APIC_TIMER_ICR, counts_per_ms);
        local->lapic->write_register(APIC_TIMER_LVT, APIC_TIMER_INTERRUPT_VECTOR | APIC_LVT_TIMER_PERIODIC);

        if (local->lapic->id == 0) {
            kprintf("\e[0;36m[APIC]\e[0m Counts per ms: %d\n", counts_per_ms);
        }

        return true;
    }

    void ApicSleep(uint64_t ms) {
        cpu_local_data *local = get_cpu_local_data();
        local_apic_t *lapic = (local && local->lapic) ? local->lapic : local_apic_list;
        if (!lapic) return;

        wait_until_tick(lapic->tick_count, lapic->tick_count + ms);
    }
}
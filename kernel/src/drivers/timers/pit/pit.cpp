// pit.cpp
#include <drivers/timers/pit/pit.h>
#include <drivers/timers/common.h>
#include <interrupts/interrupts.h>
#include <scheduling/apic/ioapic.h>
#include <IO.h>
#include <kimmintrin.h>

namespace PIT {
    static volatile uint64_t pit_ticks = 0;
    static uint16_t current_divisor = 65535;

    static void pit_interrupt_handler(void *) {
        pit_ticks++;
    }

    void SetDivisor(uint16_t divisor) {
        if (divisor < 100) divisor = 100;
        current_divisor = divisor;

        outb(PIT_COMMAND_PORT, PIT_CMD_CH0_LOHI_SQUARE);
        outb(PIT_CHANNEL0_DATA_PORT, (uint8_t)(divisor & 0xFF));
        io_wait();
        outb(PIT_CHANNEL0_DATA_PORT, (uint8_t)((divisor >> 8) & 0xFF));
    }

    uint64_t GetFrequency() {
        return PIT_BASE_FREQUENCY / current_divisor;
    }

    void SetFrequency(uint64_t frequency) {
        if (frequency == 0) frequency = 1000;
        SetDivisor((uint16_t)(PIT_BASE_FREQUENCY / frequency));
    }

    bool initialize() {
        SetFrequency(1000);
        add_dynamic_isr(PIT_INTERRUPT_VECTOR, pit_interrupt_handler, nullptr);
        set_apic_irq(0, PIT_INTERRUPT_VECTOR, false);
        return true;
    }

    uint64_t calibrate_tsc_10ms() {
        constexpr uint64_t CALIBRATION_MS = 10;
        uint64_t start_ticks = pit_ticks;
        uint64_t start_tsc = _rdtsc();

        while ((pit_ticks - start_ticks) < CALIBRATION_MS) {
            asm volatile ("pause");
        }

        return _rdtsc() - start_tsc;
    }

    void Sleep(uint64_t ms) {
        wait_until_tick(pit_ticks, pit_ticks + ms);
    }
}
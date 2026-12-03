#include <drivers/timers/hpet/hpet.h>
#include <drivers/timers/common.h>
#include <paging/PageTableManager.h>
#include <interrupts/interrupts.h>
#include <scheduling/apic/ioapic.h>
#include <kimmintrin.h>
#include <memory.h>

namespace HPET {
    static hpet_t *hpet = nullptr;
    static uint64_t hpet_address = 0;
    static uint64_t hpet_period_fs = 0;
    static volatile uint64_t hpet_ticks = 0;

    static inline void write_register(uint16_t reg, uint64_t value) {
        *(volatile uint64_t *)(hpet_address + reg) = value;
    }

    static inline uint64_t read_register(uint16_t reg) {
        return *(volatile uint64_t *)(hpet_address + reg);
    }

    static void hpet_interrupt_handler(void *) {
        hpet_ticks++;
    }

    static int configure_timer0_irq(bool &legacy_replacement) {
        uint64_t caps = read_register(HPET_CAPS_REG);
        uint64_t timer_cfg = read_register(HPET_TIMER_CONF_CAP(0));

        legacy_replacement = (caps & HPET_CAP_LEG_RT_CAP) != 0;
        int chosen_irq = 2; // Legacy replacement routes Timer 0 to IRQ 2

        if (!legacy_replacement) {
            uint32_t allowed_irqs = (uint32_t)(timer_cfg >> HPET_TN_INT_ROUTE_CAP_SHIFT);
            chosen_irq = -1;

            for (int i = 0; i < 32; i++) {
                if (allowed_irqs & (1U << i)) {
                    chosen_irq = i;
                    if (i > 15) break; // Prefer high IOAPIC pins to avoid legacy ISA conflicts
                }
            }
            if (chosen_irq == -1) return -1;

            timer_cfg &= ~HPET_TN_INT_ROUTE_CNF_MASK;
            timer_cfg |= ((uint64_t)chosen_irq << HPET_TN_INT_ROUTE_CNF_SHIFT);
        }

        timer_cfg |= HPET_TN_INT_ENABLE | HPET_TN_TYPE_PERIODIC | HPET_TN_VAL_SET;
        write_register(HPET_TIMER_CONF_CAP(0), timer_cfg);
        return chosen_irq;
    }

    bool initialize_hpet() {
        hpet = (hpet_t *)ACPI::FindTable(xsdt, "HPET");
        if (!hpet) return false;

        hpet_address = physical_to_virtual(hpet->address.Address);
        globalPTM.MapMemory((void *)hpet_address, (void *)hpet->address.Address, (1UL << Write));
        globalPTM.SetFlag((void *)hpet_address, PT_Flag::CacheDisable, true);

        // Halt main counter before configuring
        uint64_t gen_cfg = read_register(HPET_GENERAL_CONF_REG) & ~HPET_CFG_ENABLE;
        write_register(HPET_GENERAL_CONF_REG, gen_cfg);
        while (read_register(HPET_GENERAL_CONF_REG) & HPET_CFG_ENABLE) asm volatile ("pause");

        hpet_period_fs = (uint32_t)(read_register(HPET_CAPS_REG) >> 32);
        if (hpet_period_fs == 0) return false;

        uint64_t frequency = FEMTOSECONDS_PER_SECOND / hpet_period_fs;
        uint64_t ticks_per_ms = frequency / 1000;

        bool legacy_replacement = false;
        int irq = configure_timer0_irq(legacy_replacement);
        if (irq < 0) return false;

        add_dynamic_isr(HPET_INTERRUPT_VECTOR, hpet_interrupt_handler, nullptr);
        set_apic_irq(irq, HPET_INTERRUPT_VECTOR, false, false, false, !legacy_replacement);

        write_register(HPET_MAIN_CNT_VAL_REG, 0);
        write_register(HPET_TIMER_COMP_VAL(0), ticks_per_ms);

        gen_cfg = read_register(HPET_GENERAL_CONF_REG) | HPET_CFG_ENABLE;
        if (legacy_replacement) gen_cfg |= HPET_CFG_LEG_RT;

        write_register(HPET_GENERAL_CONF_REG, gen_cfg);
        while ((read_register(HPET_GENERAL_CONF_REG) & HPET_CFG_ENABLE) == 0) asm volatile ("pause");

        hpet_ticks = 0;
        return true;
    }

    uint64_t calibrate_tsc_10ms() {
        constexpr uint64_t TEN_MS_IN_FS = 10000000000000ULL;
        uint64_t target_hpet_ticks = TEN_MS_IN_FS / hpet_period_fs;

        uint64_t hpet_start = read_register(HPET_MAIN_CNT_VAL_REG);
        uint64_t tsc_start = _rdtsc();

        while ((read_register(HPET_MAIN_CNT_VAL_REG) - hpet_start) < target_hpet_ticks) {
            asm volatile ("pause");
        }

        return _rdtsc() - tsc_start;
    }

    void Sleep(uint64_t ms) {
        wait_until_tick(hpet_ticks, hpet_ticks + ms);
    }
}
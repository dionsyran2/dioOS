// pit.h
#pragma once
#include <stdint.h>

#define PIT_BASE_FREQUENCY          1193182
#define PIT_CHANNEL0_DATA_PORT      0x40
#define PIT_COMMAND_PORT            0x43
#define PIT_CMD_CH0_LOHI_SQUARE     0x36

namespace PIT {
    bool initialize();
    void SetDivisor(uint16_t divisor);
    void SetFrequency(uint64_t frequency);
    uint64_t GetFrequency();

    void Sleep(uint64_t ms);
    uint64_t calibrate_tsc_10ms();
}
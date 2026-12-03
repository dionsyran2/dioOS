#include <drivers/timers/rtc/rtc.h>
#include <memory.h>
#include <IO.h>

namespace RTC {
    constexpr uint16_t CMOS_ADDR_PORT   = 0x70;
    constexpr uint16_t CMOS_DATA_PORT   = 0x71;

    constexpr uint8_t REG_SECONDS       = 0x00;
    constexpr uint8_t REG_MINUTES       = 0x02;
    constexpr uint8_t REG_HOURS         = 0x04;
    constexpr uint8_t REG_WEEKDAY       = 0x06;
    constexpr uint8_t REG_DAY           = 0x07;
    constexpr uint8_t REG_MONTH         = 0x08;
    constexpr uint8_t REG_YEAR          = 0x09;
    constexpr uint8_t REG_STATUS_A      = 0x0A;
    constexpr uint8_t REG_STATUS_B      = 0x0B;
    constexpr uint8_t REG_CENTURY       = 0x32;

    constexpr uint8_t STATUS_A_UIP      = 0x80; // Update In Progress
    constexpr uint8_t STATUS_B_BINARY   = 0x04; // Binary mode (vs BCD)

    static inline uint8_t read_cmos(uint8_t reg) {
        outb(CMOS_ADDR_PORT, reg);
        return inb(CMOS_DATA_PORT);
    }

    static inline bool is_updating() {
        return (read_cmos(REG_STATUS_A) & STATUS_A_UIP) != 0;
    }

    static inline uint8_t bcd_to_bin(uint8_t val) {
        return (uint8_t)(((val >> 4) * 10) + (val & 0x0F));
    }

    static bool is_leap_year(int year) {
        return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
    }

    static int get_days_in_month(int month, int year) {
        static constexpr int DAYS[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
        if (month < 1 || month > 12) return 30;
        if (month == 2 && is_leap_year(year)) return 29;
        return DAYS[month - 1];
    }

    static uint64_t to_unix_timestamp(const rtc_time_t &t) {
        uint64_t days = 0;

        for (int y = 1970; y < t.year; ++y) {
            days += is_leap_year(y) ? 366 : 365;
        }
        for (int m = 1; m < t.month; ++m) {
            days += get_days_in_month(m, t.year);
        }
        days += (t.day > 0) ? (t.day - 1) : 0;

        return ((days * 24 + t.hour) * 60 + t.minute) * 60 + t.second;
    }

    static void read_raw_rtc(rtc_time_t &out, uint8_t &century) {
        while (is_updating()) asm volatile ("pause");
        out.second      = read_cmos(REG_SECONDS);
        out.minute      = read_cmos(REG_MINUTES);
        out.hour        = read_cmos(REG_HOURS);
        out.day_of_week = read_cmos(REG_WEEKDAY);
        out.day         = read_cmos(REG_DAY);
        out.month       = read_cmos(REG_MONTH);
        out.year        = read_cmos(REG_YEAR);
        century         = read_cmos(REG_CENTURY);
    }

    uint64_t read_rtc_time() {
        rtc_time_t t1{}, t2{};
        uint8_t c1 = 0, c2 = 0;

        // Read twice until two consecutive snapshots match outside an update cycle
        do {
            read_raw_rtc(t1, c1);
            read_raw_rtc(t2, c2);
        } while (memcmp(&t1, &t2, sizeof(rtc_time_t)) != 0 || c1 != c2);

        uint8_t reg_b = read_cmos(REG_STATUS_B);
        if (!(reg_b & STATUS_B_BINARY)) {
            t1.second      = bcd_to_bin(t1.second);
            t1.minute      = bcd_to_bin(t1.minute);
            t1.hour        = bcd_to_bin(t1.hour);
            t1.day_of_week = bcd_to_bin(t1.day_of_week);
            t1.day         = bcd_to_bin(t1.day);
            t1.month       = bcd_to_bin(t1.month);
            t1.year        = bcd_to_bin(t1.year);
            c1             = bcd_to_bin(c1);
        }

        int full_century = (c1 >= 19 && c1 <= 21) ? (c1 * 100) : 2000;
        t1.year += full_century;

        return to_unix_timestamp(t1);
    }
}
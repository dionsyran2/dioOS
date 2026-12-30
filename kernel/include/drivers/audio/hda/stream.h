#pragma once

#include <stdint.h>
#include <stddef.h>
#include <scheduling/spinlock/spinlock.h>

#define HDA_MAX_BDL_ENTRIES     64
#define HDA_MAX_BUFFER_BYTES    (512 * 1024)

struct task_t;

namespace drivers {
    class hda_driver_t;

    struct hda_bdl_entry_t {
        uint64_t address;
        uint32_t length;
        uint32_t ioc;
    } __attribute__((packed));

    struct hda_format_t {
        union {
            uint16_t raw;
            struct {
                uint8_t channel_count : 4;
                uint8_t bits_per_sample : 3;
                uint8_t rsv : 1;
                uint8_t div : 3;
                uint8_t mult : 3;
                uint8_t base : 1;
                uint8_t rsv2 : 1;
            } __attribute__((packed));
        };
    } __attribute__((packed));

    class hda_out_stream_t {
        public:
        hda_out_stream_t(int stream, hda_driver_t *driver);
        void allocate_stream();
        bool configure_buffer(uint32_t periods, uint32_t period_bytes);
        void reset_pointers();
        void stop();
        void start();
        void set_stream_tag(uint8_t tag);

        void set_format(hda_format_t fmt);
        void on_period_elapsed();

        bool take_xrun();
        int write(const uint8_t *data, uint32_t len);
        uint32_t get_buffered_bytes();

        hda_driver_t *driver = nullptr;
        int stream = 0;

        uint8_t *pcm_buffer = nullptr;
        uint64_t pcm_phys = 0;
        hda_bdl_entry_t *bdl_list = nullptr;
        uint64_t bdl_phys = 0;

        uint32_t periods = 4;
        uint32_t period_bytes = 0x1000;
        uint32_t buffer_bytes = 4 * 0x1000;

        uint32_t hw_ptr = 0;
        uint32_t write_ptr = 0;
        uint32_t buffered_bytes = 0;
        bool running = false;

        spinlock2_t lock = spinlock2_t();
        task_t *waiter = nullptr;

        bool xrun = false;
    };
}
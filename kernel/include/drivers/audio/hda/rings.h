#pragma once
#include <stdint.h>
#include <stddef.h>

namespace drivers {
    class hda_driver_t;

    class hda_corb_t {
        public:
        void initialize(hda_driver_t* main_driver);
        void uninitialize();
        
        void set_hw_registers();
        void set_hw_run(bool state);

        void send(uint32_t data);
        bool wait_for_reception();

        private:

        hda_driver_t *driver;
        uint32_t *ring;
        size_t ring_size;
    };

    class hda_rirb_t {
        public:
        void initialize(hda_driver_t* main_driver);
        void uninitialize();
        
        void set_hw_registers();
        void set_hw_run(bool state);

        uint64_t read_response();
        bool has_responses();

        private:
        uint8_t read_ptr = 0;
        hda_driver_t *driver = nullptr;
        uint32_t *ring = nullptr;
        size_t ring_size = 0;
    };
}
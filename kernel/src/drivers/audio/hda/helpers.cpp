#include <drivers/audio/hda/hda.h>

namespace drivers {
    uint8_t hda_driver_t::_read_reg_byte(uint32_t reg_offset) {
        volatile uint8_t *reg = (volatile uint8_t *)(this->device_base + reg_offset);
        return *reg;
    }

    uint16_t hda_driver_t::_read_reg_word(uint32_t reg_offset) {
        volatile uint16_t *reg = (volatile uint16_t *)(this->device_base + reg_offset);
        return *reg;
    }

    uint32_t hda_driver_t::_read_reg_dword(uint32_t reg_offset) {
        volatile uint32_t *reg = (volatile uint32_t *)(this->device_base + reg_offset);
        return *reg;
    }

    void hda_driver_t::_write_reg_byte(uint32_t reg_offset, uint8_t value) {
        volatile uint8_t *reg = (volatile uint8_t *)(this->device_base + reg_offset);
        *reg = value;
    }

    void hda_driver_t::_write_reg_word(uint32_t reg_offset, uint16_t value) {
        volatile uint16_t *reg = (volatile uint16_t *)(this->device_base + reg_offset);
        *reg = value;
    }

    void hda_driver_t::_write_reg_dword(uint32_t reg_offset, uint32_t value) {
        volatile uint32_t *reg = (volatile uint32_t *)(this->device_base + reg_offset);
        *reg = value;
    }
}
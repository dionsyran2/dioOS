#include <drivers/audio/hda/hda.h>
#include <drivers/audio/hda/rings.h>
#include <paging/PageFrameAllocator.h>
#include <paging/PageTableManager.h>
#include <drivers/timers/common.h>

namespace drivers {
    void hda_corb_t::set_hw_run(bool state) {
        uint8_t ctl = this->driver->_read_reg_byte(HDA_REG_CORBCTL);

        if (state) {
            ctl |= HDA_BIT_CORBCTL_CORBRUN;
        } else {
            ctl &= ~HDA_BIT_CORBCTL_CORBRUN;
        }

        this->driver->_write_reg_byte(HDA_REG_CORBCTL, ctl);

        while ((this->driver->_read_reg_byte(HDA_REG_CORBCTL) & HDA_BIT_CORBCTL_CORBRUN) != (ctl & HDA_BIT_CORBCTL_CORBRUN)) {
            Sleep(1);
        }
    }
    
    void hda_corb_t::set_hw_registers() {
        this->set_hw_run(false);

        uint64_t physical = virtual_to_physical((uint64_t)this->ring);
        uint32_t high = physical >> 32;
        uint32_t low = physical & 0xFFFFFFFF;

        this->driver->_write_reg_dword(HDA_REG_CORBLBASE, low);

        if (this->driver->global_capabilities.full_addressing_supported) {
            this->driver->_write_reg_dword(HDA_REG_CORBUBASE, high);
        }

        uint8_t corb_size = this->driver->_read_reg_byte(HDA_REG_CORBSIZE);
        
        // Select the highest supported size
        uint8_t size_decode[] = {
            0b00, // 2 entries
            0b01, // 16 entries
            0b10, // 256 entries
            0b11, // Reserved
        };

        uint16_t size_decode_readable[] = {
            2, // 2 entries
            16, // 16 entries
            256, // 256 entries
            0, // Reserved
        };

        int selected_size = 0;
        for (int bit = 2; bit >= 0; bit--) {
            // Check if that size is supported
            if (corb_size & (1 << (4 + bit))) {
                selected_size = size_decode[bit];
                this->ring_size = size_decode_readable[bit];
                break;
            }
        }

        corb_size &= ~0b11;
        corb_size |= selected_size;
        
        this->driver->_write_reg_byte(HDA_REG_CORBSIZE, corb_size);

        // Reset the read/write pointers
        this->driver->_write_reg_word(HDA_REG_CORBWP, 0);

        // Reseting the read pointer is a bit more compicated
        uint16_t rp = this->driver->_read_reg_word(HDA_REG_CORBRP);
        rp |= HDA_BIT_CORBRP_CORBRPRST;
        this->driver->_write_reg_word(HDA_REG_CORBRP, rp);

        // Wait for it to turn 1
        int timeout = 50;
        while ((this->driver->_read_reg_word(HDA_REG_CORBRP) & HDA_BIT_CORBRP_CORBRPRST) == 0 && timeout-- > 0) {
            Sleep(1);
        }

        rp = this->driver->_read_reg_word(HDA_REG_CORBRP);
        rp &= ~HDA_BIT_CORBRP_CORBRPRST;
        this->driver->_write_reg_word(HDA_REG_CORBRP, rp);

        // Wait for it to turn 0
        timeout = 50;
        while ((this->driver->_read_reg_word(HDA_REG_CORBRP) & HDA_BIT_CORBRP_CORBRPRST) && timeout-- > 0) {
            Sleep(1);
        }

        // Start the CORB
        this->set_hw_run(true);
    }

    void hda_corb_t::send(uint32_t data) {
        uint16_t write_ptr = this->driver->_read_reg_word(HDA_REG_CORBWP) & 0xFF;
        write_ptr = (write_ptr + 1) % this->ring_size;

        this->ring[write_ptr] = data;
        asm volatile("sfence" ::: "memory");

        this->driver->_write_reg_word(HDA_REG_CORBWP, write_ptr);
    }

    bool hda_corb_t::wait_for_reception() {
        int timeout = 1000;

        uint8_t wp = this->driver->_read_reg_byte(HDA_REG_CORBWP);
        while ((this->driver->_read_reg_word(HDA_REG_CORBRP) & 0xFF) != wp && timeout > 0) {
            timeout--;
            Sleep(1);
        }

        if (timeout <= 0) return false; // Timed out
        return true;
    }

    void hda_corb_t::initialize(hda_driver_t* main_driver) {
        this->driver = main_driver;

        this->ring = (uint32_t*)GlobalAllocator.RequestPage();
        globalPTM.SetFlag(this->ring, PT_Flag::CacheDisable, true);

        this->set_hw_registers();
    }

    void hda_corb_t::uninitialize() {
        globalPTM.SetFlag(this->ring, PT_Flag::CacheDisable, false);
        GlobalAllocator.FreePage(this->ring);
    }



    void hda_rirb_t::set_hw_run(bool state) {
        uint8_t ctl = this->driver->_read_reg_byte(HDA_REG_RIRBCTL);

        if (state) {
            ctl |= HDA_BIT_RIRBCTL_RIRBDMAEN;
        } else {
            ctl &= ~HDA_BIT_RIRBCTL_RIRBDMAEN;
        }

        this->driver->_write_reg_byte(HDA_REG_RIRBCTL, ctl);

        while ((this->driver->_read_reg_byte(HDA_REG_RIRBCTL) & HDA_BIT_RIRBCTL_RIRBDMAEN) != (ctl & HDA_BIT_RIRBCTL_RIRBDMAEN)) {
            Sleep(1);
        }
    }
    
    void hda_rirb_t::set_hw_registers() {
        this->set_hw_run(false);

        uint64_t physical = virtual_to_physical((uint64_t)this->ring);
        uint32_t high = physical >> 32;
        uint32_t low = physical & 0xFFFFFFFF;

        this->driver->_write_reg_dword(HDA_REG_RIRBLBASE, low);

        if (this->driver->global_capabilities.full_addressing_supported) {
            this->driver->_write_reg_dword(HDA_REG_RIRBUBASE, high);
        }

        uint8_t rirb_size = this->driver->_read_reg_byte(HDA_REG_RIRBSIZE);
        
        // Select the highest supported size
        uint8_t size_decode[] = {
            0b00, // 2 entries
            0b01, // 16 entries
            0b10, // 256 entries
            0b11, // Reserved
        };

        uint16_t size_decode_readable[] = {
            2, // 2 entries
            16, // 16 entries
            256, // 256 entries
            0, // Reserved
        };

        int selected_size = 0;
        for (int bit = 2; bit >= 0; bit--) {
            // Check if that size is supported
            if (rirb_size & (1 << (4 + bit))) {
                selected_size = size_decode[bit];
                this->ring_size = size_decode_readable[bit];
                break;
            }
        }

        rirb_size &= ~0b11;
        rirb_size |= selected_size;
        
        this->driver->_write_reg_byte(HDA_REG_RIRBSIZE, rirb_size);

        this->driver->_write_reg_word(HDA_REG_RIRBWP, 0);

        uint16_t wp = this->driver->_read_reg_word(HDA_REG_RIRBWP);
        wp |= HDA_BIT_RIRBWP_RIRBWPRST;
        this->driver->_write_reg_word(HDA_REG_RIRBWP, wp);

        // Wait for it to turn 1
        int timeout = 50;
        while ((this->driver->_read_reg_word(HDA_REG_RIRBWP) & HDA_BIT_RIRBWP_RIRBWPRST) == 0 && timeout-- > 0) {
            Sleep(1);
        }

        wp = this->driver->_read_reg_word(HDA_REG_RIRBWP);
        wp &= ~HDA_BIT_RIRBWP_RIRBWPRST;
        this->driver->_write_reg_word(HDA_REG_RIRBWP, wp);

        // Wait for it to turn 0
        timeout = 50;
        while ((this->driver->_read_reg_word(HDA_REG_RIRBWP) & HDA_BIT_RIRBWP_RIRBWPRST) && timeout-- > 0) {
            Sleep(1);
        }

        // Start the RIRB
        this->set_hw_run(true);
    }

    uint64_t hda_rirb_t::read_response() {
        while ((this->driver->_read_reg_word(HDA_REG_RIRBWP) & 0xFF) == this->read_ptr) {
            Sleep(1);
        }

        this->read_ptr = (this->read_ptr + 1) % this->ring_size;

        uint32_t low = this->ring[this->read_ptr * 2];
        uint32_t high = this->ring[(this->read_ptr * 2) + 1];

        return ((uint64_t)high << 32) | low;
    }

    bool hda_rirb_t::has_responses() {
        if ((this->driver->_read_reg_word(HDA_REG_RIRBWP) & 0xFF) != this->read_ptr) return true;
        return false;
    }

    void hda_rirb_t::initialize(hda_driver_t* main_driver) {
        this->driver = main_driver;

        this->read_ptr = 0;

        this->ring = (uint32_t*)GlobalAllocator.RequestPage();
        globalPTM.SetFlag(this->ring, PT_Flag::CacheDisable, true);

        this->set_hw_registers();
    }

    void hda_rirb_t::uninitialize() {
        globalPTM.SetFlag(this->ring, PT_Flag::CacheDisable, false);
        GlobalAllocator.FreePage(this->ring);
    }
}
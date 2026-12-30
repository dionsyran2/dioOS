#include <drivers/audio/hda/stream.h>
#include <drivers/audio/hda/hda.h>
#include <drivers/timers/common.h>
#include <paging/PageFrameAllocator.h>
#include <paging/PageTableManager.h>
#include <task_scheduler/task_scheduler.h>
#include <memory.h>

namespace drivers {
    hda_out_stream_t::hda_out_stream_t(int stream, hda_driver_t *driver) {
        this->driver = driver;
        this->stream = stream;
    }

    void hda_out_stream_t::start() {
        uint8_t sd_idx = this->driver->global_capabilities.iss + this->stream;

        // Enable interrupt for this stream in INTCTL
        uint32_t intctl = this->driver->_read_reg_dword(HDA_REG_INTCTL);
        this->driver->_write_reg_dword(HDA_REG_INTCTL, intctl | (1U << sd_idx));

        // Clear stale status bits before starting
        this->driver->_write_reg_byte(HDA_REG_SDnSTS(sd_idx), 0x1C);

        this->lock.lock();
        this->running = true;
        this->lock.unlock();

        // Set IOCE (bit 2) and RUN (bit 1)
        uint8_t ctrl = this->driver->_read_reg_byte(HDA_REG_SDnCTL(sd_idx));
        ctrl |= (1U << 2) | (1U << 1);
        this->driver->_write_reg_byte(HDA_REG_SDnCTL(sd_idx), ctrl);
    }

    void hda_out_stream_t::stop() {
        uint8_t sd_idx = this->driver->global_capabilities.iss + this->stream;
        uint8_t ctrl = this->driver->_read_reg_byte(HDA_REG_SDnCTL(sd_idx));
        ctrl &= ~((1U << 2) | (1U << 1)); // Clear IOCE | RUN
        this->driver->_write_reg_byte(HDA_REG_SDnCTL(sd_idx), ctrl);

        // Wait briefly for DMA engine to halt
        for (int i = 0; i < 1000 && (this->driver->_read_reg_byte(HDA_REG_SDnCTL(sd_idx)) & (1U << 1)); i++) {
            asm volatile("pause");
        }

        this->lock.lock();
        this->running = false;
        if (this->waiter) {
            this->waiter->unblock();
        }
        this->lock.unlock();
    }

    void hda_out_stream_t::set_stream_tag(uint8_t tag) {
        uint8_t sd_idx = this->driver->global_capabilities.iss + this->stream;
        uint32_t ctl = this->driver->_read_reg_dword(HDA_REG_SDnCTL(sd_idx));
        ctl = (ctl & ~(0xFU << 20)) | ((uint32_t)(tag & 0x0F) << 20);
        this->driver->_write_reg_dword(HDA_REG_SDnCTL(sd_idx), ctl);
    }

    void hda_out_stream_t::set_format(hda_format_t fmt) {
        this->driver->_write_reg_word(HDA_REG_SDnFMT(this->driver->global_capabilities.iss + this->stream), fmt.raw);
    }

    void hda_out_stream_t::allocate_stream() {
        size_t list_size  = HDA_MAX_BDL_ENTRIES * sizeof(hda_bdl_entry_t);
        size_t list_pages = (list_size + 0xFFF) / 0x1000;
        void *list_buffer = GlobalAllocator.RequestPages(list_pages);
        memset(list_buffer, 0, list_pages * 0x1000);

        this->bdl_list = (hda_bdl_entry_t *)list_buffer;
        this->bdl_phys = virtual_to_physical((uint64_t)list_buffer);

        size_t buf_pages = (HDA_MAX_BUFFER_BYTES + 0xFFF) / 0x1000;
        this->pcm_buffer = (uint8_t *)GlobalAllocator.RequestPages(buf_pages);
        memset(this->pcm_buffer, 0, buf_pages * 0x1000);
        this->pcm_phys = virtual_to_physical((uint64_t)this->pcm_buffer);

        // Default initial geometry: 4 periods x 4 KB (16 KB)
        this->configure_buffer(4, 0x1000);
    }

    bool hda_out_stream_t::configure_buffer(uint32_t new_periods, uint32_t new_period_bytes) {
        if (!this->bdl_list || !this->pcm_buffer) return false;
        if (new_periods < 2 || new_periods > HDA_MAX_BDL_ENTRIES) return false;
        if (new_period_bytes == 0 || (uint64_t)new_periods * new_period_bytes > HDA_MAX_BUFFER_BYTES) return false;

        uint8_t sd_idx = this->driver->global_capabilities.iss + this->stream;

        this->stop();

        // Stream Reset (SRST = bit 0) so SDnLPIB returns to 0 cleanly
        uint8_t ctl = this->driver->_read_reg_byte(HDA_REG_SDnCTL(sd_idx));
        this->driver->_write_reg_byte(HDA_REG_SDnCTL(sd_idx), ctl | 1U);
        for (int i = 0; i < 100 && !(this->driver->_read_reg_byte(HDA_REG_SDnCTL(sd_idx)) & 1U); i++) {
            Sleep(1);
        }
        this->driver->_write_reg_byte(HDA_REG_SDnCTL(sd_idx), ctl & ~1U);
        for (int i = 0; i < 100 && (this->driver->_read_reg_byte(HDA_REG_SDnCTL(sd_idx)) & 1U); i++) {
            Sleep(1);
        }
        Sleep(1);

        uint32_t total_bytes = new_periods * new_period_bytes;
        memset(this->pcm_buffer, 0, total_bytes);
        memset(this->bdl_list, 0, HDA_MAX_BDL_ENTRIES * sizeof(hda_bdl_entry_t));

        // Keep every BDL address 128-byte aligned; last entry absorbs any remainder
        uint32_t chunk_bytes = new_period_bytes & ~127U;
        if (chunk_bytes < 128) chunk_bytes = 128;

        uint32_t offset = 0;
        for (uint32_t i = 0; i < new_periods; i++) {
            uint32_t len = (i + 1 == new_periods) ? (total_bytes - offset) : chunk_bytes;
            this->bdl_list[i].address = this->pcm_phys + offset;
            this->bdl_list[i].length  = len;
            this->bdl_list[i].ioc     = 1;
            offset += len;
        }

        asm volatile("sfence" ::: "memory");

        this->driver->_write_reg_byte(HDA_REG_SDnSTS(sd_idx), 0x1C);
        this->driver->_write_reg_dword(HDA_REG_SDnCBL(sd_idx), total_bytes);
        this->driver->_write_reg_word(HDA_REG_SDnLVI(sd_idx), (uint16_t)(new_periods - 1));
        this->driver->_write_reg_dword(HDA_REG_SDnBDPL(sd_idx), (uint32_t)(this->bdl_phys & 0xFFFFFFFF));
        if (this->driver->global_capabilities.full_addressing_supported) {
            this->driver->_write_reg_dword(HDA_REG_SDnBDPU(sd_idx), (uint32_t)(this->bdl_phys >> 32));
        }

        this->lock.lock();
        this->periods        = new_periods;
        this->period_bytes   = new_period_bytes;
        this->buffer_bytes   = total_bytes;
        this->hw_ptr         = 0;
        this->write_ptr      = 0;
        this->buffered_bytes = 0;
        this->xrun           = false;
        this->lock.unlock();

        return true;
    }

    void hda_out_stream_t::reset_pointers() {
        this->configure_buffer(this->periods, this->period_bytes);
        this->xrun = false;
    }

    uint32_t hda_out_stream_t::get_buffered_bytes() {
        this->lock.lock();
        uint32_t b = this->buffered_bytes;
        this->lock.unlock();
        return b;
    }

    bool hda_out_stream_t::take_xrun() {
        this->lock.lock();
        bool had = this->xrun;
        this->xrun = false;
        this->lock.unlock();
        return had;
    }

    void hda_out_stream_t::on_period_elapsed() {
        uint8_t sd_idx = this->driver->global_capabilities.iss + this->stream;

        this->lock.lock();
        uint32_t buf_bytes = this->buffer_bytes;
        uint32_t per_bytes = this->period_bytes;
        uint32_t num_per   = this->periods;
        if (buf_bytes == 0 || per_bytes == 0) {
            this->lock.unlock();
            return;
        }

        // Align LPIB down to 4 bytes so stereo 16-bit frame boundaries never drift
        uint32_t new_hw = (this->driver->_read_reg_dword(HDA_REG_SDnLPIB(sd_idx)) % buf_bytes) & ~3U;
        uint32_t consumed = (new_hw >= this->hw_ptr)
                          ? (new_hw - this->hw_ptr)
                          : (buf_bytes - this->hw_ptr + new_hw);

        // Guard against tiny backwards LPIB jitter looking like a full-buffer wrap
        if (consumed > buf_bytes - (per_bytes / 2)) {
            this->lock.unlock();
            return;
        }

        this->hw_ptr = new_hw;

        if (consumed > 0) {
            if (consumed >= this->buffered_bytes) {
                this->buffered_bytes = 0;
                this->xrun = true;
                this->write_ptr = new_hw;

                uint32_t cur_period   = new_hw / per_bytes;
                uint32_t stale_period = (cur_period + num_per - 1) % num_per;
                memset(this->pcm_buffer + (stale_period * per_bytes), 0, per_bytes);
                memset(this->pcm_buffer + (cur_period * per_bytes), 0, per_bytes);

                uint8_t ctrl = this->driver->_read_reg_byte(HDA_REG_SDnCTL(sd_idx));
                ctrl &= ~((1U << 2) | (1U << 1));
                this->driver->_write_reg_byte(HDA_REG_SDnCTL(sd_idx), ctrl);
                this->running = false;
            } else {
                this->buffered_bytes -= consumed;
            }
        }

        if (this->waiter) {
            this->waiter->unblock();
        }
        this->lock.unlock();
        this->driver->notify_pcm_event();
    }

    int hda_out_stream_t::write(const uint8_t *data, uint32_t len) {
        task_t *self = task_scheduler::get_current_task();
        uint32_t written = 0;

        while (written < len) {
            this->lock.lock();
            if (this->xrun) {
                this->lock.unlock();
                return (int)written;
            }

            uint32_t buf_bytes  = this->buffer_bytes;
            uint32_t guard      = (buf_bytes >= this->period_bytes * 3) ? this->period_bytes : 1024;
            uint32_t usable_buf = (buf_bytes > guard) ? (buf_bytes - guard) : buf_bytes;
            uint32_t free_space = (this->buffered_bytes < usable_buf)
                                ? ((usable_buf - this->buffered_bytes) & ~3U) : 0;
            uint32_t wp = this->write_ptr;

            if (free_space == 0) {
                if (!self || !this->running) {
                    this->lock.unlock();
                    return (int)written;
                }

                // Release stream lock BEFORE prepare_sleep() so unlock() never restores IF=1 while block_lock is held
                this->lock.unlock();

                self->prepare_sleep();
                this->lock.lock();

                uint32_t cur_free = (this->buffered_bytes < usable_buf)
                                  ? ((usable_buf - this->buffered_bytes) & ~3U) : 0;
                if (cur_free > 0 || !this->running || this->xrun) {
                    this->lock.unlock();
                    self->cancel_sleep();
                    continue;
                }

                __atomic_store_n(&this->waiter, self, __ATOMIC_RELEASE);
                this->lock.unlock();

                int res = self->commit_sleep(IO);

                this->lock.lock();
                __atomic_store_n(&this->waiter, nullptr, __ATOMIC_RELEASE);
                this->lock.unlock();

                if (res < 0) return (written > 0) ? (int)written : res;
                continue;
            }
            this->lock.unlock();

            uint32_t chunk  = (len - written < free_space) ? (len - written) : free_space;
            uint32_t to_end = buf_bytes - wp;

            if (chunk <= to_end) {
                memcpy(this->pcm_buffer + wp, data + written, chunk);
            } else {
                memcpy(this->pcm_buffer + wp, data + written, to_end);
                memcpy(this->pcm_buffer, data + written + to_end, chunk - to_end);
            }
            asm volatile("sfence" ::: "memory");

            this->lock.lock();
            if (this->xrun) {
                this->lock.unlock();
                break;
            }
            this->write_ptr = (wp + chunk) % buf_bytes;
            this->buffered_bytes += chunk;
            this->lock.unlock();

            written += chunk;
        }

        return (int)written;
    }
}
#pragma once

/* Intel High Definition generic sound card driver */

#include <stdint.h>
#include <stddef.h>
#include <pci.h>

#include <drivers/drivers.h>
#include <drivers/audio/common.h>
#include <drivers/audio/hda/registers.h>
#include <drivers/audio/hda/verbs.h>
#include <drivers/audio/hda/structures.h>
#include <drivers/audio/hda/rings.h>
#include <drivers/audio/hda/stream.h>

#include <scheduling/mutex/mutex.h>
#include <scheduling/spinlock/spinlock.h>

namespace drivers {
    class hda_driver_t : public base_driver_t, public snd_driver_t {
        public: 
        /* Driver */
        hda_driver_t(pci_device_t* hdr);
        ~hda_driver_t();

        bool init_device();
        bool start_device();
        bool shutdown_device();

        /* ALSA */
        snd_ctl_card_info get_info() override;
        void fill_pcm_info(snd_pcm_info &pcm_info) override;
        bool get_pcm_hardware(int device, int stream, snd_pcm_hardware &hw) override;
        int  pcm_hw_params(int device, int stream, const snd_pcm_runtime_params &params) override;
        int  pcm_prepare(int device, int stream) override;
        int  pcm_start(int device, int stream) override;
        int  pcm_stop(int device, int stream) override;
        int  pcm_write(int device, const uint8_t *data, uint32_t len) override;
        uint32_t pcm_buffered_bytes(int device) override;
        void get_master_volume(uint8_t &left, uint8_t &right) override;
        void set_master_volume(uint8_t left, uint8_t right) override;
        bool get_master_mute() override;
        void set_master_mute(bool mute) override;

        int get_output_count() override;
        const char *get_output_name(int index) override;
        int get_active_output() override;
        bool set_active_output(int index) override;
        bool pcm_take_xrun(int device) override;

        /* Internal */
        void load_capabilities();
        void print_capabilities();

        void print_discoveries();

        bool reset_controller();
        
        uint8_t _read_reg_byte(uint32_t reg_offset);
        uint16_t _read_reg_word(uint32_t reg_offset);
        uint32_t _read_reg_dword(uint32_t reg_offset);

        void _write_reg_byte(uint32_t reg_offset, uint8_t value);
        void _write_reg_word(uint32_t reg_offset, uint16_t value);
        void _write_reg_dword(uint32_t reg_offset, uint32_t value);

        void setup_interrupts();
        void handle_interrupt();

        bool get_sub_node_count(uint8_t cad, uint8_t nid, uint8_t &starting_node, uint8_t &node_count);
        uint32_t get_node_type(uint8_t cad, uint8_t nid);
        uint32_t get_widget_cap(uint8_t cad, uint8_t wid);
        bool is_pin_plugged_in(uint8_t cad, uint8_t pin_nid, uint32_t cfg);
        
        bool compute_path(hda_discovered_node_t *afg, hda_discovered_widget_t *cur, bool *visited,
                          uint8_t *stack, uint8_t depth, uint8_t &out_dac, uint8_t *out_chain, uint8_t &out_len);
        void collect_output_paths();

        void load_widget_connections(uint8_t cad, hda_discovered_widget_t *widget);
        void discover_widget(uint8_t cad, uint8_t nid, uint8_t wid);
        void discover_node(uint8_t cad, uint8_t nid);
        void discover_codecs();

        void set_amplifier_gain(uint8_t codec, uint8_t wid, bool output_select,
                                bool left_enable, bool right_enable,
                                uint8_t index, bool mute, uint8_t volume);

        void set_pin_widget_control(uint8_t codec, uint8_t wid, bool h_phn_enable, bool out_enable, bool in_enable);

        void set_stream_tag(int tag);
        
        void disable_output_path(const hda_output_path_t &path);
        void enable_output_path(const hda_output_path_t &path);
        bool switch_output_path(int index);

        bool send_verb(uint32_t verb, uint32_t &out_res, uint64_t timeout);
        void set_format(hda_format_t fmt);
        bool start_output();
        void stop_output();
        int write_output(const uint8_t *data, uint32_t len);
        void apply_active_output_gain();

        

        /* Driver */
        hda_global_capabilities global_capabilities;
        uint16_t valid_codec_bitfield;

        hda_discovered_codec_t discovered_codecs[15];

        private:
        hda_corb_t corb = hda_corb_t();
        hda_rirb_t rirb = hda_rirb_t();
        hda_out_stream_t *output_stream = nullptr;

        int allocated_irqs = 0;


        uint8_t master_vol_left  = 50;
        uint8_t master_vol_right = 50;
        bool    master_muted     = false;
        char    output_path_names[16][32] = {};

        hda_output_path_t output_paths[16] = { 0 };
        uint8_t output_path_count = 0;
        int active_output_index = -1;

        mutex_t cmd_mutex = mutex_t();
        spinlock2_t cmd_state_lock = spinlock2_t();
        task_t *cmd_waiter = nullptr;
        bool cmd_response_ready = false;
        uint32_t cmd_last_response = 0;

        int current_stream_tag = 0;
        uint32_t current_stream_fmt = 0;

        /* PCI */
        pci::PCIHeader0 *device_header;

        uint64_t device_base;
    };
}
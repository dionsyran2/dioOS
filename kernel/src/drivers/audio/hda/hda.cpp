#include <drivers/audio/hda/registers.h>
#include <drivers/audio/hda/hda.h>
#include <drivers/timers/common.h>
#include <kstdio.h>
#include <local.h>
#include <scheduling/apic/lapic.h>
#include <task_scheduler/task_scheduler.h>
#include <kerrno.h>
#include <math.h>
#include <cstr.h>

#define MAX_OUTPUT_PATHS 8

bool __hda_driver_t_supports_device(pci_device_t* device) {
    if (device->header->class_code == 4 && device->header->subclass == 3) return true;
    return false;
}

base_driver_t* __create_hda_driver_t_instance(pci_device_t* device) {
    return (base_driver_t*)(new drivers::hda_driver_t(device));
}

DEFINE_DRIVER(hda_driver_class) = {
    .name = "Intel High Definition Audio driver",
    .supports_device = __hda_driver_t_supports_device,
    .create_instance = __create_hda_driver_t_instance
};

static const uint32_t hda_rate_table[11] = {
    8000, 11025, 16000, 22050, 32000, 44100, 48000, 88200, 96000, 176400, 192000
};

void hda_irq_handler(void *ctx) {
    drivers::hda_driver_t *drv = (drivers::hda_driver_t*)ctx;
    drv->handle_interrupt();
}

static uint32_t hda_make_verb12(uint8_t cad, uint8_t nid, uint16_t verb, uint8_t param) {
    return ((uint32_t)(cad & 0x0F) << 28) |
           ((uint32_t)(nid & 0x7F) << 20) |
           ((uint32_t)(verb & 0xFFF) << 8) |
           (uint32_t)param;
}

static uint32_t hda_make_verb4(uint8_t cad, uint8_t nid, uint8_t verb, uint16_t param) {
    return ((uint32_t)(cad & 0x0F) << 28) |
           ((uint32_t)(nid & 0x7F) << 20) |
           ((uint32_t)(verb & 0x0F) << 16) |
           (uint32_t)param;
}

int hda_output_pin_priority(uint32_t cfg) {
    uint8_t port_conn = (cfg >> 30) & 0x3;
    uint8_t dev_type  = (cfg >> 20) & 0xF;
    if (port_conn == 1) return 999; // Unconnected

    int base = 999;
    if (dev_type == 0x1) base = 0;      // Speaker
    else if (dev_type == 0x2) base = 1; // HP Out
    else if (dev_type == 0x0) base = 2; // Line Out
    else return 999;                    // Not an output pin

    uint8_t assoc = (cfg >> 4) & 0xF;
    uint8_t seq   = cfg & 0xF;
    return (base << 8) | (assoc << 4) | seq;
}

bool hda_make_format(uint32_t sample_rate, uint8_t bits, uint8_t channels, drivers::hda_format_t &out_fmt) {
    out_fmt.raw = 0;

    // 1. Channels (1..16 -> stored as channels - 1)
    if (channels < 1 || channels > 16) return false;
    out_fmt.channel_count = (uint8_t)(channels - 1);

    // 2. Bits per sample
    switch (bits) {
        case 8:  out_fmt.bits_per_sample = 0; break;
        case 16: out_fmt.bits_per_sample = 1; break;
        case 20: out_fmt.bits_per_sample = 2; break;
        case 24: out_fmt.bits_per_sample = 3; break;
        case 32: out_fmt.bits_per_sample = 4; break;
        default: return false;
    }

    // 3. Sample rate -> base, mult, div
    // Try base = 48 kHz (0) and 44.1 kHz (1)
    struct rate_entry_t {
        uint32_t rate;
        uint8_t base;
        uint8_t mult; // 0=x1, 1=x2, 2=x3, 3=x4
        uint8_t div;  // 0=/1 .. 7=/8
    };

    static const rate_entry_t rates[] = {
        { 8000,   0, 0, 5 }, // 48000 * 1 / 6
        { 11025,  1, 0, 3 }, // 44100 * 1 / 4
        { 16000,  0, 0, 2 }, // 48000 * 1 / 3
        { 22050,  1, 0, 1 }, // 44100 * 1 / 2
        { 32000,  0, 1, 2 }, // 48000 * 2 / 3
        { 44100,  1, 0, 0 }, // 44100 * 1 / 1
        { 48000,  0, 0, 0 }, // 48000 * 1 / 1
        { 88200,  1, 1, 0 }, // 44100 * 2 / 1
        { 96000,  0, 1, 0 }, // 48000 * 2 / 1
        { 176400, 1, 3, 0 }, // 44100 * 4 / 1
        { 192000, 0, 3, 0 }, // 48000 * 4 / 1
    };

    for (size_t i = 0; i < sizeof(rates) / sizeof(rates[0]); i++) {
        if (rates[i].rate == sample_rate) {
            out_fmt.base = rates[i].base;
            out_fmt.mult = rates[i].mult;
            out_fmt.div  = rates[i].div;
            return true;
        }
    }

    return false;
}

namespace drivers {
    hda_driver_t::hda_driver_t(pci_device_t* device) : base_driver_t(device) {
        this->device_header = (pci::PCIHeader0*)device->header;
    }

    hda_driver_t::~hda_driver_t() {
        this->corb.uninitialize();
        this->rirb.uninitialize();
    }

    void hda_driver_t::load_capabilities() {
        this->global_capabilities.raw = _read_reg_dword(HDA_REG_GCAP);
    }

    void hda_driver_t::print_capabilities() {
        kprintf("[HDA] Global Capabilities: \n");
        kprintf("64 bit Addressing Support: %d\n", this->global_capabilities.full_addressing_supported);

        uint8_t nsdo_translation[] = {
            1, 2, 4, 0
        };

        kprintf("Number of Serial Data Out Signals: %d\n", nsdo_translation[this->global_capabilities.nsdo]);
        kprintf("Bidirectional Streams Supported: %d\n", this->global_capabilities.bss);
        kprintf("Input Streams Supported: %d\n", this->global_capabilities.iss);
        kprintf("Output Streams Supported: %d\n", this->global_capabilities.oss);
    }

    bool hda_driver_t::reset_controller() {
        uint32_t gctl = this->_read_reg_dword(HDA_REG_GCTL);

        if ((gctl & HDA_BIT_GCTL_CRST) != 0) {
            // Put it into reset if its not already
            gctl &= ~HDA_BIT_GCTL_CRST;
            this->_write_reg_dword(HDA_REG_GCTL, gctl);

            int timeout = 100;
            while ((this->_read_reg_dword(HDA_REG_GCTL) & HDA_BIT_GCTL_CRST) && timeout > 0) {
                Sleep(1);
                timeout --;
            }

            if ((this->_read_reg_dword(HDA_REG_GCTL) & HDA_BIT_GCTL_CRST)) return false;
        }

        gctl |= HDA_BIT_GCTL_CRST; // Pull it out of reset
        this->_write_reg_dword(HDA_REG_GCTL, gctl);

        int timeout = 100;
        while ((this->_read_reg_dword(HDA_REG_GCTL) & HDA_BIT_GCTL_CRST) == 0 && timeout > 0) {
            Sleep(1);
            timeout --;
        }

        if ((this->_read_reg_dword(HDA_REG_GCTL) & HDA_BIT_GCTL_CRST) == 0) return false;


        uint16_t statests = 0;
        int statests_timeout = 100;
        while ((statests = this->_read_reg_word(HDA_REG_STATESTS)) == 0 && statests_timeout-- > 0) {
            Sleep(1);
        }
        if (statests == 0) {
            kprintf("[HDA] No codecs reported in STATESTS\n");
            return false;
        }

        
        this->valid_codec_bitfield = statests;
        this->_write_reg_word(HDA_REG_STATESTS, statests); // Reset the register
        
        return true;
    }

    void hda_driver_t::setup_interrupts() {
        int requested = 1;

        this->allocated_irqs = this->device->allocate_interrupts(requested);
        if (this->allocated_irqs == 0) {
            kprintf("[HDA] Could not allocate any interrupts!\n");
            return;
        }

        this->device->register_interrupt_handler(0, hda_irq_handler, this, 0);

        // Set it to trigger an interrupt for every 1 response in the RIRB
        this->_write_reg_word(HDA_REG_RINTCNT, 1);

        // Set it to trigger on RIRB
        uint8_t rirb_ctl = this->_read_reg_byte(HDA_REG_RIRBCTL);
        this->_write_reg_byte(HDA_REG_RIRBCTL, rirb_ctl | HDA_BIT_RIRBCTL_RINTCTL);

        // Clear stale status bits (RW1C)
        this->_write_reg_byte(HDA_REG_CORBSTS, 0x01);
        this->_write_reg_byte(HDA_REG_RIRBSTS, 0x05);

        // Enable global & controller interrupts
        this->_write_reg_dword(HDA_REG_INTCTL, HDA_BIT_INTCTL_GIE | HDA_BIT_INTCTL_CIE);
    }
    
    void hda_driver_t::handle_interrupt() {
        uint32_t intsts = this->_read_reg_dword(HDA_REG_INTSTS);
        if (!(intsts & HDA_BIT_INTSTS_GIS)) return;

        if (this->output_stream){
            int out_strm = this->global_capabilities.iss + this->output_stream->stream;

            if (intsts & HDA_BIT_INTSTS_SIS(out_strm)) {
                uint8_t sts = this->_read_reg_byte(HDA_REG_SDnSTS(out_strm));
                if (sts) {
                    this->_write_reg_byte(HDA_REG_SDnSTS(out_strm), sts); // RW1C clear
                    if (sts & (1U << 3)) serialf2("[HDA] FIFOE (FIFO Error)!\n");
                    if (sts & (1U << 4)) serialf2("[HDA] DESE (Descriptor Error)!\n");
                    if (sts & (1U << 2)) { // BCIS (Buffer Completion Interrupt Status)
                        this->output_stream->on_period_elapsed();
                    }
                }
            }
        }

        // If its a Controller Interrupt
        if (intsts & HDA_BIT_INTSTS_CIS) {
            // Check the RIRB Status (Resets on write)
            uint8_t rirbsts = this->_read_reg_byte(HDA_REG_RIRBSTS);
            if (rirbsts) {

                // Check if the INT Flag is set
                if (rirbsts & HDA_BIT_RIRBSTS_RINTFL) {
                    while (this->rirb.has_responses()) {
                        uint64_t res = this->rirb.read_response();

                        if ((res >> 32) & (1 << 4)) {
                            // Skip unsolicited responses (e.g. jack detected)
                            continue;
                        }

                        this->cmd_last_response = res;
                        __atomic_store_n(&this->cmd_response_ready, true, __ATOMIC_RELEASE);
                        task_t *waiter = this->cmd_waiter;

                        if (waiter) waiter->unblock();
                    }
                }


                // Check if it has Overrun
                if (rirbsts & HDA_BIT_RIRBSTS_RIRBOIS) {
                    kprintf("[HDA] RIRB Overrun detected!\n");
                }

                this->_write_reg_byte(HDA_REG_RIRBSTS, rirbsts);
            }

            // Check the CORB Status (Resets on write)
            uint8_t corbsts = this->_read_reg_byte(HDA_REG_CORBSTS);
            if (corbsts) {
                // It has only 1 bit, CMEI
                if (corbsts & 1) {
                    kprintf("[HDA] CORB Memory Error has been detected\n");
                }

                this->_write_reg_byte(HDA_REG_CORBSTS, corbsts);
            }
        }
    }

    bool hda_driver_t::send_verb(uint32_t verb, uint32_t &out_res, uint64_t timeout) {
        task_t *self = task_scheduler::get_current_task();

        this->cmd_mutex.lock();

        __atomic_store_n(&this->cmd_response_ready, false, __ATOMIC_RELEASE);
        this->cmd_waiter = self;

        if (self) self->prepare_sleep();

        this->corb.send(verb);

        // Wait for 2000 repetitions
        bool got_resp = false;
        for (int i = 0; i < 2000; i++) {
            got_resp = __atomic_load_n(&this->cmd_response_ready, __ATOMIC_ACQUIRE);

            if (got_resp) break;
            asm volatile("pause" ::: "memory");
        }

        // If it still hasn't responded, sleep
        if (!got_resp && self) {
            while (true) {
                got_resp = __atomic_load_n(&this->cmd_response_ready, __ATOMIC_ACQUIRE);

                if (got_resp) {
                    self->cancel_sleep();
                    break;
                }

                int res = self->commit_sleep(IO, timeout);
                if (res == -ETIMEDOUT) break;

                self->prepare_sleep();
            }
        } else if (self) {
            self->cancel_sleep();
        }

        this->cmd_waiter = nullptr;
        uint32_t res = this->cmd_last_response;
        got_resp = __atomic_load_n(&this->cmd_response_ready, __ATOMIC_ACQUIRE);

        this->cmd_mutex.unlock();

        if (got_resp) out_res = res;
        return got_resp;
    }

    void hda_driver_t::set_format(hda_format_t fmt){
        this->current_stream_fmt = fmt.raw;
        
        if (this->output_stream) {
            this->output_stream->set_format(fmt);
        }

        hda_output_path_t &p = this->output_paths[this->active_output_index];
        uint32_t res = 0;
        this->send_verb(hda_make_verb4(p.cad, p.dac_nid, HDA_VERB_SET_CONV_FORMAT, fmt.raw), res, 100);
    }

    bool hda_driver_t::get_sub_node_count(uint8_t cad, uint8_t nid, uint8_t &starting_node, uint8_t &node_count) {
        uint32_t nodes = 0;
        
        if (!this->send_verb(hda_make_verb12(cad, nid, HDA_VERB_GET_PARAM, HDA_PARAM_SUB_NODE_COUNT), nodes, 100)) return false;
        // SUB_NODE_COUNT Response is:
        // Bits 23:16 : Starting Node Number
        // Bits 7:0   : Total Number of nodes

        starting_node = (nodes >> 16) & 0xFF;
        node_count = nodes & 0xFF;
        return true;
    }

    uint32_t hda_driver_t::get_node_type(uint8_t cad, uint8_t nid) {
        uint32_t res = 0;
        if (!this->send_verb(hda_make_verb12(cad, nid, HDA_VERB_GET_PARAM, HDA_PARAM_FUNC_GROUP_TYPE), res, 100)) return 0;
        return res;
    }

    uint32_t hda_driver_t::get_widget_cap(uint8_t cad, uint8_t wid) {
        uint32_t res = 0;
        if (!this->send_verb(hda_make_verb12(cad, wid, HDA_VERB_GET_PARAM, HDA_PARAM_AUDIO_WIDGET_CAP), res, 100)) return 0;
        return res;
    }

    void hda_driver_t::load_widget_connections(uint8_t cad, hda_discovered_widget_t *widget) {
        if (!widget->capabilities.connection_list) return; // No connections

        uint32_t len = 0;
        if (!this->send_verb(hda_make_verb12(cad, widget->wid, HDA_VERB_GET_PARAM, HDA_PARAM_CONN_LIST_LEN), len, 100)) {
            return;
        }

        // If bit 0x80 is set, the connection entries are 16 bits
        // Otherwise they are 8
        bool long_form = (len & 0x80) != 0;
        uint8_t count = len & 0x7F; // Filter the count
        if (count == 0) return; // List is empty

        uint8_t step = long_form ? 2 : 4; // Entries per response
        uint16_t range_bit = long_form ? 0x8000 : 0x80;
        uint16_t nid_mask = long_form ? 0x7FFF : 0x7F;

        uint16_t prev_nid = 0;
        for (uint8_t i = 0; i < count; i += step) {
            uint32_t entries = 0;
            if (!this->send_verb(hda_make_verb12(cad, widget->wid, HDA_VERB_GET_CONN_LIST_ENTRY, i), entries, 100)) {
                break;
            }

            for (int j = 0; j < step && (i + j) < count; j++) {
                uint16_t raw = long_form ? (uint16_t)((entries >> (j * 16)) & 0xFFFF) 
                                         : (uint16_t)((entries >> (j * 8)) & 0xFF);

                uint16_t nid = raw & nid_mask;
                bool is_range = (raw & range_bit) != 0;

                if (is_range && widget->input_count > 0) {
                    for (uint16_t r = prev_nid + 1; r <= nid && widget->input_count < (sizeof(widget->inputs) / sizeof(widget->inputs[0])); r++) {
                        widget->inputs[widget->input_count++] = r;
                    }
                } else if (widget->input_count < (sizeof(widget->inputs) / sizeof(widget->inputs[0]))) {
                    widget->inputs[widget->input_count++] = nid;
                }

                prev_nid = nid;
            }
        }
    }

    bool hda_driver_t::is_pin_plugged_in(uint8_t cad, uint8_t pin_nid, uint32_t cfg) {
        uint8_t port_conn = (cfg >> 30) & 0x3;
        if (port_conn == 2) return true; // Fixed internal device (e.g., speaker)
        if (port_conn == 1) return false; // Unconnected
        if (cfg & (1U << 8)) return true; // No Presence Detect override bit

        uint32_t pin_caps = 0;
        if (!this->send_verb(hda_make_verb12(cad, pin_nid, HDA_VERB_GET_PARAM, HDA_PARAM_PIN_CAPS), pin_caps, 100)) {
            return true; // Assume connected on timeout
        }
        if (!(pin_caps & (1U << 2))) {
            return true; // Pin does not support presence detect
        }

        uint32_t sense = 0;
        if (!this->send_verb(hda_make_verb12(cad, pin_nid, HDA_VERB_GET_PIN_SENSE, 0), sense, 100)) {
            return true;
        }
        return (sense & (1U << 31)) != 0;
    }

    bool hda_driver_t::compute_path(hda_discovered_node_t *afg, hda_discovered_widget_t *cur, bool *visited,
        uint8_t *stack, uint8_t depth, uint8_t &out_dac, uint8_t *out_chain, uint8_t &out_len)
    {

        // Stop on null, depth limit, or cycle
        if (!cur || depth >= 8 || visited[cur->wid]) {
            return false;
        }

        visited[cur->wid] = true;

        stack[depth] = cur->wid;

        // We reached an Audio Output (DAC)
        if (cur->type == AUDIO_OUTPUT) {
            out_dac = cur->wid;
            out_len = depth + 1;

            // Reverse stack[] so out_chain[0] is the DAC and out_chain[out_len - 1] is the Pin
            for (uint8_t i = 0; i < out_len; i++) {
                out_chain[i] = stack[depth - i];
            }
            return true;
        }

        // After the starting Pin (depth 0), only walk through Mixers and Selectors
        if (depth > 0 && cur->type != AUDIO_MIXER && cur->type != AUDIO_SELECTOR) {
            return false;
        }

        // Recurse into each upstream input widget
        for (uint8_t i = 0; i < cur->input_count; i++) {
            hda_discovered_widget_t *in_w = afg->get_widget_by_wid(cur->inputs[i]);
            if (this->compute_path(afg, in_w, visited, stack, depth + 1, out_dac, out_chain, out_len)) {
                return true;
            }
        }

        return false;
    }

    void hda_driver_t::collect_output_paths() {
        this->output_path_count = 0;
        this->active_output_index = -1;

        for (uint8_t cad = 0; cad < 15; cad++) {
            if (!this->discovered_codecs[cad].valid_codec) continue;

            auto &nodes = this->discovered_codecs[cad].discovered_nodes;
            nodes.lock();

            for (int i = 0; i < nodes.size(); i++) {
                hda_discovered_node_t *node = nodes.get(i);
                if (node->type != AUDIO_FUNCTION_GROUP) continue;

                // Gather candidate pins first so get_widget_by_wid() inside
                // compute_path() won't self-deadlock on discovered_widgets
                hda_discovered_widget_t *pins[MAX_OUTPUT_PATHS];
                int pin_count = 0;

                node->discovered_widgets.lock();
                for (int j = 0; j < node->discovered_widgets.size() && pin_count < MAX_OUTPUT_PATHS; j++) {
                    hda_discovered_widget_t *w = node->discovered_widgets.get(j);
                    if (w->type == PIN_COMPLEX && hda_output_pin_priority(w->configuration.raw) < 999) {
                        pins[pin_count++] = w;
                    }
                }
                node->discovered_widgets.unlock(); 

                for (int j = 0; j < pin_count && this->output_path_count < MAX_OUTPUT_PATHS; j++) {
                    hda_discovered_widget_t *pin = pins[j];

                    bool visited[256] = {};
                    uint8_t stack[8] = {};
                    uint8_t dac_nid = 0;
                    uint8_t chain[8] = {};
                    uint8_t chain_len = 0;

                    if (this->compute_path(node, pin, visited, stack, 0, dac_nid, chain, chain_len)) {
                        hda_output_path_t &p = this->output_paths[this->output_path_count++];
                        p.cad = cad;
                        p.afg_nid = node->nid;
                        p.pin_nid = pin->wid;
                        p.dac_nid = dac_nid;
                        p.device_type = pin->configuration.default_device;
                        p.priority = hda_output_pin_priority(pin->configuration.raw);
                        p.chain_len = chain_len;
                        
                        for (uint8_t k = 0; k < chain_len; k++) {
                            p.chain[k] = chain[k];
                        }

                        const char *dev_name = (p.device_type == 0x1) ? "Speaker"
                                            : (p.device_type == 0x2) ? "HP Out"
                                            : "Line Out";
                        stringf(this->output_path_names[this->output_path_count - 1], 32,
                                "%s (Pin %d)", dev_name, p.pin_nid);
                    }
                }
            }
            nodes.unlock();
        }

        // Select the lowest priority score as the default active output
        int best_idx = -1;
        int best_prio = 999999;
        for (int i = 0; i < this->output_path_count; i++) {
            hda_discovered_node_t *node = this->discovered_codecs[this->output_paths[i].cad].get_node_by_nid(this->output_paths[i].afg_nid);
            hda_discovered_widget_t *pin = node->get_widget_by_wid(this->output_paths[i].pin_nid);
            
            bool is_connected = this->is_pin_plugged_in(this->output_paths[i].cad, pin->wid, pin->configuration.raw);
            if (this->output_paths[i].priority < best_prio && is_connected) {
                best_prio = this->output_paths[i].priority;
                best_idx = i;
            }
        }

        if (best_prio == 999999) {
            for (int i = 0; i < this->output_path_count; i++) {
                if (this->output_paths[i].priority < best_prio) {
                    best_prio = this->output_paths[i].priority;
                    best_idx = i;
                }
            }
        }
        this->active_output_index = best_idx;
    }

    void hda_driver_t::discover_widget(uint8_t cad, uint8_t nid, uint8_t wid) {
        uint32_t cap = this->get_widget_cap(cad, wid);
        
        hda_discovered_node_t *node = this->discovered_codecs[cad].get_node_by_nid(nid);
        if (!node) return;
        
        hda_discovered_widget_t *widget = new hda_discovered_widget_t();
        widget->capabilities.raw = cap;
        widget->type = (hda_widget_type_t)widget->capabilities.type;
        widget->wid = wid;


        this->load_widget_connections(cad, widget);

        if (widget->type == PIN_COMPLEX) {
            uint32_t cfg = 0;
            if (this->send_verb(hda_make_verb12(cad, wid, HDA_VERB_GET_CONFIG_DEFAULT, 0), cfg, 100)) {
                widget->configuration.raw = cfg;
            }
        }

        node->add_discovered_widget(widget);
    }

    void hda_driver_t::discover_node(uint8_t cad, uint8_t nid) {
        uint32_t type = get_node_type(cad, nid) & 0xFF;

        if (type == 0) return kprintf("[HDA] Discovery timed out for node (%d:%d)\n", cad, nid); // Timed out

        // Create an entry for this node
        hda_discovered_node_t *node = new hda_discovered_node_t();
        node->nid = nid;
        node->type = (hda_node_type_t)(type & 0xFF);

        this->discovered_codecs[cad].add_discovered_node(node);

        switch (type) {
            case 0x01: { // The node is an Audio Function Group
                if (!(this->valid_codec_bitfield & (1U << cad))) return;

                uint8_t first = 0;
                uint8_t count = 0;

                if (!this->get_sub_node_count(cad, nid, first, count)) return;
                
                for (int wid = first; wid < (first + count); wid++) {
                    this->discover_widget(cad, nid, wid);
                }
                break;
            }
        }
    }

    void hda_driver_t::discover_codecs() {
        for (uint8_t cad = 0; cad < 15; cad++) {
            if (!(this->valid_codec_bitfield & (1U << cad))) {
                this->discovered_codecs[cad].valid_codec = false;
                continue;
            }

            this->discovered_codecs[cad].valid_codec = true;
            this->discovered_codecs[cad].discovered_nodes = kstd::linked_list_t<hda_discovered_node_t *>();

            uint8_t first = 0;
            uint8_t count = 0;

            if (this->get_sub_node_count(cad, 0, first, count)) {

                for (int nid = first; nid < (first + count); nid++) {
                    this->discover_node(cad, nid);
                }
            } else {
                kprintf("[HDA] Codec %d: timed out\n", cad);
            }
        }
    }

    void hda_driver_t::set_amplifier_gain(uint8_t codec, uint8_t wid, bool output_select,
                                        bool left_enable, bool right_enable,
                                        uint8_t index, bool mute, uint8_t volume) {
        uint32_t capabilities = 0;
        uint8_t cap_param = output_select ? HDA_PARAM_OUTPUT_AMP_CAPS : HDA_PARAM_INPUT_AMP_CAPS;
        this->send_verb(hda_make_verb12(codec, wid, HDA_VERB_GET_PARAM, cap_param), capabilities, 100);
        if (capabilities == 0 && this->active_output_index >= 0) {
            uint8_t afg_nid = this->output_paths[this->active_output_index].afg_nid;
            this->send_verb(hda_make_verb12(codec, afg_nid, HDA_VERB_GET_PARAM, cap_param), capabilities, 100);
        }

        uint16_t payload = 0;
        if (output_select) payload |= (1 << 15);
        if (!output_select) payload |= (1 << 14);
        if (left_enable) payload |= (1 << 13);
        if (right_enable) payload |= (1 << 12);
        payload |= (index & 0xF) << 8;

        uint8_t offset        = capabilities & 0x7F;
        uint8_t num_steps     = (capabilities >> 8) & 0x7F;
        uint8_t step_size_qdb = ((capabilities >> 16) & 0x7F) + 1; // 0.25 dB units
        bool mute_capable     = (capabilities & (1U << 31)) != 0;

        uint8_t vol = (volume > 100) ? 100 : volume;
        uint8_t gain = 0;

        if (mute || vol == 0) {
            if (mute_capable) payload |= (1 << 7);
        } else if (num_steps > 0) {
            // Use 0 dB offset as 100% if valid; otherwise fall back to num_steps
            uint8_t unity_step = (offset > 0 && offset <= num_steps) ? offset : num_steps;

            // 40 qdB (10 dB) per halving = perceived loudness halving
            // (use 24 instead of 40 for 6 dB/halving = amplitude-linear)
            uint32_t atten_qdb = (uint32_t)((log2(100.0) - log2((double)vol)) * 40.0);
            uint32_t steps_down = (atten_qdb + (step_size_qdb / 2)) / step_size_qdb;

            gain = (steps_down >= unity_step) ? 0 : (uint8_t)(unity_step - steps_down);
        }

        payload |= (gain & 0x7F);

        uint32_t res = 0;
        this->send_verb(hda_make_verb4(codec, wid, HDA_VERB_SET_AMP_GAIN_MUTE, payload), res, 100);
    }

    void hda_driver_t::set_pin_widget_control(uint8_t codec, uint8_t wid, bool h_phn_enable, bool out_enable, bool in_enable) {
        uint8_t payload = 0;
        if (h_phn_enable) payload |= (1 << 7);
        if (out_enable) payload |= (1 << 6);
        if (in_enable) payload |= (1 << 5);

        uint32_t res = 0;
        this->send_verb(hda_make_verb12(codec, wid, HDA_VERB_SET_PIN_WIDGET_CTL, payload), res, 100);
    }

    void hda_driver_t::enable_output_path(const hda_output_path_t &path) {
        hda_discovered_node_t *afg = this->discovered_codecs[path.cad].get_node_by_nid(path.afg_nid);
        if (!afg) return;

        uint32_t res = 0;

        // Power On the AFG
        this->send_verb(hda_make_verb12(path.cad, path.afg_nid, HDA_VERB_SET_POWER_STATE, 0x00), res, 100);

        for (uint8_t i = 0; i < path.chain_len; i++) {
            uint8_t wid = path.chain[i];
            hda_discovered_widget_t *w = afg->get_widget_by_wid(wid);
            if (!w) continue;

            // Power On the widget (D0)
            this->send_verb(hda_make_verb12(path.cad, wid, HDA_VERB_SET_POWER_STATE, 0x00), res, 100);

            // Select upstream index on multi-input Pins / Selectors
            if (i > 0 && w && (w->type == PIN_COMPLEX || w->type == AUDIO_SELECTOR) && w->input_count > 1) {
                uint8_t prev_wid = path.chain[i - 1];

                for (uint8_t idx = 0; idx < w->input_count; idx++) {
                    if (w->inputs[idx] == prev_wid) {
                        this->send_verb(hda_make_verb12(path.cad, wid, HDA_VERB_SET_CONN_SELECT, idx), res, 100);
                        break;
                    }
                }
            } else if (i > 0 && w->type == AUDIO_MIXER) {
                uint8_t prev_wid = path.chain[i - 1];
                for (uint8_t idx = 0; idx < w->input_count; idx++) {
                    if (w->inputs[idx] == prev_wid) {
                        this->set_amplifier_gain(path.cad, wid, false, true, true, idx, false, 100);
                        break;
                    }
                }
            }

            // Unmute the output amp
            if (w->capabilities.output_amp) {
                this->set_amplifier_gain(path.cad, wid, true, true, true, 0,
                                        this->master_muted, this->master_vol_left);
            }
        }

        // Enable the pin output
        this->set_pin_widget_control(path.cad, path.pin_nid, path.device_type == 0x2, true, false);

        // Enable external amp (EAPD) if the codec supports it
        this->send_verb(hda_make_verb12(path.cad, path.pin_nid, HDA_VERB_SET_EAPD_BTL_ENABLE, 0x02), res, 100);
    }

    void hda_driver_t::set_stream_tag(int tag) {
        this->current_stream_tag = tag;
        auto path = this->output_paths[this->active_output_index];

        // Set the stream's tag
        this->output_stream->set_stream_tag(tag);

        // Attach the dac to the stream
        uint32_t res = 0;
        uint8_t param = (uint8_t)((this->current_stream_tag << 4) | 0);
        this->send_verb(hda_make_verb12(path.cad, path.dac_nid, HDA_VERB_SET_CONV_STREAM_CHANNEL, param), res, 100);
    }

    void hda_driver_t::disable_output_path(const hda_output_path_t &path) {
        uint32_t res = 0;

        // Disable Pin output driver and external amp
        this->set_pin_widget_control(path.cad, path.pin_nid, false, false, false);
        this->send_verb(hda_make_verb12(path.cad, path.pin_nid, HDA_VERB_SET_EAPD_BTL_ENABLE, 0x00), res, 100);

        // Mute the Pin's output amp
        this->set_amplifier_gain(path.cad, path.pin_nid, true, true, true, 0, true, 0);

        // Detach the DAC from stream tag (In case it is set up for streaming)
        this->send_verb(hda_make_verb12(path.cad, path.dac_nid, HDA_VERB_SET_CONV_STREAM_CHANNEL, 0x00), res, 100);
    }
    
    bool hda_driver_t::switch_output_path(int index) {
        if (index < 0 || index >= this->output_path_count) return false;
        if (index == this->active_output_index) return true;

        if (this->active_output_index >= 0) {
            this->disable_output_path(this->output_paths[this->active_output_index]);
        }

        const hda_output_path_t &new_p = this->output_paths[index];
        this->enable_output_path(new_p);

        if (this->current_stream_tag != 0) {
            uint32_t dummy = 0;
            this->send_verb(hda_make_verb12(new_p.cad, new_p.dac_nid, HDA_VERB_SET_CONV_STREAM_CHANNEL,
                                            (this->current_stream_tag << 4) | 0), dummy, 100);
            this->send_verb(hda_make_verb4(new_p.cad, new_p.dac_nid, HDA_VERB_SET_CONV_FORMAT,
                                        this->current_stream_fmt), dummy, 100);
        }

        this->active_output_index = index;
        return true;
    }
    
    bool hda_driver_t::init_device() {
        uint64_t cmd = this->device_header->Header.command;
        cmd |= PCI_CMD_BUS_MASTER | PCI_CMD_MEMORY; // Enable bus mastering & memory space
        this->device_header->Header.command = cmd;

        this->device_base = pci::get_device_bar(device->header, 0);

        if (!this->reset_controller()) {
            kprintf("\e[0;31m[HDA]\e[0m Could not reset the controller\n");
            return false;
        }

        uint8_t min = this->_read_reg_byte(HDA_REG_VMIN);
        uint8_t maj = this->_read_reg_byte(HDA_REG_VMAJ);

        kprintf("[HDA] Device Version %d.%d\n", maj, min);

        load_capabilities();
        print_capabilities();
        
        this->output_stream = new hda_out_stream_t(0, this);

        corb.initialize(this);
        rirb.initialize(this);

        setup_interrupts();

        Sleep(500);
        this->discover_codecs();

        this->collect_output_paths();

        this->current_stream_tag = 1;
        this->current_stream_fmt = 0;
        
        kprintf("[HDA] Sound card initialized\n");


        return true;
    }

    void hda_driver_t::print_discoveries() {
        for (int cad = 0; cad < 15; cad++) {
            if (!this->discovered_codecs[cad].valid_codec) continue;

            kprintf("Codec %d: \\\n", cad);

            this->discovered_codecs[cad].discovered_nodes.lock();
            for (int nid = 0; nid < this->discovered_codecs[cad].discovered_nodes.size(); nid++) {
                hda_discovered_node_t *node = this->discovered_codecs[cad].discovered_nodes.get(nid);
 
                kprintf("          -> ");
                kprintf("Node [%d] is %s\n", node->nid, node->type == AUDIO_FUNCTION_GROUP ? "an Audio Function Group" : "Vendor Defined");

                node->discovered_widgets.lock();
                for (int wid = 0; wid < node->discovered_widgets.size(); wid++) {
                    hda_discovered_widget_t *widget = node->discovered_widgets.get(wid);

                    const char *decode_name[] = {
                        "Audio Output",
                        "Audio Input",
                        "Audio Mixer",
                        "Audio Selector",
                        "Pin Complex",
                        "Power Widget",
                        "Volume Knob",
                        "Beep Generator",
                        "Reserved",
                        "Reserved",
                        "Reserved",
                        "Reserved",
                        "Reserved",
                        "Reserved",
                        "Reserved",
                        "Vendor Defined"
                    };

                    kprintf("                    -> Widget [%d] is a %s", widget->wid, decode_name[widget->type]);
                    if (widget->input_count > 0) {
                        kprintf(" (inputs: ");
                        for (uint8_t i = 0; i < widget->input_count; i++) {
                            kprintf("%d%s", widget->inputs[i], (i + 1 < widget->input_count) ? ", " : "");
                        }
                        kprintf(")");
                    }

                    if (widget->type == PIN_COMPLEX) {
                        uint8_t port_conn = widget->configuration.port_connectivity; // 0=Jack, 1=None, 2=Fixed, 3=Both
                        uint8_t dev_type  = widget->configuration.default_device;

                        const char *conn_names[4] = { "Jack", "Unconnected", "Fixed", "Both" };
                        const char *dev_names[16] = {
                            "Line Out", "Speaker", "HP Out", "CD", "SPDIF Out", "Digital Other Out",
                            "Modem Line", "Modem Handset", "Line In", "Aux", "Mic In", "Telephony",
                            "SPDIF In", "Digital Other In", "Reserved", "Other"
                        };

                        kprintf(" [%s, %s, cfg=0x%x]", conn_names[port_conn], dev_names[dev_type], widget->configuration.raw);
                    }
                    kprintf("\n");
                }
                node->discovered_widgets.unlock();
            }
            this->discovered_codecs[cad].discovered_nodes.unlock();
        }
    }

    bool hda_driver_t::start_device() {
        
        /*this->print_discoveries();

        for (int i = 0; i < this->output_path_count; i++) {
            kprintf("Codec: %d, AFG: %d, Pin: %d, DAC: %d, Priority: %d\n", 
                this->output_paths[i].cad, this->output_paths[i].afg_nid, this->output_paths[i].pin_nid,
                this->output_paths[i].dac_nid, this->output_paths[i].priority
            );
        }*/

        if (this->active_output_index >= 0) {
            this->enable_output_path(this->output_paths[this->active_output_index]);
        }

        this->output_stream->allocate_stream();

        this->set_stream_tag(1);

        drivers::alsa::install_device(this);
        
        kprintf("[HDA] Sound card started\n");
        return true;
    }

    bool hda_driver_t::shutdown_device() {
        return true;
    }

    bool hda_driver_t::start_output() {
        if (!this->output_stream || this->active_output_index < 0) return false;

        // Make sure the active DAC is bound to the current stream tag & format
        this->set_stream_tag(this->current_stream_tag ? this->current_stream_tag : 1);
        if (this->current_stream_fmt != 0) {
            hda_format_t fmt;
            fmt.raw = this->current_stream_fmt;
            this->set_format(fmt);
        }

        this->output_stream->start();
        return true;
    }

    void hda_driver_t::stop_output() {
        if (!this->output_stream) return;

        this->output_stream->stop();

        // Detach the DAC so no stale audio leaks if the path stays powered
        if (this->active_output_index >= 0) {
            const hda_output_path_t &p = this->output_paths[this->active_output_index];
            uint32_t res = 0;
            this->send_verb(hda_make_verb12(p.cad, p.dac_nid, HDA_VERB_SET_CONV_STREAM_CHANNEL, 0x00), res, 100);
        }
    }

    int hda_driver_t::write_output(const uint8_t *data, uint32_t len) {
        if (!this->output_stream || !data || len == 0) return 0;
        return this->output_stream->write(data, len);
    }

    snd_ctl_card_info hda_driver_t::get_info() {
        snd_ctl_card_info info;
        info.card = this->card_index;
        memcpy(&info.driver, "Intel HDA", 10);
        memcpy(&info.id, "ALSA SND ID", 12);
        memcpy(&info.longname, "Intel High Definition Audio compatible card", 44);
        memcpy(&info.mixername, "Mixer Name", 11);
        memcpy(&info.name, "Intel High Definition Audio", 28);
        
        return info;
    }

    void hda_driver_t::fill_pcm_info(snd_pcm_info &pcm_info) {
        if (pcm_info.stream == 0 /* PLAYBACK */) {
            pcm_info.card = this->card_index;
            memcpy(&pcm_info.id, "Intel HDA Playback", 19);
            memcpy(&pcm_info.name, "Intel High Definition Audio Playback", 37);
            memcpy(&pcm_info.subname, "HDA Playback Subname", 21);
            pcm_info.dev_class = SNDRV_PCM_CLASS_GENERIC;
            pcm_info.dev_subclass = SNDRV_PCM_SUBCLASS_GENERIC_MIX;
            pcm_info.subdevices_count = 1;
            pcm_info.subdevices_avail = 1;
        } else if (pcm_info.stream == 1 /* CAPTURE */) {
            pcm_info.card = this->card_index;
            memcpy(&pcm_info.id, "Intel HDA Capture", 18);
            memcpy(&pcm_info.name, "Intel High Definition Audio Capture", 36);
            memcpy(&pcm_info.subname, "HDA Capture Subname", 20);
            pcm_info.dev_class = SNDRV_PCM_CLASS_GENERIC;
            pcm_info.dev_subclass = SNDRV_PCM_SUBCLASS_GENERIC_MIX;
            pcm_info.subdevices_count = 1;
            pcm_info.subdevices_avail = 1;
        }
    }

    

    bool hda_driver_t::get_pcm_hardware(int device, int stream, snd_pcm_hardware &hw) {
        if (device != 0 || stream != 0 || this->active_output_index < 0) return false;

        const auto &p = this->output_paths[this->active_output_index];
        auto *afg = this->discovered_codecs[p.cad].get_node_by_nid(p.afg_nid);
        auto *dac = afg ? afg->get_widget_by_wid(p.dac_nid) : nullptr;
        if (!dac) return false;

        uint8_t target = dac->capabilities.format_override ? p.dac_nid : p.afg_nid;
        uint32_t param = 0;
        this->send_verb(hda_make_verb12(p.cad, target, HDA_VERB_GET_PARAM, HDA_PARAM_PCM_SIZE_RATE), param, 100);

        hw = {};
        hw.info = SNDRV_PCM_INFO_INTERLEAVED | SNDRV_PCM_INFO_BLOCK_TRANSFER;

        if (param & (1U << 17)) hw.formats |= SNDRV_PCM_FMTBIT_S16_LE;
        if (param & (1U << 19)) hw.formats |= SNDRV_PCM_FMTBIT_S24_LE;
        if (param & (1U << 20)) hw.formats |= SNDRV_PCM_FMTBIT_S32_LE;

        if (param & (1U << 0))  hw.rates |= SNDRV_PCM_RATE_8000;
        if (param & (1U << 1))  hw.rates |= SNDRV_PCM_RATE_11025;
        if (param & (1U << 2))  hw.rates |= SNDRV_PCM_RATE_16000;
        if (param & (1U << 3))  hw.rates |= SNDRV_PCM_RATE_22050;
        if (param & (1U << 4))  hw.rates |= SNDRV_PCM_RATE_32000;
        if (param & (1U << 5))  hw.rates |= SNDRV_PCM_RATE_44100;
        if (param & (1U << 6))  hw.rates |= SNDRV_PCM_RATE_48000;
        if (param & (1U << 7))  hw.rates |= SNDRV_PCM_RATE_88200;
        if (param & (1U << 8))  hw.rates |= SNDRV_PCM_RATE_96000;
        if (param & (1U << 9))  hw.rates |= SNDRV_PCM_RATE_176400;
        if (param & (1U << 10)) hw.rates |= SNDRV_PCM_RATE_192000;

        hw.rate_min         = 8000;
        hw.rate_max         = 192000;
        hw.channels_min     = 1;
        hw.channels_max     = (((uint32_t)dac->capabilities.channel_cnt_ext << 1) | dac->capabilities.channel_cnt_lsb) + 1;
        hw.periods_min      = 32;
        hw.periods_max      = HDA_MAX_BDL_ENTRIES;
        hw.period_bytes_min = 128;
        hw.period_bytes_max = 65536;
        hw.buffer_bytes_max = HDA_MAX_BUFFER_BYTES;
        hw.period_align     = 128;
        return true;
    }

    int hda_driver_t::pcm_hw_params(int device, int stream, const snd_pcm_runtime_params &params) {
        if (device != 0 || stream != 0) return -ENODEV;

        uint8_t bits = 16;
        if (params.format == SNDRV_PCM_FORMAT_S24_LE) bits = 24;
        else if (params.format == SNDRV_PCM_FORMAT_S32_LE) bits = 32;
        else if (params.format != SNDRV_PCM_FORMAT_S16_LE) return -EINVAL;

        hda_format_t fmt;
        if (!hda_make_format(params.rate, bits, (uint8_t)params.channels, fmt)) return -EINVAL;

        this->output_stream->configure_buffer(params.periods, params.period_bytes);
        this->set_format(fmt);

        return 0;
    }

    int hda_driver_t::pcm_prepare(int device, int stream) {
        if (device != 0 || stream != 0) return -ENODEV;
        this->stop_output();
        this->output_stream->reset_pointers();
        return 0;
    }

    int hda_driver_t::pcm_start(int device, int stream) {
        if (device != 0 || stream != 0) return -ENODEV;
        return this->start_output() ? 0 : -EIO;
    }

    int hda_driver_t::pcm_stop(int device, int stream) {
        if (device != 0 || stream != 0) return -ENODEV;
        this->stop_output();
        return 0;
    }

    int hda_driver_t::pcm_write(int device, const uint8_t *data, uint32_t len) {
        if (device != 0) return -ENODEV;
        return this->write_output(data, len);
    }

    uint32_t hda_driver_t::pcm_buffered_bytes(int device) {
        if (device != 0 || !this->output_stream) return 0;
        return this->output_stream->get_buffered_bytes();
    }

    void hda_driver_t::apply_active_output_gain() {
        if (this->active_output_index < 0) return;
        const hda_output_path_t &p = this->output_paths[this->active_output_index];

        for (uint8_t i = 0; i < p.chain_len; i++) {
            uint8_t wid = p.chain[i];
            if (this->master_vol_left == this->master_vol_right) {
                this->set_amplifier_gain(p.cad, wid, true, true, true, 0,
                                        this->master_muted, this->master_vol_left);
            } else {
                this->set_amplifier_gain(p.cad, wid, true, true, false, 0,
                                        this->master_muted, this->master_vol_left);
                this->set_amplifier_gain(p.cad, wid, true, false, true, 0,
                                        this->master_muted, this->master_vol_right);
            }
        }
    }

    void hda_driver_t::get_master_volume(uint8_t &left, uint8_t &right) {
        left  = this->master_vol_left;
        right = this->master_vol_right;
    }

    void hda_driver_t::set_master_volume(uint8_t left, uint8_t right) {
        this->master_vol_left  = (left  > 100) ? 100 : left;
        this->master_vol_right = (right > 100) ? 100 : right;
        this->apply_active_output_gain();
    }

    bool hda_driver_t::get_master_mute() {
        return this->master_muted;
    }

    void hda_driver_t::set_master_mute(bool mute) {
        this->master_muted = mute;
        this->apply_active_output_gain();
    }

    int hda_driver_t::get_output_count() {
        return this->output_path_count;
    }

    const char *hda_driver_t::get_output_name(int index) {
        if (index < 0 || index >= this->output_path_count) return nullptr;
        return this->output_path_names[index];
    }

    int hda_driver_t::get_active_output() {
        return this->active_output_index;
    }

    bool hda_driver_t::set_active_output(int index) {
        if (!this->switch_output_path(index)) return false;
        this->apply_active_output_gain();
        return true;
    }

    bool hda_driver_t::pcm_take_xrun(int device) {
        return this->output_stream->take_xrun();
    }
}
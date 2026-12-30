#pragma once
#include <stdint.h>

#include <structures/lists/linked_list.h>

namespace drivers {
    struct hda_global_capabilities {
        union {
            uint16_t raw;

            struct {
                uint16_t full_addressing_supported : 1; // Whether it supports 64 bit addressing
                uint16_t nsdo : 2;   // Number of Serial Data Out Signals (NSDO):
                                    //  00: 1 SDO
                                    //  01: 2 SDOs
                                    //  10: 4 SDOs
                                    //  11: Reserved

                uint16_t bss : 5; // Bidirectional Streams Supported
                uint16_t iss : 4; // Input Streams Supported
                uint16_t oss : 4; // Output Streams Supported
            } __attribute__(( packed ));
        };
    } __attribute__(( packed) );


    enum hda_node_type_t : uint8_t {
        AUDIO_FUNCTION_GROUP = 1,
        VENDOR_DEFINED_MODEM_FUNCTION_GROUP = 2,
    };

    enum hda_widget_type_t : uint8_t {
        AUDIO_OUTPUT = 0,
        AUDIO_INPUT = 1,
        AUDIO_MIXER = 2,
        AUDIO_SELECTOR = 3,
        PIN_COMPLEX = 4,
        POWER_WIDGETS = 5,
        VOLUME_KNOB = 6,
        BEEP_GENERATOR = 7,
        VENDOR_DEFINED = 0xF,
    };

    struct hda_widget_capabilities_t {
        union {
            uint32_t raw;
            struct {
                uint8_t channel_cnt_lsb : 1; // Could also count as stereo.
                uint8_t input_amp : 1;
                uint8_t output_amp : 1;
                uint8_t amp_parameter_override : 1;
                uint8_t format_override : 1;
                uint8_t stripe : 1;
                uint8_t proc_widget : 1;
                uint8_t unsol_capable : 1;
                uint8_t connection_list : 1;
                uint8_t digital : 1;
                uint8_t power_control : 1;
                uint8_t left_right_swap : 1;
                uint8_t cp_caps : 1;
                uint8_t channel_cnt_ext : 3; // An extention to channel_cnt_lsb. Total channel count
                uint8_t delay : 4;
                uint8_t type : 4;
                uint8_t rsv : 8;
            } __attribute__((packed));
        };
    } __attribute__((packed));

    struct hda_pin_widget_configuration_t {
        union {
            uint32_t raw;

            struct {
                uint8_t sequence : 4;
                uint8_t default_associasion : 4;
                uint8_t misc : 4;
                uint8_t color : 4;
                uint8_t connection_type : 4;
                uint8_t default_device : 4;
                uint8_t location : 6;
                uint8_t port_connectivity : 2;
            } __attribute__((packed));
        };
        
    } __attribute__((packed));

    struct hda_discovered_widget_t {
        hda_widget_type_t type;
        uint8_t wid;

        hda_widget_capabilities_t capabilities;
        hda_pin_widget_configuration_t configuration;

        uint16_t inputs[32];
        uint8_t input_count = 0;
    };

    struct hda_discovered_node_t {
        hda_node_type_t type;
        uint8_t nid;

        kstd::linked_list_t<hda_discovered_widget_t *> discovered_widgets;

        inline hda_discovered_widget_t *get_widget_by_wid(uint8_t wid) {
            discovered_widgets.lock();
            
            for (int i = 0; i < discovered_widgets.size(); i++) {
                hda_discovered_widget_t *widget = discovered_widgets.get(i);

                if (widget->wid == wid) {
                    discovered_widgets.unlock();
                    return widget;
                }
            }

            discovered_widgets.unlock();
            return nullptr;
        }

        inline void add_discovered_widget(hda_discovered_widget_t *widget) {
            discovered_widgets.lock();
            discovered_widgets.add(widget);
            discovered_widgets.unlock();
        }
    };

    struct hda_discovered_codec_t {
        bool valid_codec;

        kstd::linked_list_t<hda_discovered_node_t *> discovered_nodes;

        inline hda_discovered_node_t *get_node_by_nid(uint8_t nid) {
            discovered_nodes.lock();
            
            for (int i = 0; i < discovered_nodes.size(); i++) {
                hda_discovered_node_t *node = discovered_nodes.get(i);

                if (node->nid == nid) {
                    discovered_nodes.unlock();
                    return node;
                }
            }

            discovered_nodes.unlock();
            return nullptr;
        }

        inline void add_discovered_node(hda_discovered_node_t *node) {
            discovered_nodes.lock();
            discovered_nodes.add(node);
            discovered_nodes.unlock();
        }
    };

    struct hda_output_path_t {
        uint8_t cad;
        uint8_t afg_nid;
        uint8_t pin_nid;
        uint8_t dac_nid;
        uint8_t device_type;
        int priority;
        uint8_t chain[8];
        uint8_t chain_len = 0;
    };
}
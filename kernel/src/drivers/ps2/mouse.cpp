#include <drivers/ps2/mouse.h>
#include <drivers/ps2/ps2.h>
#include <kstdio.h>
#include <cstr.h>
#include <drivers/timers/common.h>
#include <evcodes.h>

namespace ps2_mouse {
    uint8_t port = 0;
    uint8_t mouse_id = 0;
    evdev_t *mouse_evdev = nullptr;

    uint8_t current_packet_id = 0;

    ps2_mouse_byte_1 byte_1;
    uint8_t x_movement; // Second byte
    uint8_t y_movement; // Third byte
    ps2_mouse_byte_4 byte_4;

    ps2_mouse_byte_1 last_byte_1_state;
    ps2_mouse_byte_4 last_byte_4_state;


    void packet_completed() {
        if (byte_1.x_overflow || byte_1.y_overflow) {
            last_byte_1_state = byte_1;
            last_byte_4_state = byte_4;
            return;
        }

        bool any_pushed = false;
        struct input_event ev;
        memset(&ev, 0, sizeof(ev));

        uint64_t mono_ns = get_monotonic_counter();
        ev.time.tv_sec = (time_t)(mono_ns / 1000000000ULL);
        ev.time.tv_usec = (suseconds_t)((mono_ns / 1000ULL) % 1000000ULL);

        if (x_movement != 0) {
            int32_t x = (int32_t)x_movement;
            if (byte_1.x_sign) {
                x |= (int32_t)0xFFFFFF00;
            }
            ev.type = EV_REL;
            ev.code = REL_X;
            ev.value = x;
            mouse_evdev->push_event(&ev);
            any_pushed = true;
        }

        if (y_movement != 0) {
            int32_t y = (int32_t)y_movement;
            if (byte_1.y_sign) {
                y |= (int32_t)0xFFFFFF00;
            }
            ev.type = EV_REL;
            ev.code = REL_Y;
            ev.value = -y;
            mouse_evdev->push_event(&ev);
            any_pushed = true;
        }

        if (mouse_id != 0 && byte_4.scroll_movement != 0) {
            uint8_t raw_z = (uint8_t)(byte_4.scroll_movement & 0x0F);
            int32_t dz = (raw_z & 0x08) ? (int32_t)(raw_z | 0xFFFFFFF0) : (int32_t)raw_z;

            if (mouse_id == 4 && (dz == 2 || dz == -2)) {
                ev.type = EV_REL;
                ev.code = REL_HWHEEL;
                ev.value = (dz > 0) ? 1 : -1;
                mouse_evdev->push_event(&ev);
                any_pushed = true;
            } else {
                ev.type = EV_REL;
                ev.code = REL_WHEEL;
                ev.value = dz;
                mouse_evdev->push_event(&ev);
                any_pushed = true;
            }
        }

        if (last_byte_1_state.left_btn != byte_1.left_btn) {
            ev.type = EV_KEY;
            ev.code = BTN_LEFT;
            ev.value = byte_1.left_btn ? 1 : 0;
            mouse_evdev->push_event(&ev);
            any_pushed = true;

            mouse_evdev->keys_down.lock();
            if (byte_1.left_btn) {
                mouse_evdev->keys_down.add(BTN_LEFT);
            } else {
                mouse_evdev->keys_down.remove(BTN_LEFT);
            }
            mouse_evdev->keys_down.unlock();
        }

        if (last_byte_1_state.right_btn != byte_1.right_btn) {
            ev.type = EV_KEY;
            ev.code = BTN_RIGHT;
            ev.value = byte_1.right_btn ? 1 : 0;
            mouse_evdev->push_event(&ev);
            any_pushed = true;

            mouse_evdev->keys_down.lock();
            if (byte_1.right_btn) {
                mouse_evdev->keys_down.add(BTN_RIGHT);
            } else {
                mouse_evdev->keys_down.remove(BTN_RIGHT);
            }
            mouse_evdev->keys_down.unlock();
        }

        if (last_byte_1_state.middle_btn != byte_1.middle_btn) {
            ev.type = EV_KEY;
            ev.code = BTN_MIDDLE;
            ev.value = byte_1.middle_btn ? 1 : 0;
            mouse_evdev->push_event(&ev);
            any_pushed = true;

            mouse_evdev->keys_down.lock();
            if (byte_1.middle_btn) {
                mouse_evdev->keys_down.add(BTN_MIDDLE);
            } else {
                mouse_evdev->keys_down.remove(BTN_MIDDLE);
            }
            mouse_evdev->keys_down.unlock();
        }

        if (mouse_id == 4) {
            if (last_byte_4_state.fourth_button != byte_4.fourth_button) {
                ev.type = EV_KEY;
                ev.code = BTN_SIDE;
                ev.value = byte_4.fourth_button ? 1 : 0;
                mouse_evdev->push_event(&ev);
                any_pushed = true;

                mouse_evdev->keys_down.lock();
                if (byte_4.fourth_button) {
                    mouse_evdev->keys_down.add(BTN_SIDE);
                } else {
                    mouse_evdev->keys_down.remove(BTN_SIDE);
                }
                mouse_evdev->keys_down.unlock();
            }

            if (last_byte_4_state.fifth_button != byte_4.fifth_button) {
                ev.type = EV_KEY;
                ev.code = BTN_EXTRA;
                ev.value = byte_4.fifth_button ? 1 : 0;
                mouse_evdev->push_event(&ev);
                any_pushed = true;

                mouse_evdev->keys_down.lock();
                if (byte_4.fifth_button) {
                    mouse_evdev->keys_down.add(BTN_EXTRA);
                } else {
                    mouse_evdev->keys_down.remove(BTN_EXTRA);
                }
                mouse_evdev->keys_down.unlock();
            }
        }

        if (any_pushed) {
            ev.type = EV_SYN;
            ev.code = SYN_REPORT;
            ev.value = 0;
            mouse_evdev->push_event(&ev);
        }

        last_byte_1_state = byte_1;
        last_byte_4_state = byte_4;
    }

    void mouse_isr() {
        int packet_length = (mouse_id == 0) ? 3 : 4;

        int data = ps2::read_res();
        if (data == 0x100) return; // Timed out

        switch (current_packet_id) {
            case 0:
                byte_1.raw = data;

                if (byte_1.always_one == 0) return; // Invalid packet
                break;
            case 1:
                x_movement = data;
                break;
            case 2:
                y_movement = data;
                break;
            case 3: 
                byte_4.raw = data;
                break;
        }

        current_packet_id++;

        if (current_packet_id == packet_length) packet_completed();

        current_packet_id %= packet_length;
    }

    void event_callback(void *context, input_event *event) {
        
    }

    bool set_sample_rate(int sample_rate) {
        int res = 0;
        int tries = 50;

        ps2::send_port_cmd(port, PS2_MOUSE_CMD_SET_SAMPLE_RATE);
        ps2::send_port_cmd(port, sample_rate);

        do {
            res = ps2::read_res();
            tries--;
        } while (res != 0xFA && tries > 0);

        return res == 0xFA;
    }

    int get_mouse_id() {
        ps2::send_port_cmd(port, PS2_MOUSE_CMD_GET_ID);
        int tries = 50;
        int res = 0;
        do {
            res = ps2::read_res();
            tries--;
        } while ((res == 0x100 || res == 0xFA) && tries > 0);

        return res;
    }

    void enable_scroll_wheel() {
        // Do the magic sequence!
        // 1: Set sample rate to 200
        if (!set_sample_rate(200)) {
            kprintf("[PS2 Mouse] Could not enable scroll wheel (Could not set sample rate to 200)\n");
        }

        // 2: Set the sample rate to 100
        if (!set_sample_rate(100)) {
            kprintf("[PS2 Mouse] Could not enable scroll wheel (Could not set sample rate to 100)\n");
        }

        // 3: Set the sample rate to 80
        if (!set_sample_rate(80)) {
            kprintf("[PS2 Mouse] Could not enable scroll wheel (Could not set sample rate to 80)\n");
        }

        // 4: Get the new ID!
        mouse_id = get_mouse_id();
    }

    void enable_five_buttons() {
        if (!set_sample_rate(200)) {
            kprintf("[PS2 Mouse] Could not enable five button mouse (Could not set sample rate to 200)\n");
        }

        if (!set_sample_rate(200)) {
            kprintf("[PS2 Mouse] Could not enable five button mouse (Could not set sample rate to 200)\n");
        }

        if (!set_sample_rate(80)) {
            kprintf("[PS2 Mouse] Could not enable five button mouse (Could not set sample rate to 80)\n");
        }

        mouse_id = get_mouse_id();
    }

    void enable_mouse() {
        ps2::send_port_cmd(port, PS2_DEV_ENABLE_SCANNING);

        int tries = 50;
        int res = 0;
        do {
            res = ps2::read_res();
            tries--;
        } while (res == 0x100 && tries > 0);

        if (res != 0xFA) {
            kprintf("[PS/2 Mouse] Could not enable scanning, response: %X\n", res);
        }
    }

    void init_mouse(uint8_t cport) {
        port = cport;

        uint16_t res = 0;
        ps2::send_port_cmd(port, PS2_MOUSE_CMD_RESET);

        int timeout = 50;
        do {
            res = ps2::read_res();
            timeout--;
        } while ((res & 0xFF) != 0xAA /* Reset Success */ && timeout > 0);

        if (res != 0xAA) {
            kprintf("[PS2 Mouse] Reset failed with error code: %X\n", res);
        }

        mouse_evdev = new evdev_t(event_callback, nullptr);
        mouse_evdev->supported_events_mask = (1 << EV_REL) | (1 << EV_KEY) | (1 << EV_SYN);
        strcpy(mouse_evdev->name, "PS/2 Standard Mouse");
        strcpy(mouse_evdev->location, "ps2/mouse");

        mouse_evdev->input_info.bustype = BUS_I8042;
        mouse_evdev->input_info.vendor = 0x2;
        mouse_evdev->input_info.product = 0x1;
        mouse_evdev->input_info.version = 0x100;

        memset(mouse_evdev->properties, 0, sizeof(mouse_evdev->properties));
        mouse_evdev->properties[INPUT_PROP_POINTER / 32] = (1 << INPUT_PROP_POINTER);

        mouse_evdev->supported_axis.add(REL_X);
        mouse_evdev->supported_axis.add(REL_Y);

        mouse_evdev->supported_buttons.add(BTN_LEFT);
        mouse_evdev->supported_buttons.add(BTN_RIGHT);
        mouse_evdev->supported_buttons.add(BTN_MIDDLE);
        
        // Enable the scroll wheel (If supported)
        enable_scroll_wheel();

        // Enable the 5 button mode (If supported)
        enable_five_buttons();

        // Update the evdev name
        if (mouse_id == 3) {
            strcpy(mouse_evdev->name, "PS/2 Standard Mouse with scroll wheel");
            mouse_evdev->input_info.product = 0x3;

            mouse_evdev->supported_axis.add(REL_HWHEEL);
        } else if (mouse_id == 4) {
            strcpy(mouse_evdev->name, "PS/2 Five button mouse");
            mouse_evdev->input_info.product = 0x4;

            mouse_evdev->supported_axis.add(REL_WHEEL);
            mouse_evdev->supported_axis.add(REL_HWHEEL);

            mouse_evdev->supported_buttons.add(BTN_SIDE);
            mouse_evdev->supported_buttons.add(BTN_EXTRA);
        }

        // Set the sample rate
        set_sample_rate(200);

        ps2::ps2_register_isr(port, mouse_isr);

        enable_mouse();
    }
}
#pragma once
#include <stdint.h>
#include <stddef.h>

/* A ps2 mouse sends 3 packets
 * The first one is the struct bellow
 * The second one is the X movement
 * The third one is the Y movement
 * 
 * If the mouse supports it and has been initialized
 * so that its mouse id is 3 or 4, it will send a 4th packet.
 * The forth will be one of the values bellow:
 * 0 - No scroll wheel movement
 * 1 - Vertical Scroll UP
 * 0xF - Vertical Scroll Down
 * 2 - Horizontal right click
 * 0xE - Horizontal left click
 * 
 * If the mouse is initialized / only has a scroll wheel the packet will only 
 * contain the above mentioned fields (bottom 4 bits)
 * 
 * Otherwise According to how many buttons it has the next 2 bits would be 4th & 5th button
 * (The left/right movement may not be that common anymore,
 * but they are mostly used for web browsing, to go forward/backwards)
 */

struct ps2_mouse_byte_1 {
    union {
        uint8_t raw;

        struct {
            uint8_t left_btn: 1;
            uint8_t right_btn: 1;
            uint8_t middle_btn: 1;
            uint8_t always_one: 1;
            uint8_t x_sign: 1;
            uint8_t y_sign: 1;
            uint8_t x_overflow: 1;
            uint8_t y_overflow: 1;
        };
    };
} __attribute__((packed));

static_assert(sizeof(ps2_mouse_byte_1) == 1);

struct ps2_mouse_byte_4 {
    union {
        uint8_t raw;
        struct {
            uint8_t scroll_movement: 4;
            uint8_t fourth_button: 1;
            uint8_t fifth_button: 1;
            uint8_t zero: 1;
            uint8_t zero2: 1;
        };
    };
} __attribute__((packed));

static_assert(sizeof(ps2_mouse_byte_4) == 1);

/* Mouse Commands */
// The mouse probably sends ACK (0xFA) plus several more bytes, then resets itself, and always sends 0xAA.
#define PS2_MOUSE_CMD_RESET             0xFF

// This command makes the mouse send its most recent packet to the host again. 
#define PS2_MOUSE_CMD_RESEND            0xFE

// Disables streaming, sets the packet rate to 100 per second, and resolution to 4 pixels per mm.
#define PS2_MOUSE_CMD_SETDEFAULTS       0xF6

// The mouse stops sending automatic packets. 
#define PS2_MOUSE_CMD_DIS_PACK_STREAM   0xF5

// The mouse starts sending automatic packets when the mouse moves or is clicked. 
#define PS2_MOUSE_CMD_EN_PACK_STREAM    0xF4

// Requires an additional data byte: automatic packets per second
#define PS2_MOUSE_CMD_SET_SAMPLE_RATE   0xF3

// The mouse sends sends its current "ID", which may change with mouse initialization. 
#define PS2_MOUSE_CMD_GET_ID            0xF2

// The mouse sends ACK, followed by a complete mouse packet with current data.
#define PS2_MOUSE_CMD_REQ_SINGLE_PACKET 0xEB

// The mouse sends ACK, then 3 status bytes.
#define PS2_MOUSE_CMD_STATUS_REQ        0xE9

// Requires an additional data byte: pixels per millimeter resolution (value 0 to 3) 
#define PS2_MOUSE_CMD_SET_RES           0xE8


namespace ps2_mouse {
    void init_mouse(uint8_t cport);
}
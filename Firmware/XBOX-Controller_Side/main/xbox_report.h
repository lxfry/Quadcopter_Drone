#ifndef XBOX_REPORT_H
#define XBOX_REPORT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    XBOX_BUTTON_A = 0x0010,
    XBOX_BUTTON_B = 0x0020,
    XBOX_BUTTON_X = 0x0040,
    XBOX_BUTTON_Y = 0x0080,
    XBOX_BUTTON_MENU = 0x0004,
    XBOX_BUTTON_VIEW = 0x0008,
    XBOX_BUTTON_DPAD_UP = 0x0100,
    XBOX_BUTTON_DPAD_DOWN = 0x0200,
    XBOX_BUTTON_DPAD_LEFT = 0x0400,
    XBOX_BUTTON_DPAD_RIGHT = 0x0800,
    XBOX_BUTTON_LB = 0x1000,
    XBOX_BUTTON_RB = 0x2000,
    XBOX_BUTTON_LEFT_STICK_CLICK = 0x4000,
    XBOX_BUTTON_RIGHT_STICK_CLICK = 0x8000
};

typedef struct {
    uint8_t sequence;
    uint16_t button_bits;
    uint16_t left_trigger;
    uint16_t right_trigger;
    int16_t left_x;
    int16_t left_y;
    int16_t right_x;
    int16_t right_y;
} xbox_report_t;

bool xbox_report_decode(const uint8_t *bytes, size_t length, xbox_report_t *report);

#endif

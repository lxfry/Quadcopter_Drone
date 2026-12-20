#include "xbox_report.h"

enum {
    XBOX_INPUT_REPORT_SIZE_BYTES = 48,
    XBOX_INPUT_REPORT_TYPE = 0x20,
    XBOX_INPUT_REPORT_FLAGS = 0x00,
    XBOX_INPUT_REPORT_PAYLOAD_SIZE_BYTES = 0x2C,
    XBOX_REPORT_TYPE_OFFSET = 0,
    XBOX_REPORT_FLAGS_OFFSET = 1,
    XBOX_REPORT_SEQUENCE_OFFSET = 2,
    XBOX_REPORT_PAYLOAD_SIZE_OFFSET = 3,
    XBOX_REPORT_BUTTONS_OFFSET = 4,
    XBOX_REPORT_LEFT_TRIGGER_OFFSET = 6,
    XBOX_REPORT_RIGHT_TRIGGER_OFFSET = 8,
    XBOX_REPORT_LEFT_X_OFFSET = 10,
    XBOX_REPORT_LEFT_Y_OFFSET = 12,
    XBOX_REPORT_RIGHT_X_OFFSET = 14,
    XBOX_REPORT_RIGHT_Y_OFFSET = 16
};

#define XBOX_STICK_SIGN_BIT INT32_C(0x8000)
#define XBOX_STICK_UNSIGNED_RANGE INT32_C(0x10000)

static uint16_t read_u16_le(const uint8_t *bytes)
{
    return (uint16_t)(bytes[0] | ((uint16_t)bytes[1] << 8));
}

static int16_t read_stick_axis(const uint8_t *bytes)
{
    int32_t value = read_u16_le(bytes);
    return (int16_t)(value >= XBOX_STICK_SIGN_BIT ? value - XBOX_STICK_UNSIGNED_RANGE : value);
}

bool xbox_report_decode(const uint8_t *bytes, size_t length, xbox_report_t *report)
{
    if (length != XBOX_INPUT_REPORT_SIZE_BYTES ||
        bytes[XBOX_REPORT_TYPE_OFFSET] != XBOX_INPUT_REPORT_TYPE ||
        bytes[XBOX_REPORT_FLAGS_OFFSET] != XBOX_INPUT_REPORT_FLAGS ||
        bytes[XBOX_REPORT_PAYLOAD_SIZE_OFFSET] != XBOX_INPUT_REPORT_PAYLOAD_SIZE_BYTES) {
        return false;
    }

    *report = (xbox_report_t) {
        .sequence = bytes[XBOX_REPORT_SEQUENCE_OFFSET],
        .button_bits = read_u16_le(bytes + XBOX_REPORT_BUTTONS_OFFSET),
        .left_trigger = read_u16_le(bytes + XBOX_REPORT_LEFT_TRIGGER_OFFSET),
        .right_trigger = read_u16_le(bytes + XBOX_REPORT_RIGHT_TRIGGER_OFFSET),
        .left_x = read_stick_axis(bytes + XBOX_REPORT_LEFT_X_OFFSET),
        .left_y = read_stick_axis(bytes + XBOX_REPORT_LEFT_Y_OFFSET),
        .right_x = read_stick_axis(bytes + XBOX_REPORT_RIGHT_X_OFFSET),
        .right_y = read_stick_axis(bytes + XBOX_REPORT_RIGHT_Y_OFFSET),
    };
    return true;
}

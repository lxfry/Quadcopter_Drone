#include "xbox_report.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

#ifdef NDEBUG
#error "These tests require assertions."
#endif

enum { REPORT_SIZE = 48, USB_BUFFER_SIZE = 64 };

static const uint8_t mixed_report[USB_BUFFER_SIZE] = {
    0x20, 0x00, 0x12, 0x2c, 0x10, 0x10, 0x34, 0x12, 0xdc, 0xfe,
    0x18, 0xfc, 0x1b, 0x00, 0x73, 0x00, 0x22, 0xff, [47] = 0xa5
};

static void check_validation(const uint8_t *raw, size_t length, bool valid)
{
    xbox_report_t decoded;
    memset(&decoded, 0xa5, sizeof(decoded));
    unsigned char before[sizeof(decoded)];
    memcpy(before, &decoded, sizeof(before));

    assert(xbox_report_decode(raw, length, &decoded) == valid);
    if (valid) {
        assert(decoded.sequence == raw[2]);
    } else {
        assert(memcmp(before, &decoded, sizeof(before)) == 0);
    }
}

static size_t test_mixed_report(void)
{
    xbox_report_t decoded;
    assert(xbox_report_decode(mixed_report, REPORT_SIZE, &decoded));
    assert(decoded.sequence == 18);
    assert(decoded.button_bits == 0x1010);
    assert(decoded.left_trigger == 0x1234 && decoded.right_trigger == 0xfedc);
    assert(decoded.left_x == -1000 && decoded.left_y == 27);
    assert(decoded.right_x == 115 && decoded.right_y == -222);
    return 1;
}

static size_t test_report_lengths(void)
{
    for (size_t length = 0; length <= sizeof(mixed_report); ++length) {
        check_validation(mixed_report, length, length == REPORT_SIZE);
    }
    check_validation(mixed_report, SIZE_MAX, false);
    return sizeof(mixed_report) + 2;
}

static size_t test_report_header(void)
{
    uint8_t raw[REPORT_SIZE];
    memcpy(raw, mixed_report, sizeof(raw));
    for (size_t offset = 0; offset < 4; ++offset) {
        for (unsigned value = 0; value < 256; ++value) {
            raw[offset] = (uint8_t)value;
            check_validation(raw, sizeof(raw), offset == 2 || value == mixed_report[offset]);
        }
        raw[offset] = mixed_report[offset];
    }
    return 4 * 256;
}

static void put_little_endian(uint8_t *field, uint16_t value)
{
    field[0] = (uint8_t)value;
    field[1] = (uint8_t)(value >> 8);
}

static size_t test_button_and_analog_domain(void)
{
    uint8_t raw[REPORT_SIZE] = {0x20, 0x00, 0x00, 0x2c};
    size_t count = 0;
    for (int32_t axis = INT16_MIN; axis <= INT16_MAX; ++axis) {
        const uint16_t bits = (uint16_t)(axis - INT16_MIN);
        const uint16_t other_trigger = (uint16_t)(UINT16_MAX - bits);
        const int32_t other_axis = -1 - axis;
        const uint8_t sequence = (uint8_t)bits;
        raw[2] = sequence;
        put_little_endian(raw + 4, bits);
        put_little_endian(raw + 6, bits);
        put_little_endian(raw + 8, other_trigger);
        put_little_endian(raw + 10, (uint16_t)axis);
        put_little_endian(raw + 12, (uint16_t)other_axis);
        put_little_endian(raw + 14, (uint16_t)other_axis);
        put_little_endian(raw + 16, (uint16_t)axis);

        xbox_report_t decoded;
        assert(xbox_report_decode(raw, sizeof(raw), &decoded));
        assert(decoded.sequence == sequence && decoded.button_bits == bits);
        assert(decoded.left_trigger == bits && decoded.right_trigger == other_trigger);
        assert(decoded.left_x == axis && decoded.left_y == other_axis);
        assert(decoded.right_x == other_axis && decoded.right_y == axis);
        ++count;
    }
    return count;
}

int main(void)
{
    size_t fixtures = test_mixed_report();
    fixtures += test_report_lengths();
    fixtures += test_report_header();
    fixtures += test_button_and_analog_domain();
    printf("4 test cases, %zu fixtures passed\n", fixtures);
    return 0;
}

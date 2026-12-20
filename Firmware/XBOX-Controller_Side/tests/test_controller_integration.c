#include "controller_input.h"
#include "controller_message.h"
#include "xbox_report.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

#ifdef NDEBUG
#error "These tests require assertions."
#endif

enum { REPORT_SIZE = 48, PAYLOAD_CAPACITY = 250 };

static void check_input(const controller_input_t *input, const controller_input_t *expected)
{
    assert(input->usb_report_sequence == expected->usb_report_sequence);
    assert(input->link_session == expected->link_session && input->link_sequence == expected->link_sequence);
    assert(input->lt == expected->lt && input->rt == expected->rt);
    assert(input->lx == expected->lx && input->ly == expected->ly);
    assert(input->rx == expected->rx && input->ry == expected->ry);
    assert(input->buttons == expected->buttons);
}

static size_t format_report(const uint8_t raw[REPORT_SIZE], uint32_t session, uint32_t sequence,
                            char payload[PAYLOAD_CAPACITY])
{
    xbox_report_t decoded;
    assert(xbox_report_decode(raw, REPORT_SIZE, &decoded));
    const int length = controller_message_format(payload, PAYLOAD_CAPACITY, &decoded, session, sequence);
    assert(length > 0 && length < PAYLOAD_CAPACITY);
    return (size_t)length;
}

static void check_round_trip(const uint8_t raw[REPORT_SIZE], const controller_input_t *expected)
{
    char payload[PAYLOAD_CAPACITY];
    const size_t length = format_report(raw, expected->link_session, expected->link_sequence, payload);
    controller_input_t input;
    assert(controller_input_parse((const uint8_t *)payload, length, &input));
    check_input(&input, expected);
}

static void check_rejected(const uint8_t *payload, size_t length)
{
    controller_input_t input;
    memset(&input, 0x5a, sizeof(input));
    unsigned char before[sizeof(input)];
    memcpy(before, &input, sizeof(before));
    assert(!controller_input_parse(payload, length, &input));
    assert(memcmp(before, &input, sizeof(before)) == 0);
}

static void put_little_endian(uint8_t *field, uint16_t value)
{
    field[0] = (uint8_t)value;
    field[1] = (uint8_t)(value >> 8);
}

static size_t test_raw_report_round_trips(void)
{
    static const struct {
        uint8_t raw[REPORT_SIZE];
        controller_input_t expected;
    } fixtures[] = {
        {{0x20, 0x00, 0x00, 0x2c}, {0}},
        {
            {0x20, 0x00, 0x12, 0x2c, 0x10, 0x10, 0xff, 0x03, 0x00, 0x02,
             0x18, 0xfc, 0x1b, 0x00, 0x73, 0x00, 0x22, 0xff},
            {.lx = -1000, .ly = 27, .rx = 115, .ry = -222, .lt = 1023, .rt = 512,
             .buttons = (1u << CONTROLLER_BUTTON_A) | (1u << CONTROLLER_BUTTON_LB),
             .usb_report_sequence = 18, .link_session = UINT32_C(0x0123abcd), .link_sequence = UINT32_MAX}
        },
        {
            {0x20, 0x00, 0xff, 0x2c, 0x00, 0x00, 0x00, 0x00, 0xff, 0x03,
             0x00, 0x80, 0xff, 0x7f, 0xff, 0x7f, 0x00, 0x80},
            {.lx = INT16_MIN, .ly = INT16_MAX, .rx = INT16_MAX, .ry = INT16_MIN, .rt = 1023,
             .usb_report_sequence = 255, .link_session = UINT32_MAX, .link_sequence = 0}
        }
    };

    for (size_t i = 0; i < sizeof(fixtures) / sizeof(fixtures[0]); ++i) {
        check_round_trip(fixtures[i].raw, &fixtures[i].expected);
    }
    return sizeof(fixtures) / sizeof(fixtures[0]);
}

static size_t test_button_interoperability(void)
{
    static const struct {
        uint16_t raw_mask;
        uint16_t receiver_mask;
    } fixtures[] = {
        {0x0010, 1u << CONTROLLER_BUTTON_A},
        {0x0020, 1u << CONTROLLER_BUTTON_B},
        {0x0040, 1u << CONTROLLER_BUTTON_X},
        {0x0080, 1u << CONTROLLER_BUTTON_Y},
        {0x0004, 1u << CONTROLLER_BUTTON_MENU},
        {0x0008, 1u << CONTROLLER_BUTTON_VIEW},
        {0x0100, 1u << CONTROLLER_BUTTON_UP},
        {0x0200, 1u << CONTROLLER_BUTTON_DOWN},
        {0x0400, 1u << CONTROLLER_BUTTON_LEFT},
        {0x0800, 1u << CONTROLLER_BUTTON_RIGHT},
        {0x1000, 1u << CONTROLLER_BUTTON_LB},
        {0x2000, 1u << CONTROLLER_BUTTON_RB},
        {0x4000, 1u << CONTROLLER_BUTTON_LCLICK},
        {0x8000, 1u << CONTROLLER_BUTTON_RCLICK},
        {0x0003, 0},
        {0x3020, (1u << CONTROLLER_BUTTON_B) | (1u << CONTROLLER_BUTTON_LB) | (1u << CONTROLLER_BUTTON_RB)},
        {0xffff, 0x3fff}
    };
    uint8_t raw[REPORT_SIZE] = {0x20, 0x00, 0x01, 0x2c};
    for (size_t i = 0; i < sizeof(fixtures) / sizeof(fixtures[0]); ++i) {
        put_little_endian(raw + 4, fixtures[i].raw_mask);
        const controller_input_t expected = {
            .buttons = fixtures[i].receiver_mask, .usb_report_sequence = 1,
            .link_session = 2, .link_sequence = 3
        };
        check_round_trip(raw, &expected);
    }
    return sizeof(fixtures) / sizeof(fixtures[0]);
}

static size_t test_trigger_domain(void)
{
    uint8_t raw[REPORT_SIZE] = {0x20, 0x00, 0x00, 0x2c};
    size_t count = 0;
    for (uint16_t left = 0; left <= 1023; ++left) {
        const uint16_t right = (uint16_t)(1023 - left);
        put_little_endian(raw + 6, left);
        put_little_endian(raw + 8, right);
        const controller_input_t expected = {.lt = left, .rt = right};
        check_round_trip(raw, &expected);
        ++count;
    }

    static const uint16_t invalid[] = {1024, 32768, UINT16_MAX};
    for (size_t offset = 6; offset <= 8; offset += 2) {
        for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
            put_little_endian(raw + 6, 0);
            put_little_endian(raw + 8, 0);
            put_little_endian(raw + offset, invalid[i]);
            char payload[PAYLOAD_CAPACITY];
            const size_t length = format_report(raw, 0, 0, payload);
            check_rejected((const uint8_t *)payload, length);
            ++count;
        }
    }
    return count;
}

#define PAYLOAD(report, lt, rt, lx, ly, rx, ry) \
    "Report=" report " | LT=" lt " RT=" rt " | L=(" lx "," ly ") R=(" rx "," ry ")" \
    " | Buttons=none\nLink=00000000:00000000\n"

static size_t test_parser_rejections(void)
{
    static const char *const invalid[] = {
        PAYLOAD("256", "0", "0", "0", "0", "0", "0"),
        PAYLOAD("-1", "0", "0", "0", "0", "0", "0"),
        PAYLOAD("0", "-1", "0", "0", "0", "0", "0"),
        PAYLOAD("0", "0", "-1", "0", "0", "0", "0"),
        PAYLOAD("0", "0", "0", "32768", "0", "0", "0"),
        PAYLOAD("0", "0", "0", "0", "-32769", "0", "0"),
        PAYLOAD("0", "0", "0", "0", "0", "32768", "0"),
        PAYLOAD("0", "0", "0", "0", "0", "0", "-32769")
    };
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
        check_rejected((const uint8_t *)invalid[i], strlen(invalid[i]));
    }

    const uint8_t raw[REPORT_SIZE] = {0x20, 0x00, 0x00, 0x2c};
    char payload[PAYLOAD_CAPACITY];
    const size_t length = format_report(raw, 0, 0, payload);
    assert(payload[length - 1] == '\n' && payload[length] == '\0');
    check_rejected((const uint8_t *)payload, length - 1);
    check_rejected((const uint8_t *)payload, length + 1);
    return sizeof(invalid) / sizeof(invalid[0]) + 2;
}

int main(void)
{
    size_t fixtures = test_raw_report_round_trips();
    fixtures += test_button_interoperability();
    fixtures += test_trigger_domain();
    fixtures += test_parser_rejections();
    printf("4 test cases, %zu fixtures passed\n", fixtures);
    return 0;
}

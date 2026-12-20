#include "controller_message.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

#ifdef NDEBUG
#error "These tests require assertions."
#endif

#define NEUTRAL_FIELDS "Report=0 | LT=0 RT=0 | L=(0,0) R=(0,0) | Buttons="
#define ZERO_LINK "\nLink=00000000:00000000\n"

static const char neutral_payload[] = NEUTRAL_FIELDS "none" ZERO_LINK;

static void check_message(const xbox_report_t *report, uint32_t session, uint32_t sequence,
                          const char *expected)
{
    char message[250];
    memset(message, '!', sizeof(message));
    const int length = controller_message_format(message, sizeof(message), report, session, sequence);
    assert(length > 0 && (size_t)length + 1 < sizeof(message));
    assert((size_t)length == strlen(expected));
    assert(memcmp(message, expected, (size_t)length) == 0);
    assert(message[length - 1] == '\n' && message[length] == '\0');
    assert(message[length + 1] == '!');
}

static size_t test_exact_payloads(void)
{
    static const struct {
        xbox_report_t report;
        uint32_t session;
        uint32_t sequence;
        const char *expected;
    } fixtures[] = {
        {{0}, 0, 0, neutral_payload},
        {
            {.sequence = 18, .button_bits = 0x1010, .left_trigger = 1023, .right_trigger = 512,
             .left_x = -1000, .left_y = 27, .right_x = 115, .right_y = -222},
            UINT32_C(0x0123abcd), UINT32_MAX,
            "Report=18 | LT=1023 RT=512 | L=(-1000,27) R=(115,-222) | Buttons=A,LB"
            "\nLink=0123abcd:ffffffff\n"
        },
        {
            {.sequence = UINT8_MAX, .button_bits = UINT16_MAX, .left_trigger = UINT16_MAX,
             .left_x = INT16_MIN, .left_y = INT16_MAX, .right_x = INT16_MAX, .right_y = INT16_MIN},
            UINT32_MAX, UINT32_C(0x000000af),
            "Report=255 | LT=65535 RT=0 | L=(-32768,32767) R=(32767,-32768) | "
            "Buttons=A,B,X,Y,Menu,View,Up,Down,Left,Right,LB,RB,LClick,RClick"
            "\nLink=ffffffff:000000af\n"
        }
    };

    for (size_t i = 0; i < sizeof(fixtures) / sizeof(fixtures[0]); ++i) {
        check_message(&fixtures[i].report, fixtures[i].session, fixtures[i].sequence, fixtures[i].expected);
    }
    return sizeof(fixtures) / sizeof(fixtures[0]);
}

static size_t test_button_masks_and_order(void)
{
    static const struct {
        uint16_t mask;
        const char *name;
    } ordered_buttons[] = {
        {0x0010, "A"}, {0x0020, "B"}, {0x0040, "X"}, {0x0080, "Y"},
        {0x0004, "Menu"}, {0x0008, "View"}, {0x0100, "Up"}, {0x0200, "Down"},
        {0x0400, "Left"}, {0x0800, "Right"}, {0x1000, "LB"}, {0x2000, "RB"},
        {0x4000, "LClick"}, {0x8000, "RClick"}
    };

    size_t count = 0;
    for (uint32_t mask = 0; mask <= UINT16_MAX; ++mask) {
        char expected[250] = NEUTRAL_FIELDS;
        const char *separator = "";
        for (size_t i = 0; i < sizeof(ordered_buttons) / sizeof(ordered_buttons[0]); ++i) {
            if ((mask & ordered_buttons[i].mask) != 0) {
                strcat(expected, separator);
                strcat(expected, ordered_buttons[i].name);
                separator = ",";
            }
        }
        if (separator[0] == '\0') {
            strcat(expected, "none");
        }
        strcat(expected, ZERO_LINK);

        const xbox_report_t report = {.button_bits = (uint16_t)mask};
        check_message(&report, 0, 0, expected);
        ++count;
    }
    return count;
}

static size_t test_buffer_boundaries(void)
{
    const size_t report_length = sizeof(NEUTRAL_FIELDS "none\n") - 1;
    const size_t payload_length = sizeof(neutral_payload) - 1;
    const struct {
        size_t capacity;
        int result;
    } fixtures[] = {
        {0, CONTROLLER_MESSAGE_REPORT_ERROR},
        {1, CONTROLLER_MESSAGE_REPORT_ERROR},
        {report_length, CONTROLLER_MESSAGE_REPORT_ERROR},
        {report_length + 1, CONTROLLER_MESSAGE_LINK_ERROR},
        {payload_length, CONTROLLER_MESSAGE_LINK_ERROR},
        {payload_length + 1, (int)payload_length}
    };
    const xbox_report_t report = {0};
    for (size_t i = 0; i < sizeof(fixtures) / sizeof(fixtures[0]); ++i) {
        char message[sizeof(neutral_payload) + 1];
        memset(message, '!', sizeof(message));
        assert(controller_message_format(message, fixtures[i].capacity, &report, 0, 0) == fixtures[i].result);
        assert(message[fixtures[i].capacity] == '!');
        if (fixtures[i].result >= 0) {
            assert(memcmp(message, neutral_payload, sizeof(neutral_payload)) == 0);
        }
    }
    return sizeof(fixtures) / sizeof(fixtures[0]);
}

int main(void)
{
    size_t fixtures = test_exact_payloads();
    fixtures += test_button_masks_and_order();
    fixtures += test_buffer_boundaries();
    printf("3 test cases, %zu fixtures passed\n", fixtures);
    return 0;
}

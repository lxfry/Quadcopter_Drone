#include "controller_input.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

#ifdef NDEBUG
#error "Run the controller input tests with assertions enabled."
#endif

#define ANALOG_FIELDS "Report=18 | LT=1023 RT=512 | L=(-1000,27) R=(115,-222) | Buttons="
#define LINK_LINE "\nLink=0123abcd:ffffffff\n"

static const char neutral[] = "Report=0 | LT=0 RT=0 | L=(0,0) R=(0,0) | Buttons=none\nLink=00000000:00000000\n";

static bool parse_text(const char *text, controller_input_t *out)
{
    return controller_input_parse((const uint8_t *)text, strlen(text), out);
}

static void test_analog_values(void)
{
    controller_input_t input;
    assert(parse_text("Report=255 | LT=0 RT=1023 | L=(-32768,32767) R=(32767,-32768) | Buttons=none"
                      "\nLink=ffffffff:00000000\n", &input));
    assert(input.usb_report_sequence == UINT8_MAX);
    assert(input.link_session == UINT32_MAX && input.link_sequence == 0);
    assert(input.lx == INT16_MIN && input.ly == INT16_MAX);
    assert(input.rx == INT16_MAX && input.ry == INT16_MIN);
    assert(input.lt == 0 && input.rt == CONTROLLER_INPUT_TRIGGER_MAX && input.buttons == 0);

    assert(parse_text(ANALOG_FIELDS "A,LB" LINK_LINE, &input));
    assert(input.lx == -1000 && input.ly == 27 && input.rx == 115 && input.ry == -222);
    assert(input.lt == CONTROLLER_INPUT_TRIGGER_MAX && input.rt == 512);
    assert(input.usb_report_sequence == 18 && input.link_session == 0x0123abcdu);
    assert(input.link_sequence == UINT32_MAX);

    assert(parse_text(neutral, &input));
    assert(input.lx == 0 && input.ly == 0 && input.rx == 0 && input.ry == 0);
    assert(input.lt == 0 && input.rt == 0 && input.buttons == 0);
}

static void test_buttons(void)
{
    static const char *const names[] = {
        "A", "B", "X", "Y", "Menu", "View", "Up", "Down",
        "Left", "Right", "LB", "RB", "LClick", "RClick",
    };
    assert(sizeof(names) / sizeof(names[0]) == CONTROLLER_BUTTON_COUNT);

    char text[CONTROLLER_INPUT_MAX_PAYLOAD + 1];
    controller_input_t input;
    for (controller_button_t pressed = CONTROLLER_BUTTON_A; pressed < CONTROLLER_BUTTON_COUNT; ++pressed) {
        const int length = snprintf(text, sizeof(text), ANALOG_FIELDS "%s" LINK_LINE, names[pressed]);
        assert(length > 0 && (size_t)length < sizeof(text));
        assert(parse_text(text, &input));

        for (controller_button_t button = CONTROLLER_BUTTON_A; button < CONTROLLER_BUTTON_COUNT; ++button) {
            assert(strcmp(controller_input_button_name(button), names[button]) == 0);
            assert(controller_input_button_pressed(&input, button) == (button == pressed));
        }
    }

    assert(parse_text(ANALOG_FIELDS "A,B,X,Y,Menu,View,Up,Down,Left,Right,LB,RB,LClick,RClick" LINK_LINE, &input));
    assert(input.buttons == ((1u << CONTROLLER_BUTTON_COUNT) - 1u));
    assert(parse_text(ANALOG_FIELDS "RB,B,LB" LINK_LINE, &input));
    assert(input.buttons == ((1u << CONTROLLER_BUTTON_B) | (1u << CONTROLLER_BUTTON_LB) |
                             (1u << CONTROLLER_BUTTON_RB)));
    assert(controller_input_button_name(CONTROLLER_BUTTON_COUNT) == NULL);
    assert(!controller_input_button_pressed(&input, CONTROLLER_BUTTON_COUNT));
    assert(!controller_input_button_pressed(NULL, CONTROLLER_BUTTON_A));
}

static void test_numeric_rejections(void)
{
    static const char *const invalid[] = {
        "Report=256 | LT=0 RT=0 | L=(0,0) R=(0,0) | Buttons=none" LINK_LINE,
        "Report=-1 | LT=0 RT=0 | L=(0,0) R=(0,0) | Buttons=none" LINK_LINE,
        "Report=1 | LT=1024 RT=0 | L=(0,0) R=(0,0) | Buttons=none" LINK_LINE,
        "Report=1 | LT=0 RT=1024 | L=(0,0) R=(0,0) | Buttons=none" LINK_LINE,
        "Report=1 | LT=-1 RT=0 | L=(0,0) R=(0,0) | Buttons=none" LINK_LINE,
        "Report=1 | LT=0 RT=-1 | L=(0,0) R=(0,0) | Buttons=none" LINK_LINE,
        "Report=1 | LT=0 RT=0 | L=(32768,0) R=(0,0) | Buttons=none" LINK_LINE,
        "Report=1 | LT=0 RT=0 | L=(0,-32769) R=(0,0) | Buttons=none" LINK_LINE,
        "Report=1 | LT=0 RT=0 | L=(0,0) R=(99999999999999999999,0) | Buttons=none" LINK_LINE,
        "Report=1 | LT=0 RT=0 | L=(0,0) R=(0,+1) | Buttons=none" LINK_LINE,
        "Report=1 | LT=0 RT=0 | L=(0,0) R=(0,-) | Buttons=none" LINK_LINE,
    };
    controller_input_t input = {.lt = 123};
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
        assert(!parse_text(invalid[i], &input));
        assert(input.lt == 123);
    }
}

static void test_malformed_payloads(void)
{
    static const char *const invalid[] = {
        "",
        "Report=18 | RT=512 LT=1023 | L=(-1000,27) R=(115,-222) | Buttons=A" LINK_LINE,
        "Report=18 | LT=1023 RT=512 | L=(-1000 27) R=(115,-222) | Buttons=A" LINK_LINE,
        ANALOG_FIELDS LINK_LINE,
        ANALOG_FIELDS "A,,B" LINK_LINE,
        ANALOG_FIELDS "A," LINK_LINE,
        ANALOG_FIELDS "A,A" LINK_LINE,
        ANALOG_FIELDS "none,A" LINK_LINE,
        ANALOG_FIELDS "Z" LINK_LINE,
        ANALOG_FIELDS "A " LINK_LINE,
        ANALOG_FIELDS "A\n",
        ANALOG_FIELDS "A\r\nLink=0123abcd:00000002\n",
        ANALOG_FIELDS "A\nLink=0123Abcd:00000002\n",
        ANALOG_FIELDS "A\nLink=123abcd:00000002\n",
        ANALOG_FIELDS "A\nLink=0123abcd:000000002\n",
        ANALOG_FIELDS "A\nLink=0123abcd-00000002\n",
        ANALOG_FIELDS "A\nLink=0123abcd:00000002",
        ANALOG_FIELDS "A" LINK_LINE "\n",
    };
    controller_input_t input;
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
        assert(!parse_text(invalid[i], &input));
    }

    const uint8_t *bytes = (const uint8_t *)neutral;
    for (size_t length = 0; length < sizeof(neutral) - 1; ++length) {
        assert(!controller_input_parse(bytes, length, &input));
    }
    assert(!controller_input_parse(bytes, sizeof(neutral), &input)); // Extra NUL.
    assert(!controller_input_parse(NULL, sizeof(neutral) - 1, &input));
    assert(!controller_input_parse(bytes, sizeof(neutral) - 1, NULL));

    uint8_t copy[sizeof(neutral) - 1];
    memcpy(copy, bytes, sizeof(copy));
    assert(controller_input_parse(copy, sizeof(copy), &input)); // No C terminator in the input.
    copy[27] = 0;
    assert(!controller_input_parse(copy, sizeof(copy), &input));

    uint8_t oversized[CONTROLLER_INPUT_MAX_PAYLOAD + 1] = {0};
    assert(!controller_input_parse(oversized, sizeof(oversized), &input));
}

static void test_input_independence(void)
{
    controller_input_t input;
    assert(parse_text("Report=1 | LT=19 RT=793 | L=(-321,315) R=(-2017,1998) | Buttons=RB"
                      "\nLink=00000002:00000003\n", &input));
    assert(input.usb_report_sequence == 1 && input.link_session == 2 && input.link_sequence == 3);
    assert(input.lx == -321 && input.ly == 315 && input.rx == -2017 && input.ry == 1998);
    assert(input.lt == 19 && input.rt == 793 && controller_input_button_pressed(&input, CONTROLLER_BUTTON_RB));

    assert(parse_text("Report=1 | LT=19 RT=1023 | L=(-321,315) R=(-2017,1998) | Buttons=RB"
                      "\nLink=00000002:00000004\n", &input));
    assert(input.usb_report_sequence == 1 && input.link_session == 2 && input.link_sequence == 4);
    assert(input.lx == -321 && input.ly == 315 && input.rx == -2017 && input.ry == 1998);
    assert(input.lt == 19 && input.rt == 1023 && controller_input_button_pressed(&input, CONTROLLER_BUTTON_RB));
}

int main(void)
{
    test_analog_values();
    puts("PASS analog endpoints, signed decoding, and v1.1.4 payload");
    test_buttons();
    puts("PASS individual buttons and combinations");
    test_numeric_rejections();
    puts("PASS invalid numerical fields");
    test_malformed_payloads();
    puts("PASS malformed, incomplete, and length-delimited payloads");
    test_input_independence();
    puts("PASS independent analog and sequence fields");
    return 0;
}

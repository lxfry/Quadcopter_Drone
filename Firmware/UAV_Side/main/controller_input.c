#include "controller_input.h"

#include <string.h>

typedef struct {
    const uint8_t *next;
    const uint8_t *end;
} payload_reader_t;

static const char *const button_names[CONTROLLER_BUTTON_COUNT] = {
    [CONTROLLER_BUTTON_A] = "A",
    [CONTROLLER_BUTTON_B] = "B",
    [CONTROLLER_BUTTON_X] = "X",
    [CONTROLLER_BUTTON_Y] = "Y",
    [CONTROLLER_BUTTON_MENU] = "Menu",
    [CONTROLLER_BUTTON_VIEW] = "View",
    [CONTROLLER_BUTTON_UP] = "Up",
    [CONTROLLER_BUTTON_DOWN] = "Down",
    [CONTROLLER_BUTTON_LEFT] = "Left",
    [CONTROLLER_BUTTON_RIGHT] = "Right",
    [CONTROLLER_BUTTON_LB] = "LB",
    [CONTROLLER_BUTTON_RB] = "RB",
    [CONTROLLER_BUTTON_LCLICK] = "LClick",
    [CONTROLLER_BUTTON_RCLICK] = "RClick",
};

const char *controller_input_button_name(controller_button_t button)
{
    return (unsigned int)button < CONTROLLER_BUTTON_COUNT ? button_names[button] : NULL;
}

bool controller_input_button_pressed(const controller_input_t *input, controller_button_t button)
{
    return input != NULL && (unsigned int)button < CONTROLLER_BUTTON_COUNT &&
           (input->buttons & (1u << button)) != 0;
}

static bool consume(payload_reader_t *reader, const char *literal)
{
    const size_t length = strlen(literal);
    if ((size_t)(reader->end - reader->next) < length || memcmp(reader->next, literal, length) != 0) {
        return false;
    }
    reader->next += length;
    return true;
}

static bool read_decimal(payload_reader_t *reader, uint32_t maximum, uint32_t *out)
{
    const uint8_t *start = reader->next;
    uint32_t value = 0;
    while (reader->next != reader->end && *reader->next >= '0' && *reader->next <= '9') {
        // The largest permitted prefix is 32768, so this multiply fits in uint32_t.
        value = value * 10u + (uint32_t)(*reader->next++ - '0');
        if (value > maximum) {
            return false;
        }
    }
    if (reader->next == start) {
        return false;
    }
    *out = value;
    return true;
}

static bool read_axis(payload_reader_t *reader, int16_t *out)
{
    const bool negative = consume(reader, "-");
    uint32_t magnitude;
    if (!read_decimal(reader, negative ? 32768u : 32767u, &magnitude)) {
        return false;
    }
    const int32_t value = (int32_t)magnitude;
    *out = (int16_t)(negative ? -value : value);
    return true;
}

static bool read_hex_word(payload_reader_t *reader, uint32_t *out)
{
    if (reader->end - reader->next < 8) {
        return false;
    }
    uint32_t value = 0;
    for (size_t digit = 0; digit < 8; ++digit) {
        const uint8_t character = *reader->next++;
        value <<= 4;
        if (character >= '0' && character <= '9') {
            value |= (uint32_t)(character - '0');
        } else if (character >= 'a' && character <= 'f') {
            value |= (uint32_t)(character - 'a') + 10u;
        } else {
            return false;
        }
    }
    *out = value;
    return true;
}

static uint16_t find_button_mask(const uint8_t *token, size_t length)
{
    for (unsigned int button = 0; button < CONTROLLER_BUTTON_COUNT; ++button) {
        const char *name = button_names[button];
        if (strlen(name) == length && memcmp(token, name, length) == 0) {
            return (uint16_t)(1u << button);
        }
    }
    return 0;
}

static bool read_buttons(payload_reader_t *reader, uint16_t *out)
{
    if (consume(reader, "none\n")) {
        *out = 0;
        return true;
    }

    uint16_t buttons = 0;
    do {
        const uint8_t *token = reader->next;
        while (reader->next != reader->end && *reader->next != ',' && *reader->next != '\n') {
            ++reader->next;
        }
        const uint16_t button_mask = find_button_mask(token, (size_t)(reader->next - token));
        if (button_mask == 0 || (buttons & button_mask) != 0) {
            return false;
        }
        buttons |= button_mask;
    } while (consume(reader, ","));

    *out = buttons;
    return consume(reader, "\n");
}

bool controller_input_parse(const uint8_t *payload, size_t length, controller_input_t *out)
{
    if (payload == NULL || out == NULL || length == 0 || length > CONTROLLER_INPUT_MAX_PAYLOAD) {
        return false;
    }

    payload_reader_t reader = {payload, payload + length};
    controller_input_t parsed = {0};
    uint32_t report, lt, rt;

    if (!consume(&reader, "Report=") || !read_decimal(&reader, UINT8_MAX, &report) ||
        !consume(&reader, " | LT=") || !read_decimal(&reader, CONTROLLER_INPUT_TRIGGER_MAX, &lt) ||
        !consume(&reader, " RT=") || !read_decimal(&reader, CONTROLLER_INPUT_TRIGGER_MAX, &rt) ||
        !consume(&reader, " | L=(") || !read_axis(&reader, &parsed.lx) ||
        !consume(&reader, ",") || !read_axis(&reader, &parsed.ly) ||
        !consume(&reader, ") R=(") || !read_axis(&reader, &parsed.rx) ||
        !consume(&reader, ",") || !read_axis(&reader, &parsed.ry) ||
        !consume(&reader, ") | Buttons=") || !read_buttons(&reader, &parsed.buttons) ||
        !consume(&reader, "Link=") || !read_hex_word(&reader, &parsed.link_session) ||
        !consume(&reader, ":") || !read_hex_word(&reader, &parsed.link_sequence) ||
        !consume(&reader, "\n") || reader.next != reader.end) {
        return false;
    }

    parsed.usb_report_sequence = (uint8_t)report;
    parsed.lt = (uint16_t)lt;
    parsed.rt = (uint16_t)rt;
    *out = parsed;
    return true;
}

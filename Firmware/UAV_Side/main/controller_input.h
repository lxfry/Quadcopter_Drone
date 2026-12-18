#ifndef CONTROLLER_INPUT_H
#define CONTROLLER_INPUT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    CONTROLLER_INPUT_MAX_PAYLOAD = 249,
    CONTROLLER_INPUT_TRIGGER_MAX = 1023,
};

typedef enum {
    CONTROLLER_BUTTON_A,
    CONTROLLER_BUTTON_B,
    CONTROLLER_BUTTON_X,
    CONTROLLER_BUTTON_Y,
    CONTROLLER_BUTTON_MENU,
    CONTROLLER_BUTTON_VIEW,
    CONTROLLER_BUTTON_UP,
    CONTROLLER_BUTTON_DOWN,
    CONTROLLER_BUTTON_LEFT,
    CONTROLLER_BUTTON_RIGHT,
    CONTROLLER_BUTTON_LB,
    CONTROLLER_BUTTON_RB,
    CONTROLLER_BUTTON_LCLICK,
    CONTROLLER_BUTTON_RCLICK,
    CONTROLLER_BUTTON_COUNT,
} controller_button_t;

typedef struct {
    int16_t lx, ly, rx, ry;
    uint16_t lt, rt;
    uint16_t buttons; // Bit positions are controller_button_t values.
    uint8_t usb_report_sequence;
    uint32_t link_session;
    uint32_t link_sequence;
} controller_input_t;

// Parse a complete controller report and its Link= record using the received byte length.
// On failure, out is unchanged.
bool controller_input_parse(const uint8_t *payload, size_t length, controller_input_t *out);

const char *controller_input_button_name(controller_button_t button);
bool controller_input_button_pressed(const controller_input_t *input, controller_button_t button);

#endif

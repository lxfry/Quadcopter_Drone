#ifndef CRSF_JOYSTICK_H
#define CRSF_JOYSTICK_H

#include "controller_input.h"
#include "crsf.h"

enum { CRSF_JOYSTICK_TIMEOUT_US = 250000 };

typedef struct {
    controller_input_t latest;
    int64_t received_us;
    bool have_input;
} crsf_joystick_t;

// Initialize the state to zero. A rejected packet leaves its state intact.
bool crsf_joystick_accept(crsf_joystick_t *state, const uint8_t *payload, size_t length,
                          int64_t received_us, int64_t now_us);

// Return false until a fresh report is available. The caller must then skip the UART write.
bool crsf_joystick_encode(const crsf_joystick_t *state, int64_t now_us,
                          uint8_t frame[CRSF_RC_FRAME_SIZE]);

#endif

#ifndef RECEIVER_CONTROL_H
#define RECEIVER_CONTROL_H

#include "controller_axes.h"
#include "controller_link.h"
#include "throttle_control.h"

typedef struct {
    controller_link_t link;
    throttle_control_t simulated_throttle;
} receiver_control_t;

typedef struct {
    uint8_t frame[CRSF_RC_FRAME_SIZE];
    bool buzzer_on;
    uint16_t simulated_rt;
    bool simulated_arm;
} receiver_output_t;

// Zero-initialize state and filter by transmitter MAC before calling.
bool receiver_control_accept(receiver_control_t *state, const uint8_t *payload, size_t length,
                             int64_t received_us, int64_t now_us);

// Isolated bench output with supervised RT on Throttle and the LB+RB request on AUX1.
// On failure, skip the UART write and switch the buzzer off.
bool receiver_encode_bench(receiver_control_t *state, int64_t now_us, receiver_output_t *output);

// Qualification keeps throttle and all AUX channels at minimum. Simulation remains available for logging.
bool receiver_encode_qualification(receiver_control_t *state, int64_t now_us, receiver_output_t *output);

#endif

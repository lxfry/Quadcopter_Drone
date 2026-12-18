#ifndef THROTTLE_CONTROL_H
#define THROTTLE_CONTROL_H

#include <stdbool.h>
#include <stdint.h>

enum {
    THROTTLE_LINK_TIMEOUT_US = 250000,
    THROTTLE_ARM_IDLE_US = 100000,
};

typedef struct {
    int64_t received_us;
    uint32_t session;
    uint32_t sequence;
    uint16_t rt;
    bool arm_pressed;
} throttle_sample_t;

typedef struct {
    throttle_sample_t latest;
    int64_t arm_since_us;
    bool have_sample;
    bool arm_requested;
    bool ready_to_arm;
} throttle_control_t;

// Zero-initialize control before accepting the first sample.
void throttle_control_accept(throttle_control_t *control, const throttle_sample_t *sample, int64_t now_us);
// Return supervised RT in input units and the receiver's arm request.
// On expiry, clear the arm state and outputs and return false.
bool throttle_control_output(throttle_control_t *control, int64_t now_us, uint16_t *rt, bool *arm_requested);

#endif

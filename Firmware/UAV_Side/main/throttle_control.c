#include "throttle_control.h"

void throttle_control_accept(throttle_control_t *control, const throttle_sample_t *sample, int64_t now_us)
{
    if (now_us - sample->received_us >= THROTTLE_LINK_TIMEOUT_US) {
        return;
    }

    bool continuous = false;
    if (control->have_sample && sample->session == control->latest.session) {
        const uint32_t advance = sample->sequence - control->latest.sequence;
        const int64_t gap_us = sample->received_us - control->latest.received_us;
        // Duplicates and out-of-order packets cannot extend the link lifetime.
        if (advance == 0 || advance > UINT32_MAX / 2 || gap_us < 0) {
            return;
        }
        // The transmitter starts a new session when the LB+RB chord is released, even between
        // updates. Isolated radio drops can be tolerated within the timeout.
        continuous = gap_us < THROTTLE_LINK_TIMEOUT_US;
    }
    if (!continuous) {
        control->arm_requested = false;
        control->ready_to_arm = false;
    }

    if (!sample->arm_pressed) {
        control->arm_requested = false;
        control->ready_to_arm = true;
    } else if (control->arm_requested && sample->rt != 0 && now_us - control->arm_since_us < THROTTLE_ARM_IDLE_US) {
        control->arm_requested = false;
    } else if (control->ready_to_arm) {
        // Consume the gesture even if RT is high. The user must release and try again.
        control->arm_requested = sample->rt == 0;
        control->arm_since_us = now_us;
        control->ready_to_arm = false;
    }

    control->latest = *sample;
    control->have_sample = true;
}

bool throttle_control_output(throttle_control_t *control, int64_t now_us, uint16_t *rt, bool *arm_requested)
{
    if (!control->have_sample || now_us - control->latest.received_us >= THROTTLE_LINK_TIMEOUT_US) {
        control->ready_to_arm = false;
        control->arm_requested = false;
        *rt = 0;
        *arm_requested = false;
        return false;
    }

    *arm_requested = control->arm_requested;
    *rt = control->arm_requested && now_us - control->arm_since_us >= THROTTLE_ARM_IDLE_US
        ? control->latest.rt : 0;
    return true;
}

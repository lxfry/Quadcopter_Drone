#include "controller_link.h"

static bool is_radio_fresh(int64_t received_us, int64_t now_us)
{
    return received_us >= 0 && received_us <= now_us &&
           now_us - received_us < CONTROLLER_LINK_TIMEOUT_US;
}

controller_link_result_t controller_link_accept(controller_link_t *state, const controller_input_t *input,
                                                int64_t received_us, int64_t now_us)
{
    if (!is_radio_fresh(received_us, now_us) ||
        (state->have_sample && received_us < state->latest.received_us)) {
        return CONTROLLER_LINK_REJECTED;
    }

    controller_link_result_t result = CONTROLLER_LINK_DISCONTINUITY;
    if (state->have_sample && input->link_session == state->latest.input.link_session) {
        const uint32_t advance = input->link_sequence - state->latest.input.link_sequence;
        if (advance == 0 || advance > UINT32_MAX / 2) {
            return CONTROLLER_LINK_REJECTED;
        }
        if (is_radio_fresh(state->latest.received_us, now_us)) {
            result = CONTROLLER_LINK_CONTINUOUS;
        }
    }

    controller_link_sample_t sample = {
        .input = *input,
        .received_us = received_us,
        .report_first_seen_us = received_us,
        .report_observation = CONTROLLER_REPORT_BASELINE,
    };
    if (result == CONTROLLER_LINK_CONTINUOUS) {
        if (input->usb_report_sequence == state->latest.input.usb_report_sequence) {
            sample.report_first_seen_us = state->latest.report_first_seen_us;
            sample.report_observation = CONTROLLER_REPORT_REPEATED;
        } else {
            sample.report_observation = CONTROLLER_REPORT_CHANGED;
        }
    }

    // Retain order history after expiry. A duplicate cannot restart the link.
    state->latest = sample;
    state->have_sample = true;
    return result;
}

const controller_link_sample_t *controller_link_current(const controller_link_t *state, int64_t now_us)
{
    if (!state->have_sample || !is_radio_fresh(state->latest.received_us, now_us)) {
        return NULL;
    }
    return &state->latest;
}

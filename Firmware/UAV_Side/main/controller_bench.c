#include "controller_bench.h"

bool controller_bench_accept(controller_bench_t *state, const uint8_t *payload, size_t length,
                             int64_t received_us, int64_t now_us)
{
    controller_input_t parsed;
    if (!controller_input_parse(payload, length, &parsed)) {
        return false;
    }

    const controller_link_result_t result = controller_link_accept(&state->link, &parsed, received_us, now_us);
    if (result == CONTROLLER_LINK_REJECTED) {
        return false;
    }
    if (result == CONTROLLER_LINK_DISCONTINUITY) {
        state->simulated_throttle = (throttle_control_t){0};
    }

    const controller_link_sample_t *accepted = controller_link_current(&state->link, now_us);
    const controller_input_t *input = &accepted->input;
    const throttle_sample_t sample = {
        .received_us = accepted->received_us,
        .session = input->link_session,
        .sequence = input->link_sequence,
        .rt = input->rt,
        .arm_pressed = controller_input_button_pressed(input, CONTROLLER_BUTTON_LB) &&
                       controller_input_button_pressed(input, CONTROLLER_BUTTON_RB),
    };
    throttle_control_accept(&state->simulated_throttle, &sample, now_us);
    return true;
}

static bool encode_output(controller_bench_t *state, int64_t now_us, bool map_throttle_and_aux1,
                          controller_bench_output_t *output)
{
    output->buzzer_on = false;
    output->simulated_rt = 0;
    output->simulated_arm = false;
    const controller_link_sample_t *accepted = controller_link_current(&state->link, now_us);
    if (accepted == NULL) {
        state->simulated_throttle = (throttle_control_t){0};
        return false;
    }

    uint16_t simulated_throttle;
    bool arm_requested;
    uint16_t channels[CRSF_RC_CHANNEL_COUNT];
    for (size_t channel = 0; channel < CRSF_RC_CHANNEL_COUNT; ++channel) {
        channels[channel] = CONTROLLER_CRSF_LOW;
    }
    const controller_input_t *input = &accepted->input;
    if (!throttle_control_output(&state->simulated_throttle, now_us, &simulated_throttle, &arm_requested) ||
        !controller_axes_apply(input, channels)) {
        return false;
    }

    if (map_throttle_and_aux1) {
        const uint32_t span = CONTROLLER_CRSF_HIGH - CONTROLLER_CRSF_LOW;
        channels[CONTROLLER_AETR_THROTTLE] =
            (uint16_t)(CONTROLLER_CRSF_LOW + (simulated_throttle * span + CONTROLLER_INPUT_TRIGGER_MAX / 2) /
                       CONTROLLER_INPUT_TRIGGER_MAX);
        channels[CONTROLLER_AUX1] = arm_requested ? CONTROLLER_CRSF_HIGH : CONTROLLER_CRSF_LOW;
    }
    if (!crsf_encode_rc_channels(channels, output->frame)) {
        return false;
    }
    output->buzzer_on = controller_input_button_pressed(input, CONTROLLER_BUTTON_A);
    output->simulated_rt = simulated_throttle;
    output->simulated_arm = arm_requested;
    return true;
}

bool controller_bench_encode(controller_bench_t *state, int64_t now_us, controller_bench_output_t *output)
{
    return encode_output(state, now_us, true, output);
}

bool controller_qualification_encode(controller_bench_t *state, int64_t now_us, controller_bench_output_t *output)
{
    return encode_output(state, now_us, false, output);
}

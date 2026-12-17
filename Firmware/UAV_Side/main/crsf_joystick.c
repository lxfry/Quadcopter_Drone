#include "crsf_joystick.h"

#include "input_calibration.h"

enum {
    CHANNEL_LOW = 172,
    CHANNEL_CENTER = 992,
    CHANNEL_HIGH = 1811,
    AETR_ROLL = 0,
    AETR_PITCH = 1,
    AETR_YAW = 3,
};

static const input_axis_calibration_t stick_calibration = {INT16_MIN, 0, INT16_MAX, 3000};

static bool is_fresh(int64_t received_us, int64_t now_us)
{
    return received_us >= 0 && received_us <= now_us &&
           now_us - received_us < CRSF_JOYSTICK_TIMEOUT_US;
}

bool crsf_joystick_accept(crsf_joystick_t *state, const uint8_t *payload, size_t length,
                          int64_t received_us, int64_t now_us)
{
    controller_input_t input;
    if (!is_fresh(received_us, now_us) ||
        (state->have_input && received_us < state->received_us) ||
        !controller_input_parse(payload, length, &input)) {
        return false;
    }

    if (state->have_input && input.link_session == state->latest.link_session) {
        const uint32_t advance = input.link_sequence - state->latest.link_sequence;
        if (advance == 0 || advance > UINT32_MAX / 2) {
            return false;
        }
    }

    state->latest = input;
    state->received_us = received_us;
    state->have_input = true;
    return true;
}

static uint16_t scale_axis(float normalized)
{
    const int span = normalized < 0.0f ? CHANNEL_CENTER - CHANNEL_LOW : CHANNEL_HIGH - CHANNEL_CENTER;
    return (uint16_t)((float)CHANNEL_CENTER + normalized * (float)span + 0.5f);
}

bool crsf_joystick_encode(const crsf_joystick_t *state, int64_t now_us,
                          uint8_t frame[CRSF_RC_FRAME_SIZE])
{
    if (!state->have_input || !is_fresh(state->received_us, now_us)) {
        return false;
    }

    float roll, pitch, yaw;
    if (!input_calibration_axis(state->latest.lx, &stick_calibration, &roll) ||
        !input_calibration_axis(state->latest.ly, &stick_calibration, &pitch) ||
        !input_calibration_axis(state->latest.rx, &stick_calibration, &yaw)) {
        return false;
    }

    // Only the three stick channels can move. Throttle and every AUX stay low.
    uint16_t channels[CRSF_RC_CHANNEL_COUNT];
    for (size_t i = 0; i < CRSF_RC_CHANNEL_COUNT; ++i) {
        channels[i] = CHANNEL_LOW;
    }
    channels[AETR_ROLL] = scale_axis(roll);
    channels[AETR_PITCH] = scale_axis(pitch);
    channels[AETR_YAW] = scale_axis(yaw);
    return crsf_encode_rc_channels(channels, frame);
}

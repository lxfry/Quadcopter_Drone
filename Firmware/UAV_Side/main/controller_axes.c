#include "controller_axes.h"

#include "input_calibration.h"

static const input_axis_calibration_t bench_calibration = {INT16_MIN, 0, INT16_MAX, 3000};

static uint16_t scale_axis(float normalized)
{
    const int span = normalized < 0.0f
        ? CONTROLLER_CRSF_CENTER - CONTROLLER_CRSF_LOW
        : CONTROLLER_CRSF_HIGH - CONTROLLER_CRSF_CENTER;
    return (uint16_t)((float)CONTROLLER_CRSF_CENTER + normalized * (float)span + 0.5f);
}

bool controller_axes_apply(const controller_input_t *input, uint16_t channels[CRSF_RC_CHANNEL_COUNT])
{
    float roll, pitch, yaw;
    if (!input_calibration_axis(input->lx, &bench_calibration, &roll) ||
        !input_calibration_axis(input->ly, &bench_calibration, &pitch) ||
        !input_calibration_axis(input->rx, &bench_calibration, &yaw)) {
        return false;
    }

    channels[CONTROLLER_AETR_ROLL] = scale_axis(roll);
    channels[CONTROLLER_AETR_PITCH] = scale_axis(pitch);
    channels[CONTROLLER_AETR_YAW] = scale_axis(yaw);
    return true;
}

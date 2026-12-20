#include "axis_processing.h"

#include <stddef.h>

static const input_axis_calibration_t axis_calibration = {INT16_MIN, 0, INT16_MAX, 3000};

bool input_calibration_axis(int16_t raw, const input_axis_calibration_t *calibration, float *out)
{
    if (calibration == NULL || out == NULL) {
        return false;
    }

    const int32_t center = calibration->center;
    const int32_t dead_zone = calibration->dead_zone;
    const int32_t negative_span = center - calibration->minimum;
    const int32_t positive_span = calibration->maximum - center;
    if (negative_span <= dead_zone || positive_span <= dead_zone) {
        return false;
    }

    const int32_t offset = (int32_t)raw - center;
    if (offset <= -negative_span) {
        *out = -1.0f;
    } else if (offset >= positive_span) {
        *out = 1.0f;
    } else if (offset < -dead_zone) {
        *out = (float)(offset + dead_zone) / (float)(negative_span - dead_zone);
    } else if (offset > dead_zone) {
        *out = (float)(offset - dead_zone) / (float)(positive_span - dead_zone);
    } else {
        *out = 0.0f;
    }
    return true;
}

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
    if (!input_calibration_axis(input->lx, &axis_calibration, &roll) ||
        !input_calibration_axis(input->ly, &axis_calibration, &pitch) ||
        !input_calibration_axis(input->rx, &axis_calibration, &yaw)) {
        return false;
    }

    channels[CONTROLLER_AETR_ROLL] = scale_axis(roll);
    channels[CONTROLLER_AETR_PITCH] = scale_axis(pitch);
    channels[CONTROLLER_AETR_YAW] = scale_axis(yaw);
    return true;
}

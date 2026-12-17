#include "input_calibration.h"

#include <stddef.h>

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

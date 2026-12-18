#ifndef CONTROLLER_AXES_H
#define CONTROLLER_AXES_H

#include "controller_input.h"
#include "crsf.h"

enum {
    CONTROLLER_CRSF_LOW = 172,
    CONTROLLER_CRSF_CENTER = 992,
    CONTROLLER_CRSF_HIGH = 1811,
    CONTROLLER_AETR_ROLL = 0,
    CONTROLLER_AETR_PITCH = 1,
    CONTROLLER_AETR_THROTTLE = 2,
    CONTROLLER_AETR_YAW = 3,
    CONTROLLER_AUX1 = 4,
};

typedef struct {
    int16_t minimum;
    int16_t center;
    int16_t maximum;
    uint16_t dead_zone; // Inclusive distance from center in raw counts.
} input_axis_calibration_t;

// Return a normalized value in [-1, 1]. Out is unchanged for an invalid calibration.
bool input_calibration_axis(int16_t raw, const input_axis_calibration_t *calibration, float *out);

// Map LX, LY and RX to the AETR roll, pitch and yaw channels.
bool controller_axes_apply(const controller_input_t *input, uint16_t channels[CRSF_RC_CHANNEL_COUNT]);

#endif

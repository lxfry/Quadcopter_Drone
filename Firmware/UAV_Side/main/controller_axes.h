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

// Write the three directional channels using the bench calibration.
bool controller_axes_apply(const controller_input_t *input, uint16_t channels[CRSF_RC_CHANNEL_COUNT]);

#endif

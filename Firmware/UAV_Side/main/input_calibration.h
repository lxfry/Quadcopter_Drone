#ifndef INPUT_CALIBRATION_H
#define INPUT_CALIBRATION_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    int16_t minimum;
    int16_t center;
    int16_t maximum;
    uint16_t dead_zone; // Inclusive distance from center in raw counts.
} input_axis_calibration_t;

// Return a normalized value in [-1, 1]. Out is unchanged for an invalid calibration.
bool input_calibration_axis(int16_t raw, const input_axis_calibration_t *calibration, float *out);

#endif

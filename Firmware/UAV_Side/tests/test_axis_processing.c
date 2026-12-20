#include "axis_processing.h"

#include <assert.h>
#include <stdio.h>

#ifdef NDEBUG
#error "Run the input calibration tests with assertions enabled."
#endif

static const input_axis_calibration_t nominal = {INT16_MIN, 0, INT16_MAX, 3000};

static float calibrate(const input_axis_calibration_t *calibration, int16_t raw)
{
    float value;
    assert(input_calibration_axis(raw, calibration, &value));
    return value;
}

static void test_measured_neutral_offsets(void)
{
    // LX, LY, RX, and RY neutral range endpoints measured on the wired controller.
    const int16_t neutral[] = {-1691, 1049, -900, 1000, -1500, 1600, -1900, 1600};
    for (size_t i = 0; i < sizeof(neutral) / sizeof(neutral[0]); ++i) {
        assert(calibrate(&nominal, neutral[i]) == 0.0f);
    }
}

static void test_dead_zone_boundaries(void)
{
    assert(calibrate(&nominal, INT16_MIN) == -1.0f);
    assert(calibrate(&nominal, INT16_MAX) == 1.0f);
    assert(calibrate(&nominal, -3000) == 0.0f);
    assert(calibrate(&nominal, 3000) == 0.0f);

    const float negative = calibrate(&nominal, -3001);
    const float positive = calibrate(&nominal, 3001);
    assert(negative < 0.0f && negative > -0.001f);
    assert(positive > 0.0f && positive < 0.001f);
    assert(calibrate(&nominal, -6000) < negative);
    assert(calibrate(&nominal, 6000) > positive);
}

static void test_configurable_axes(void)
{
    const input_axis_calibration_t offset = {-12000, 1000, 31000, 1000};
    assert(calibrate(&offset, -6000) == -0.5f);
    assert(calibrate(&offset, 16500) == 0.5f);
    assert(calibrate(&offset, 1000) == 0.0f);
    assert(calibrate(&offset, 0) == 0.0f);
    assert(calibrate(&offset, 2000) == 0.0f);
    assert(calibrate(&offset, 2001) > 0.0f);
    assert(calibrate(&offset, -12001) == -1.0f);
    assert(calibrate(&offset, 31001) == 1.0f);

    const input_axis_calibration_t no_dead_zone = {-10, 0, 20, 0};
    assert(calibrate(&no_dead_zone, -5) == -0.5f);
    assert(calibrate(&no_dead_zone, 10) == 0.5f);
    assert(calibrate(&no_dead_zone, 0) == 0.0f);
    assert(calibrate(&nominal, 2001) == 0.0f);
}

static void test_invalid_calibration(void)
{
    const input_axis_calibration_t invalid[] = {
        {100, 0, 200, 0},
        {-200, 0, -100, 0},
        {0, 0, 100, 0},
        {-100, 0, 0, 0},
        {-10, 0, 20, 10},
        {-20, 0, 10, 10},
        {-10, 0, 20, 11},
        {INT16_MIN, 0, INT16_MAX, UINT16_MAX},
    };

    float out = 0.25f;
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
        assert(!input_calibration_axis(0, &invalid[i], &out));
        assert(out == 0.25f);
    }
    assert(!input_calibration_axis(0, NULL, &out));
    assert(!input_calibration_axis(0, &nominal, NULL));
}

int main(void)
{
    test_measured_neutral_offsets();
    puts("PASS measured neutral offsets");
    test_dead_zone_boundaries();
    puts("PASS inclusive dead zone and stick endpoints");
    test_configurable_axes();
    puts("PASS independent asymmetric calibration");
    test_invalid_calibration();
    puts("PASS invalid calibration rejection");
    return 0;
}

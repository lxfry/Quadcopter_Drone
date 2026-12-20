#include "crsf_telemetry_supervision.h"

#ifdef NDEBUG
#error "CRSF telemetry supervision tests require assertions to be enabled"
#endif

#include <assert.h>
#include <stdio.h>

static void test_supervision_startup_silence(void)
{
    crsf_telemetry_supervision_t state;
    uint64_t age_ms;
    crsf_telemetry_supervision_init(&state, 5000);

    assert(crsf_telemetry_link_status(&state, 5999, &age_ms) == CRSF_TELEMETRY_WAITING);
    assert(age_ms == 999);
    assert(crsf_telemetry_link_status(&state, 6000, &age_ms) == CRSF_TELEMETRY_SILENT);
    assert(age_ms == 1000 && !state.last_frame.seen);

    crsf_telemetry_note_frame(&state, 6200);
    assert(crsf_telemetry_link_status(&state, 6200, &age_ms) == CRSF_TELEMETRY_ACTIVE);
    assert(age_ms == 0 && state.last_frame.received_ms == 6200 && state.recoveries == 0);
    assert(crsf_telemetry_measurement_status(&state, CRSF_TELEMETRY_BATTERY, 6200, &age_ms) ==
           CRSF_TELEMETRY_UNAVAILABLE);
    assert(age_ms == 0);
}

static void test_supervision_link_recovery(void)
{
    crsf_telemetry_supervision_t state;
    uint64_t age_ms;
    crsf_telemetry_supervision_init(&state, 0);
    crsf_telemetry_note_frame(&state, 0);

    assert(crsf_telemetry_link_status(&state, 999, &age_ms) == CRSF_TELEMETRY_ACTIVE);
    assert(age_ms == 999);
    assert(crsf_telemetry_link_status(&state, 1000, &age_ms) == CRSF_TELEMETRY_SILENT);
    assert(age_ms == 1000);
    assert(crsf_telemetry_link_status(&state, 1150, &age_ms) == CRSF_TELEMETRY_SILENT);
    assert(state.recoveries == 0);

    crsf_telemetry_note_frame(&state, 1200);
    assert(crsf_telemetry_link_status(&state, 1201, &age_ms) == CRSF_TELEMETRY_ACTIVE);
    assert(age_ms == 1 && state.recoveries == 1);
    crsf_telemetry_note_frame(&state, 2199);
    assert(state.recoveries == 1);
    // Nothing samples the link status during this gap.
    crsf_telemetry_note_frame(&state, 3199);
    assert(state.recoveries == 2);
}

static void test_supervision_independent_measurements(void)
{
    crsf_telemetry_supervision_t state;
    uint64_t age_ms;
    crsf_telemetry_supervision_init(&state, 0);
    crsf_telemetry_note_frame(&state, 100);
    crsf_telemetry_note_measurement(&state, CRSF_TELEMETRY_BATTERY, 100);
    crsf_telemetry_note_frame(&state, 300);
    crsf_telemetry_note_measurement(&state, CRSF_TELEMETRY_ATTITUDE, 300);

    assert(crsf_telemetry_measurement_status(&state, CRSF_TELEMETRY_BATTERY, 599, &age_ms) == CRSF_TELEMETRY_FRESH);
    assert(age_ms == 499);
    // An unsupported frame, or a supported frame with an invalid payload, only refreshes the link.
    crsf_telemetry_note_frame(&state, 600);
    assert(crsf_telemetry_link_status(&state, 600, &age_ms) == CRSF_TELEMETRY_ACTIVE);
    assert(age_ms == 0);
    assert(crsf_telemetry_measurement_status(&state, CRSF_TELEMETRY_BATTERY, 600, &age_ms) == CRSF_TELEMETRY_STALE);
    assert(age_ms == 500);
    assert(crsf_telemetry_measurement_status(&state, CRSF_TELEMETRY_ATTITUDE, 600, &age_ms) == CRSF_TELEMETRY_FRESH);
    assert(age_ms == 300);
    assert(crsf_telemetry_measurement_status(&state, CRSF_TELEMETRY_FLIGHT_MODE, 600, &age_ms) ==
           CRSF_TELEMETRY_UNAVAILABLE);

    crsf_telemetry_note_frame(&state, 1600);
    crsf_telemetry_note_measurement(&state, CRSF_TELEMETRY_FLIGHT_MODE, 1600);
    assert(state.recoveries == 1);
    assert(crsf_telemetry_measurement_status(&state, CRSF_TELEMETRY_FLIGHT_MODE, 1601, &age_ms) == CRSF_TELEMETRY_FRESH);
    assert(age_ms == 1);
    assert(crsf_telemetry_measurement_status(&state, CRSF_TELEMETRY_BATTERY, 1601, &age_ms) == CRSF_TELEMETRY_STALE);
    assert(age_ms == 1501);
    assert(crsf_telemetry_measurement_status(&state, CRSF_TELEMETRY_ATTITUDE, 1601, &age_ms) == CRSF_TELEMETRY_STALE);
    assert(age_ms == 1301);

    crsf_telemetry_note_frame(&state, 1700);
    crsf_telemetry_note_measurement(&state, CRSF_TELEMETRY_BATTERY, 1700);
    assert(crsf_telemetry_measurement_status(&state, CRSF_TELEMETRY_BATTERY, 1700, &age_ms) == CRSF_TELEMETRY_FRESH);
    assert(age_ms == 0);
    assert(crsf_telemetry_measurement_status(&state, CRSF_TELEMETRY_ATTITUDE, 1700, &age_ms) == CRSF_TELEMETRY_STALE);
    assert(age_ms == 1400);
}

static void test_supervision_ages_over_32_bit_range(void)
{
    const uint64_t late_ms = (uint64_t)UINT32_MAX + 101;
    crsf_telemetry_supervision_t state;
    uint64_t age_ms;
    crsf_telemetry_supervision_init(&state, 0);
    crsf_telemetry_note_frame(&state, 50);
    crsf_telemetry_note_measurement(&state, CRSF_TELEMETRY_BATTERY, 50);

    assert(crsf_telemetry_link_status(&state, late_ms, &age_ms) == CRSF_TELEMETRY_SILENT);
    assert(age_ms == (uint64_t)UINT32_MAX + 51);
    assert(crsf_telemetry_measurement_status(&state, CRSF_TELEMETRY_BATTERY, late_ms, &age_ms) == CRSF_TELEMETRY_STALE);
    assert(age_ms == (uint64_t)UINT32_MAX + 51);
}

/* Report a pass only after the test returns. */
#define RUN_TEST(test, passed)       \
    do {                            \
        test();                     \
        puts(#test ": PASS");       \
        fflush(stdout);             \
        ++(passed);                 \
    } while (0)

int main(void)
{
    unsigned int passed = 0;
    RUN_TEST(test_supervision_startup_silence, passed);
    RUN_TEST(test_supervision_link_recovery, passed);
    RUN_TEST(test_supervision_independent_measurements, passed);
    RUN_TEST(test_supervision_ages_over_32_bit_range, passed);
    printf("\nTotal passed: %u\n", passed);
    return 0;
}

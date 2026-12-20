#include "throttle_control.h"

#include <assert.h>
#include <stdio.h>

#ifdef NDEBUG
#error "Run the throttle control tests with assertions enabled."
#endif

static void receive(throttle_control_t *control, int64_t time_us, uint32_t session,
                    uint32_t sequence, uint16_t rt, bool arm_pressed)
{
    const throttle_sample_t sample = {
        .received_us = time_us, .session = session, .sequence = sequence,
        .rt = rt, .arm_pressed = arm_pressed,
    };
    throttle_control_accept(control, &sample, time_us);
}

static void expect(throttle_control_t *control, int64_t time_us, bool valid, uint16_t rt, bool arm)
{
    uint16_t actual_rt = UINT16_MAX;
    bool actual_arm = !arm;
    assert(throttle_control_output(control, time_us, &actual_rt, &actual_arm) == valid);
    assert(actual_rt == rt && actual_arm == arm);
}

static void test_arm_and_release(void)
{
    throttle_control_t control = {0};
    expect(&control, 0, false, 0, false);
    receive(&control, 50000, 1, 1, 0, true);    // Already held at startup.
    expect(&control, 50000, true, 0, false);
    receive(&control, 100000, 1, 2, 0, false);
    receive(&control, 150000, 1, 3, 10, true);  // High RT denies the attempt.
    receive(&control, 200000, 1, 4, 0, true);   // Lowering RT cannot arm by itself.
    expect(&control, 200000, true, 0, false);
    receive(&control, 250000, 1, 5, 0, false);
    receive(&control, 300000, 1, 6, 0, true);
    expect(&control, 300000, true, 0, true);
    receive(&control, 350000, 1, 7, 1, true);   // RT moved before the low-throttle dwell.
    expect(&control, 350000, true, 0, false);
    receive(&control, 400000, 1, 8, 0, false);
    receive(&control, 450000, 1, 9, 0, true);
    receive(&control, 500000, 1, 10, 0, true);
    receive(&control, 550000, 1, 11, 1023, true);
    expect(&control, 550000, true, 1023, true);
    receive(&control, 600000, 1, 12, 1023, false);
    expect(&control, 600000, true, 0, false);
}

static void test_link_loss_and_recovery(void)
{
    throttle_control_t control = {0};
    receive(&control, 0, 1, UINT32_MAX, 0, false);
    receive(&control, 50000, 1, 0, 0, true); // Sequence wrap is continuous.
    receive(&control, 100000, 1, 1, 0, true);
    receive(&control, 150000, 1, 2, 512, true);
    receive(&control, 200000, 1, 2, 1023, true); // Duplicate.
    receive(&control, 250000, 1, 1, 1023, true); // Old sequence.
    expect(&control, 399999, true, 512, true);
    expect(&control, 400000, false, 0, false);
    receive(&control, 401000, 1, 3, 0, true);
    expect(&control, 401000, true, 0, false);
    receive(&control, 451000, 1, 4, 0, false);
    receive(&control, 501000, 1, 5, 0, true);
    expect(&control, 501000, true, 0, true);
    receive(&control, 601000, 1, 7, 1023, true); // One missed radio packet within the timeout.
    expect(&control, 601000, true, 1023, true);
    receive(&control, 651000, 2, 1, 0, true); // New radio session clears the request.
    expect(&control, 651000, true, 0, false);

    const throttle_sample_t expired = {.received_us = 701000, .session = 2, .sequence = 2, .rt = 0};
    throttle_control_accept(&control, &expired, 951000);
    expect(&control, 951000, false, 0, false);
}

int main(void)
{
    test_arm_and_release();
    test_link_loss_and_recovery();
    puts("Throttle arming and link supervision: PASS");
    return 0;
}

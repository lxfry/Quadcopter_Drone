#ifndef CONTROLLER_LINK_H
#define CONTROLLER_LINK_H

#include "controller_input.h"

enum { CONTROLLER_LINK_TIMEOUT_US = 250000 };

typedef enum {
    CONTROLLER_REPORT_BASELINE,
    CONTROLLER_REPORT_REPEATED,
    CONTROLLER_REPORT_CHANGED,
} controller_report_observation_t;

typedef struct {
    controller_input_t input;
    int64_t received_us;
    // Receiver time when this Report byte was first seen in the current continuity interval.
    int64_t report_first_seen_us;
    controller_report_observation_t report_observation;
} controller_link_sample_t;

typedef struct {
    controller_link_sample_t latest;
    bool have_sample;
} controller_link_t;

typedef enum {
    CONTROLLER_LINK_REJECTED,
    CONTROLLER_LINK_CONTINUOUS,
    CONTROLLER_LINK_DISCONTINUITY,
} controller_link_result_t;

// Zero-initialize state. Filter the sender MAC and parse the report before passing it here.
// A first sample, changed session, or expired link starts a new continuity interval.
controller_link_result_t controller_link_accept(controller_link_t *state, const controller_input_t *input,
                                                int64_t received_us, int64_t now_us);

// Return the current radio-fresh sample. The view is valid until the next acceptance.
// USB input freshness requires separate evidence.
const controller_link_sample_t *controller_link_current(const controller_link_t *state, int64_t now_us);

#endif

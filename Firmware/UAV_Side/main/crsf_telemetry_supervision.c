#include "crsf_telemetry_supervision.h"

void crsf_telemetry_supervision_init(crsf_telemetry_supervision_t *state, uint64_t now_ms)
{
    *state = (crsf_telemetry_supervision_t){.started_ms = now_ms};
}

void crsf_telemetry_note_frame(crsf_telemetry_supervision_t *state, uint64_t now_ms)
{
    // Count recoveries even when the silence occurred between report snapshots.
    if (state->last_frame.seen && now_ms - state->last_frame.received_ms >= CRSF_TELEMETRY_SILENCE_MS) {
        ++state->recoveries;
    }
    state->last_frame = (crsf_telemetry_timestamp_t){.received_ms = now_ms, .seen = true};
}

void crsf_telemetry_note_measurement(crsf_telemetry_supervision_t *state,
                                     crsf_telemetry_measurement_t measurement, uint64_t now_ms)
{
    state->measurements[measurement] = (crsf_telemetry_timestamp_t){.received_ms = now_ms, .seen = true};
}

crsf_telemetry_link_t crsf_telemetry_link_status(const crsf_telemetry_supervision_t *state,
                                               uint64_t now_ms, uint64_t *age_ms)
{
    const uint64_t reference_ms = state->last_frame.seen ? state->last_frame.received_ms : state->started_ms;
    *age_ms = now_ms - reference_ms;
    if (*age_ms >= CRSF_TELEMETRY_SILENCE_MS) {
        return CRSF_TELEMETRY_SILENT;
    }
    return state->last_frame.seen ? CRSF_TELEMETRY_ACTIVE : CRSF_TELEMETRY_WAITING;
}

crsf_telemetry_freshness_t crsf_telemetry_measurement_status(const crsf_telemetry_supervision_t *state,
                                                            crsf_telemetry_measurement_t measurement,
                                                            uint64_t now_ms, uint64_t *age_ms)
{
    const crsf_telemetry_timestamp_t sample = state->measurements[measurement];
    if (!sample.seen) {
        *age_ms = 0;
        return CRSF_TELEMETRY_UNAVAILABLE;
    }
    *age_ms = now_ms - sample.received_ms;
    return *age_ms < CRSF_TELEMETRY_STALE_MS ? CRSF_TELEMETRY_FRESH : CRSF_TELEMETRY_STALE;
}

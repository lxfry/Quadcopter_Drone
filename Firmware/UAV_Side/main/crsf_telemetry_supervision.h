#ifndef CRSF_TELEMETRY_SUPERVISION_H
#define CRSF_TELEMETRY_SUPERVISION_H

#include <stdbool.h>
#include <stdint.h>

enum {
    CRSF_TELEMETRY_SILENCE_MS = 1000,
    CRSF_TELEMETRY_STALE_MS = 500,
};

typedef enum {
    CRSF_TELEMETRY_BATTERY,
    CRSF_TELEMETRY_ATTITUDE,
    CRSF_TELEMETRY_FLIGHT_MODE,
    CRSF_TELEMETRY_MEASUREMENT_COUNT,
} crsf_telemetry_measurement_t;

typedef enum {
    CRSF_TELEMETRY_WAITING,
    CRSF_TELEMETRY_ACTIVE,
    CRSF_TELEMETRY_SILENT,
} crsf_telemetry_link_t;

typedef enum {
    CRSF_TELEMETRY_UNAVAILABLE,
    CRSF_TELEMETRY_FRESH,
    CRSF_TELEMETRY_STALE,
} crsf_telemetry_freshness_t;

typedef struct {
    uint64_t received_ms;
    bool seen;
} crsf_telemetry_timestamp_t;

/* Diagnostic state. All timestamps use the same monotonic clock in milliseconds. */
typedef struct {
    uint64_t started_ms;
    crsf_telemetry_timestamp_t last_frame;
    crsf_telemetry_timestamp_t measurements[CRSF_TELEMETRY_MEASUREMENT_COUNT];
    uint64_t recoveries;
} crsf_telemetry_supervision_t;

void crsf_telemetry_supervision_init(crsf_telemetry_supervision_t *state, uint64_t now_ms);

/* Record a structurally valid frame. The first frame establishes the link. */
void crsf_telemetry_note_frame(crsf_telemetry_supervision_t *state, uint64_t now_ms);

/* Record a successful decode of the given measurement. */
void crsf_telemetry_note_measurement(crsf_telemetry_supervision_t *state,
                                     crsf_telemetry_measurement_t measurement, uint64_t now_ms);

/* Write the age of the last valid frame, or time since startup before any frame. */
crsf_telemetry_link_t crsf_telemetry_link_status(const crsf_telemetry_supervision_t *state,
                                               uint64_t now_ms, uint64_t *age_ms);

/* Write the age of the last decoded sample, or zero when it is unavailable. */
crsf_telemetry_freshness_t crsf_telemetry_measurement_status(const crsf_telemetry_supervision_t *state,
                                                            crsf_telemetry_measurement_t measurement,
                                                            uint64_t now_ms, uint64_t *age_ms);

#endif // CRSF_TELEMETRY_SUPERVISION_H

#ifndef CRSF_H
#define CRSF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    CRSF_SERIAL_SYNC_BYTE = 0xC8, // Default start byte for a serial stream.
    CRSF_FRAME_SIZE_MIN = 4,  // Sync/address, length, type, and CRC.
    CRSF_FRAME_SIZE_MAX = 64, // Complete frame, including sync/address and CRC.
    // Broadcast payload capacity excludes the four framing bytes.
    CRSF_BROADCAST_PAYLOAD_SIZE_MAX = CRSF_FRAME_SIZE_MAX - CRSF_FRAME_SIZE_MIN,
    // The extended header uses two more bytes for destination and origin.
    CRSF_EXTENDED_PAYLOAD_SIZE_MAX = CRSF_BROADCAST_PAYLOAD_SIZE_MAX - 2,
};

/* Parsed metadata and a read-only view of the caller's payload bytes. */
typedef struct {
    uint8_t sync_address;    // First byte of the wire frame.
    uint8_t type;
    bool is_extended;
    uint8_t destination;     // Valid when is_extended is true.
    uint8_t origin;          // Valid when is_extended is true.
    const uint8_t *payload;   // NULL when payload_length is zero.
    size_t payload_length;   // Excludes routing addresses and the outer CRC.
} crsf_parsed_frame_t;

/* Compute CRC-8/DVB-S2 over a byte span. Empty or NULL input returns zero. */
uint8_t crsf_crc8_dvb_s2(const uint8_t *data, size_t size);

/* Check the length and outer CRC of exactly one complete frame. */
bool crsf_validate_frame(const uint8_t *frame, size_t size);

/* Parse exactly one complete frame. On failure, return false without writing out.
 * The caller owns frame and out, which must not overlap. Keep the input buffer
 * alive and unchanged while using the payload view. Payload contents are opaque.
 */
bool crsf_parse_frame(const uint8_t *frame, size_t size, crsf_parsed_frame_t *out);

enum {
    CRSF_FRAME_TYPE_BATTERY_SENSOR = 0x08,
    CRSF_FRAME_TYPE_RC_CHANNELS_PACKED = 0x16,
    CRSF_FRAME_TYPE_ATTITUDE = 0x1E,
    CRSF_FRAME_TYPE_FLIGHT_MODE = 0x21,
};

enum {
    CRSF_RC_CHANNEL_COUNT = 16,
    CRSF_RC_CHANNEL_BITS = 11,
    CRSF_RC_CHANNEL_MAX = (1 << CRSF_RC_CHANNEL_BITS) - 1,
    CRSF_RC_PAYLOAD_SIZE = CRSF_RC_CHANNEL_COUNT * CRSF_RC_CHANNEL_BITS / 8,
    CRSF_RC_FRAME_SIZE = CRSF_FRAME_SIZE_MIN + CRSF_RC_PAYLOAD_SIZE,
};

/* Encode 16 raw channel values in wire order for the flight controller.
 * The caller supplies non-overlapping arrays of the indicated sizes.
 * Return false for a NULL argument or a value above 11 bits, leaving frame unchanged.
 */
bool crsf_encode_rc_channels(const uint16_t channels[CRSF_RC_CHANNEL_COUNT],
                             uint8_t frame[CRSF_RC_FRAME_SIZE]);

/* Attitude angles in radians, within [-pi, pi]. */
typedef struct {
    float pitch_rad;
    float roll_rad;
    float yaw_rad;
} crsf_attitude_t;

/* Owned copy of the mode text, including any Betaflight suffix. */
typedef struct {
    char text[CRSF_BROADCAST_PAYLOAD_SIZE_MAX]; // NUL-terminated.
    size_t length;                             // Text length excluding the NUL.
} crsf_flight_mode_t;

/* Battery sensor readings in physical units. */
typedef struct {
    float voltage_v;         // Reported voltage. The frame carries no pack/cell indicator.
    float current_a;         // Signed current in amperes.
    uint32_t capacity_mah;   // Consumed capacity in milliampere-hours.
    uint8_t remaining_pct;   // Remaining capacity, 0 to 100 percent.
    uint8_t sensor_id;       // Zero when the optional ID is absent.
} crsf_battery_t;

/* Decode the eight-byte battery payload and its optional sensor ID from a
 * parsed frame. Ignore later extension bytes. Return false on invalid input
 * and leave out unchanged.
 */
bool crsf_decode_battery(const crsf_parsed_frame_t *frame, crsf_battery_t *out);

/* Decode attitude from an already parsed frame. Require all three angles and
 * ignore trailing fields. Return false on invalid input and leave out unchanged.
 */
bool crsf_decode_attitude(const crsf_parsed_frame_t *frame, crsf_attitude_t *out);

/* Copy mode text from an already parsed frame through its first NUL. The
 * output survives reuse of the input buffer. Return false on invalid input
 * and leave out unchanged.
 */
bool crsf_decode_flight_mode(const crsf_parsed_frame_t *frame, crsf_flight_mode_t *out);

/* Return true for a sync or device address expected on this stream. */
typedef bool (*crsf_stream_address_filter_t)(uint8_t sync_address);

/* Called synchronously for each frame. Copy any data needed after the call. */
typedef void (*crsf_stream_frame_handler_t)(const crsf_parsed_frame_t *frame, void *context);

/* Rejected candidate counts since initialization. Resync may examine multiple
 * candidates in a damaged region. Noise outside a candidate is skipped.
 */
typedef struct {
    size_t invalid_length;   // Declared length outside the protocol range.
    size_t invalid_crc;      // Complete candidate with a mismatched outer CRC.
    size_t malformed_header; // Valid outer CRC but invalid frame structure.
    size_t truncated;        // Incomplete candidate at the end of a burst.
} crsf_stream_errors_t;

/* Caller-owned parser state. Initialize it before use and treat members other
 * than the readable error counters as implementation state.
 */
typedef struct {
    uint8_t buffer[CRSF_FRAME_SIZE_MAX];
    size_t buffered;
    crsf_stream_address_filter_t accept_address;
    crsf_stream_errors_t errors;
} crsf_stream_t;

/* Clear buffered bytes and counters. A NULL filter accepts only the serial
 * sync byte. A custom filter can accept broadcast and device addresses.
 */
void crsf_stream_init(crsf_stream_t *stream, crsf_stream_address_filter_t accept_address);

/* Consume size bytes and return the number of frames delivered to handler.
 * Retain an incomplete candidate across calls. Input may be reused on return
 * and must not overlap stream. NULL stream, data, or handler yields zero.
 * Both callbacks must leave this parser state alone during the call.
 */
size_t crsf_stream_feed(crsf_stream_t *stream, const uint8_t *data, size_t size,
                        crsf_stream_frame_handler_t handler, void *context);

/* At a known end of burst or after a caller-detected receive gap, discard
 * incomplete candidates and deliver any complete frames buffered behind them.
 * Return the number delivered. NULL stream or handler yields zero.
 */
size_t crsf_stream_end_burst(crsf_stream_t *stream, crsf_stream_frame_handler_t handler, void *context);

#endif // CRSF_H

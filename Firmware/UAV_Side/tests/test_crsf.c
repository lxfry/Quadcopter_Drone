#include "crsf.h"
#include "crsf_telemetry_supervision.h"

#ifdef NDEBUG
#error "CRSF tests require assertions to be enabled"
#endif

#include <assert.h>
#include <stdio.h>
#include <string.h>

/* The expected CRCs are fixed vectors, independent of the functions under test. */
static void test_crc(void)
{
    const uint8_t check[] = "123456789";
    assert(crsf_crc8_dvb_s2(check, sizeof(check) - 1) == 0xBC);
    assert(crsf_crc8_dvb_s2(check, 0) == 0);
    assert(crsf_crc8_dvb_s2(NULL, sizeof(check)) == 0);
}

static void test_encode_rc_channels(void)
{
    uint16_t channels[CRSF_RC_CHANNEL_COUNT] = {
        0, 1, 172, 992, 1811, 2047, 0x555, 0x2AA, 42, 1023, 1024, 73, 1700, 2, 512, 1536,
    };
    // Fixed vector calculated from the concatenated 11-bit fields and polynomial CRC.
    const uint8_t expected[] = {
        0xC8, 0x18, 0x16, 0x00, 0x08, 0x00, 0x2B, 0xC0, 0x37, 0xF1, 0xFF, 0x57, 0x55,
        0x55, 0x2A, 0xF8, 0x1F, 0x00, 0x93, 0x40, 0x6A, 0x01, 0x00, 0x08, 0xC0, 0xF8,
    };
    uint8_t frame[CRSF_RC_FRAME_SIZE];
    assert(sizeof(frame) == sizeof(expected));
    assert(crsf_encode_rc_channels(channels, frame));
    assert(memcmp(frame, expected, sizeof(expected)) == 0);
    assert(crsf_validate_frame(frame, sizeof(frame)));

    assert(!crsf_encode_rc_channels(NULL, frame));
    assert(!crsf_encode_rc_channels(channels, NULL));
    channels[CRSF_RC_CHANNEL_COUNT - 1] = CRSF_RC_CHANNEL_MAX + 1;
    assert(!crsf_encode_rc_channels(channels, frame));
    assert(memcmp(frame, expected, sizeof(expected)) == 0);
}

static void test_valid_frames(void)
{
    const uint8_t minimum[] = {0xC8, 2, 0x00, 0x00};
    const uint8_t heartbeat[] = {0xC8, 4, 0x0B, 0x00, 0xC8, 0xED};
    const uint8_t ping[] = {0x00, 4, 0x28, 0x00, 0xEA, 0x54};
    const uint8_t maximum[64] = {0xC8, 62, 0x02, [62] = 0xA5, [63] = 0xE3};

    assert(CRSF_FRAME_SIZE_MIN == sizeof(minimum));
    assert(CRSF_FRAME_SIZE_MAX == sizeof(maximum));
    assert(CRSF_BROADCAST_PAYLOAD_SIZE_MAX == 60);
    assert(CRSF_EXTENDED_PAYLOAD_SIZE_MAX == 58);
    assert(crsf_validate_frame(minimum, sizeof(minimum)));
    assert(crsf_validate_frame(heartbeat, sizeof(heartbeat)));
    assert(crsf_validate_frame(ping, sizeof(ping)));
    assert(crsf_validate_frame(maximum, sizeof(maximum)));
}

static void test_corrupted_frames(void)
{
    uint8_t frame[] = {0xC8, 4, 0x28, 0x00, 0xEA, 0x54};
    assert(crsf_validate_frame(frame, sizeof(frame)));

    // Flip one bit in each CRC-covered byte and in the CRC itself.
    for (size_t i = 2; i < sizeof(frame); ++i) {
        frame[i] ^= 0x01;
        assert(!crsf_validate_frame(frame, sizeof(frame)));
        frame[i] ^= 0x01;
    }
}

static void test_invalid_lengths(void)
{
    const uint8_t truncated[] = {0xC8, 4, 0x0B, 0x00, 0xC8};
    const uint8_t trailing[] = {0xC8, 4, 0x0B, 0x00, 0xC8, 0xED, 0x00};
    const uint8_t below_minimum[] = {0xC8, 1, 0x00};
    const uint8_t above_maximum[65] = {0xC8, 63};
    const uint8_t oversized_declaration[] = {0xC8, 255, 0x0B, 0x00};

    assert(!crsf_validate_frame(NULL, sizeof(truncated)));
    for (size_t size = 0; size <= sizeof(truncated); ++size) {
        assert(!crsf_validate_frame(truncated, size));
    }
    assert(!crsf_validate_frame(trailing, sizeof(trailing)));
    assert(!crsf_validate_frame(below_minimum, sizeof(below_minimum)));
    assert(!crsf_validate_frame(above_maximum, sizeof(above_maximum)));
    assert(!crsf_validate_frame(oversized_declaration, sizeof(oversized_declaration)));
}

static void test_parse_short_frame(void)
{
    const uint8_t heartbeat[] = {0xC8, 4, 0x0B, 0x00, 0xC8, 0xED};
    const uint8_t empty[] = {0xEC, 2, 0x26, 0x25};
    const uint8_t maximum[64] = {0xC8, 62, 0x02, [62] = 0xA5, [63] = 0xE3};
    crsf_parsed_frame_t parsed;

    assert(crsf_parse_frame(heartbeat, sizeof(heartbeat), &parsed));
    assert(parsed.sync_address == 0xC8);
    assert(parsed.type == 0x0B);
    assert(!parsed.is_extended);
    assert(parsed.payload == heartbeat + 3);
    assert(parsed.payload_length == 2);
    assert(parsed.payload[0] == 0x00 && parsed.payload[1] == 0xC8);

    assert(crsf_parse_frame(empty, sizeof(empty), &parsed));
    assert(parsed.sync_address == 0xEC);
    assert(parsed.type == 0x26);
    assert(!parsed.is_extended);
    assert(parsed.payload == NULL && parsed.payload_length == 0);

    assert(crsf_parse_frame(maximum, sizeof(maximum), &parsed));
    assert(parsed.payload == maximum + 3);
    assert(parsed.payload_length == CRSF_BROADCAST_PAYLOAD_SIZE_MAX);
    assert(parsed.payload[parsed.payload_length - 1] == 0xA5);
}

static void test_parse_extended_frame(void)
{
    const uint8_t read[] = {0xC8, 6, 0x2C, 0xEC, 0xEA, 0x04, 0x00, 0x2B};
    const uint8_t ping[] = {0x00, 4, 0x28, 0x00, 0xEA, 0x54};
    const uint8_t maximum[64] = {0xC8, 62, 0x2C, 0xEC, 0xEA, [62] = 0xA5, [63] = 0x19};
    crsf_parsed_frame_t parsed;

    assert(crsf_parse_frame(read, sizeof(read), &parsed));
    assert(parsed.sync_address == 0xC8);
    assert(parsed.type == 0x2C);
    assert(parsed.is_extended);
    assert(parsed.destination == 0xEC && parsed.origin == 0xEA);
    assert(parsed.payload == read + 5);
    assert(parsed.payload_length == 2);
    assert(parsed.payload[0] == 0x04 && parsed.payload[1] == 0x00);

    assert(crsf_parse_frame(ping, sizeof(ping), &parsed));
    assert(parsed.sync_address == 0x00);
    assert(parsed.type == 0x28);
    assert(parsed.is_extended);
    assert(parsed.destination == 0x00 && parsed.origin == 0xEA);
    assert(parsed.payload == NULL && parsed.payload_length == 0);

    assert(crsf_parse_frame(maximum, sizeof(maximum), &parsed));
    assert(parsed.payload == maximum + 5);
    assert(parsed.payload_length == CRSF_EXTENDED_PAYLOAD_SIZE_MAX);
    assert(parsed.payload[parsed.payload_length - 1] == 0xA5);
}

static void test_parse_short_header_exceptions(void)
{
    const uint8_t frames[][14] = {
        {0xC8, 12, 0x34, 0, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0xD9},
        {0xC8, 9, 0x80, 0xF0, 0x50, 0, 0, 0, 0, 1, 0x28},
        {0xEE, 5, 0x81, 0x4F, 0x57, 0xA0, 0xCA},
        {0xEA, 3, 0x82, 0xA0, 0xF6},
        {0xC8, 5, 0xAA, 0, 1, 0xFD, 0x82},
    };
    crsf_parsed_frame_t parsed;

    for (size_t i = 0; i < sizeof(frames) / sizeof(frames[0]); ++i) {
        const uint8_t *frame = frames[i];
        const size_t size = (size_t)frame[1] + 2;
        assert(crsf_parse_frame(frame, size, &parsed));
        assert(parsed.type == frame[2]);
        assert(!parsed.is_extended);
        assert(parsed.payload == frame + 3);
        assert(parsed.payload_length == size - 4);
    }
}

static void test_parse_invalid_frames(void)
{
    const uint8_t heartbeat[] = {0xC8, 4, 0x0B, 0x00, 0xC8, 0xED};
    const uint8_t bad_crc[] = {0xC8, 4, 0x0B, 0x00, 0xC8, 0xEC};
    const uint8_t no_addresses[] = {0xC8, 2, 0x28, 0x8D};
    const uint8_t no_origin[] = {0xC8, 3, 0x28, 0xEC, 0xEC};
    crsf_parsed_frame_t parsed = {.type = 0xFF};

    assert(!crsf_parse_frame(NULL, sizeof(heartbeat), &parsed));
    assert(!crsf_parse_frame(heartbeat, sizeof(heartbeat), NULL));
    assert(!crsf_parse_frame(heartbeat, sizeof(heartbeat) - 1, &parsed));
    assert(!crsf_parse_frame(bad_crc, sizeof(bad_crc), &parsed));

    // Both frames pass outer integrity checks but lack a complete extended header.
    assert(crsf_validate_frame(no_addresses, sizeof(no_addresses)));
    assert(crsf_validate_frame(no_origin, sizeof(no_origin)));
    assert(!crsf_parse_frame(no_addresses, sizeof(no_addresses), &parsed));
    assert(!crsf_parse_frame(no_origin, sizeof(no_origin), &parsed));
    assert(parsed.type == 0xFF && parsed.payload == NULL);
}

static const uint8_t stream_heartbeat[] = {0xC8, 4, 0x0B, 0x00, 0xEC, 0xB7};
static const uint8_t stream_ping[] = {0xC8, 4, 0x28, 0x00, 0xEA, 0x54};

typedef struct {
    crsf_parsed_frame_t frames[4];
    uint8_t payloads[4][CRSF_BROADCAST_PAYLOAD_SIZE_MAX];
    size_t count;
} stream_capture_t;

static void capture_frame(const crsf_parsed_frame_t *frame, void *context)
{
    stream_capture_t *capture = context;
    assert(capture->count < sizeof(capture->frames) / sizeof(capture->frames[0]));
    assert(frame->payload_length <= sizeof(capture->payloads[0]));
    const size_t index = capture->count++;
    capture->frames[index] = *frame;
    if (frame->payload_length != 0) {
        memcpy(capture->payloads[index], frame->payload, frame->payload_length);
        capture->frames[index].payload = capture->payloads[index];
    }
}

static void test_stream_fragmentation(void)
{
    for (size_t split = 1; split < sizeof(stream_heartbeat); ++split) {
        crsf_stream_t stream;
        stream_capture_t capture = {0};
        crsf_stream_init(&stream, NULL);

        assert(crsf_stream_feed(&stream, stream_heartbeat, split, capture_frame, &capture) == 0);
        assert(capture.count == 0);
        assert(crsf_stream_feed(&stream, stream_heartbeat + split, sizeof(stream_heartbeat) - split,
                                capture_frame, &capture) == 1);
        assert(capture.count == 1);
        assert(capture.frames[0].sync_address == 0xC8 && capture.frames[0].type == 0x0B);
        assert(!capture.frames[0].is_extended && capture.frames[0].payload_length == 2);
        assert(capture.frames[0].payload[0] == 0x00 && capture.frames[0].payload[1] == 0xEC);
        assert(crsf_stream_end_burst(&stream, capture_frame, &capture) == 0);
        assert(stream.errors.truncated == 0);
    }
}

static void test_stream_consecutive_frames(void)
{
    uint8_t input[sizeof(stream_heartbeat) + sizeof(stream_ping)];
    memcpy(input, stream_heartbeat, sizeof(stream_heartbeat));
    memcpy(input + sizeof(stream_heartbeat), stream_ping, sizeof(stream_ping));
    crsf_stream_t stream;
    stream_capture_t capture = {0};
    crsf_stream_init(&stream, NULL);

    assert(crsf_stream_feed(&stream, input, sizeof(input), capture_frame, &capture) == 2);
    assert(capture.count == 2);
    assert(capture.frames[0].type == 0x0B && capture.frames[1].type == 0x28);
    assert(capture.frames[1].is_extended);
    assert(capture.frames[1].destination == 0x00 && capture.frames[1].origin == 0xEA);
    assert(capture.frames[1].payload == NULL && capture.frames[1].payload_length == 0);
}

static void test_stream_corruption_and_resync(void)
{
    const uint8_t bad[] = {
        0x55,                         // Noise outside a candidate.
        0xC8, 1, 0x55,                // Invalid length.
        0xC8, 63, 0x55,               // Above the maximum length.
        0xC8, 4, 0x0B, 0, 0xEC, 0xB6, // Bad CRC.
        0xC8, 2, 0x28, 0x8D,          // Valid CRC, missing routing bytes.
        0xC8, 6, 0x0B,                // A plausible length that overlaps the next frame.
    };
    crsf_stream_t stream;
    stream_capture_t capture = {0};
    crsf_stream_init(&stream, NULL);

    assert(crsf_stream_feed(&stream, bad, sizeof(bad), capture_frame, &capture) == 0);
    assert(crsf_stream_feed(&stream, stream_heartbeat, sizeof(stream_heartbeat), capture_frame, &capture) == 1);
    assert(capture.count == 1 && capture.frames[0].type == 0x0B);
    assert(stream.errors.invalid_length == 2);
    assert(stream.errors.invalid_crc == 2);
    assert(stream.errors.malformed_header == 1);
    assert(stream.errors.truncated == 0);
}

static void test_stream_end_of_burst(void)
{
    const uint8_t incomplete[] = {0xC8, 62};
    crsf_stream_t stream;
    stream_capture_t capture = {0};
    crsf_stream_init(&stream, NULL);

    assert(crsf_stream_feed(&stream, incomplete, sizeof(incomplete), capture_frame, &capture) == 0);
    assert(crsf_stream_feed(&stream, stream_heartbeat, sizeof(stream_heartbeat), capture_frame, &capture) == 0);
    assert(crsf_stream_end_burst(&stream, capture_frame, &capture) == 1);
    assert(capture.count == 1 && capture.frames[0].type == 0x0B);
    assert(stream.errors.truncated == 1);

    assert(crsf_stream_feed(&stream, stream_ping, 1, capture_frame, &capture) == 0);
    assert(crsf_stream_end_burst(&stream, capture_frame, &capture) == 0);
    assert(stream.errors.truncated == 2);
    assert(crsf_stream_feed(&stream, stream_ping, sizeof(stream_ping), capture_frame, &capture) == 1);
    assert(crsf_stream_end_burst(&stream, capture_frame, &capture) == 0);
    assert(capture.count == 2);
}

static void test_stream_buffer_boundaries(void)
{
    // The payload contains an entire CRC-valid heartbeat. Only the outer frame belongs to the stream.
    const uint8_t maximum[64] = {
        0xC8, 62, 0x02, 0xC8, 4, 0x0B, 0, 0xC8, 0xED, [62] = 0xA5, [63] = 0xBA,
    };
    crsf_stream_t stream;
    stream_capture_t capture = {0};
    crsf_stream_init(&stream, NULL);

    for (size_t i = 0; i < sizeof(maximum) - 1; ++i) {
        assert(crsf_stream_feed(&stream, maximum + i, 1, capture_frame, &capture) == 0);
    }
    assert(crsf_stream_feed(&stream, maximum + sizeof(maximum) - 1, 1, capture_frame, &capture) == 1);
    assert(capture.frames[0].type == 0x02);
    assert(capture.frames[0].payload_length == CRSF_BROADCAST_PAYLOAD_SIZE_MAX);
    assert(memcmp(capture.frames[0].payload, maximum + 3, CRSF_BROADCAST_PAYLOAD_SIZE_MAX) == 0);

    // Cross multiple internal buffer boundaries in a single call, including one in a frame header.
    uint8_t input[4 * CRSF_FRAME_SIZE_MAX];
    const size_t offset = 2 * CRSF_FRAME_SIZE_MAX - 1;
    memset(input, 0x55, sizeof(input));
    memcpy(input + offset, maximum, sizeof(maximum));
    memcpy(input + offset + sizeof(maximum), stream_heartbeat, sizeof(stream_heartbeat));
    assert(crsf_stream_feed(&stream, input, sizeof(input), capture_frame, &capture) == 2);
    assert(capture.count == 3 && capture.frames[1].type == 0x02 && capture.frames[2].type == 0x0B);
    assert(crsf_stream_end_burst(&stream, capture_frame, &capture) == 0);
    assert(stream.errors.invalid_length == 0 && stream.errors.invalid_crc == 0);
}

static bool accept_test_address(uint8_t address)
{
    return address == CRSF_SERIAL_SYNC_BYTE || address == 0x00 || address == 0xEC;
}

static void test_stream_filter_and_arguments(void)
{
    const uint8_t input[] = {0x00, 4, 0x28, 0x00, 0xEA, 0x54, 0xEC, 4, 0x0B, 0, 0xEC, 0xB7};
    crsf_stream_t stream;
    stream_capture_t capture = {0};
    crsf_stream_init(NULL, NULL);
    crsf_stream_init(&stream, NULL);

    assert(crsf_stream_feed(NULL, input, sizeof(input), capture_frame, &capture) == 0);
    assert(crsf_stream_feed(&stream, NULL, sizeof(input), capture_frame, &capture) == 0);
    assert(crsf_stream_feed(&stream, input, sizeof(input), NULL, &capture) == 0);
    assert(crsf_stream_feed(&stream, input, 0, capture_frame, &capture) == 0);
    assert(crsf_stream_end_burst(NULL, capture_frame, &capture) == 0);
    assert(crsf_stream_end_burst(&stream, NULL, &capture) == 0);
    assert(crsf_stream_feed(&stream, input, sizeof(input), capture_frame, &capture) == 0);

    crsf_stream_init(&stream, accept_test_address);
    assert(crsf_stream_feed(&stream, input, sizeof(input), capture_frame, &capture) == 2);
    assert(capture.count == 2);
    assert(capture.frames[0].sync_address == 0x00 && capture.frames[1].sync_address == 0xEC);
}

static void test_decode_attitude_reference(void)
{
    // Betaflight order is pitch, roll, yaw. The reference CRC is 0x9D.
    const uint8_t wire[] = {0xC8, 8, 0x1E, 0x27, 0x10, 0xB1, 0xE0, 0x04, 0xD2, 0x9D};
    const uint8_t extended_payload[] = {0x7A, 0xB7, 0x85, 0x49, 0x00, 0x00, 0xFF};
    crsf_parsed_frame_t frame;
    crsf_attitude_t attitude;

    assert(crsf_parse_frame(wire, sizeof(wire), &frame));
    assert(crsf_decode_attitude(&frame, &attitude));
    assert(attitude.pitch_rad == 1.0f);
    assert(attitude.roll_rad == -2.0f);
    assert(attitude.yaw_rad == 0.1234f);

    frame.payload = extended_payload;
    frame.payload_length = sizeof(extended_payload);
    assert(crsf_decode_attitude(&frame, &attitude));
    assert(attitude.pitch_rad == 3.1415f);
    assert(attitude.roll_rad == -3.1415f);
    assert(attitude.yaw_rad == 0.0f);
}

static void test_decode_attitude_rejects_malformed(void)
{
    const uint8_t invalid_angles[][6] = {
        {0x7A, 0xB8, 0, 0, 0, 0}, // One count past the positive limit.
        {0, 0, 0x85, 0x48, 0, 0}, // One count past the negative limit.
        {0, 0, 0, 0, 0x80, 0},    // INT16_MIN on the wire.
    };
    const uint8_t short_payload[] = {0, 0, 0, 0, 0};
    crsf_parsed_frame_t frame = {
        .type = CRSF_FRAME_TYPE_ATTITUDE,
        .payload = short_payload,
        .payload_length = sizeof(short_payload),
    };
    crsf_attitude_t attitude = {1.0f, 2.0f, 3.0f};

    assert(!crsf_decode_attitude(&frame, &attitude));
    for (size_t i = 0; i < sizeof(invalid_angles) / sizeof(invalid_angles[0]); ++i) {
        frame.payload = invalid_angles[i];
        frame.payload_length = sizeof(invalid_angles[i]);
        assert(!crsf_decode_attitude(&frame, &attitude));
    }
    frame.payload_length = CRSF_BROADCAST_PAYLOAD_SIZE_MAX + 1;
    assert(!crsf_decode_attitude(&frame, &attitude));
    frame.payload_length = sizeof(invalid_angles[0]);
    frame.payload = NULL;
    assert(!crsf_decode_attitude(&frame, &attitude));
    frame.payload = invalid_angles[0];
    assert(!crsf_decode_attitude(&frame, NULL));
    assert(!crsf_decode_attitude(NULL, &attitude));
    assert(attitude.pitch_rad == 1.0f && attitude.roll_rad == 2.0f && attitude.yaw_rad == 3.0f);
}

static void test_decode_flight_mode_reference(void)
{
    // ACRO* is the Betaflight text including its suffix. Reference CRC is 0x14.
    uint8_t wire[] = {0xC8, 8, 0x21, 0x41, 0x43, 0x52, 0x4F, 0x2A, 0x00, 0x14};
    const uint8_t with_trailing_fields[] = {0x41, 0x49, 0x52, 0, 0xFF};
    const uint8_t empty_text[] = {0};
    crsf_parsed_frame_t frame;
    crsf_flight_mode_t mode;

    assert(crsf_parse_frame(wire, sizeof(wire), &frame));
    assert(crsf_decode_flight_mode(&frame, &mode));
    memset(wire, 0, sizeof(wire));
    assert(mode.length == 5 && strcmp(mode.text, "ACRO*") == 0);

    frame.payload = with_trailing_fields;
    frame.payload_length = sizeof(with_trailing_fields);
    assert(crsf_decode_flight_mode(&frame, &mode));
    assert(mode.length == 3 && strcmp(mode.text, "AIR") == 0);

    uint8_t maximum[CRSF_BROADCAST_PAYLOAD_SIZE_MAX];
    memset(maximum, 'X', sizeof(maximum));
    maximum[sizeof(maximum) - 1] = 0;
    frame.payload = maximum;
    frame.payload_length = sizeof(maximum);
    assert(crsf_decode_flight_mode(&frame, &mode));
    assert(mode.length == sizeof(maximum) - 1 && memcmp(mode.text, maximum, sizeof(maximum)) == 0);

    frame.payload = empty_text;
    frame.payload_length = sizeof(empty_text);
    assert(crsf_decode_flight_mode(&frame, &mode));
    assert(mode.length == 0 && mode.text[0] == '\0');
}

static void test_decode_flight_mode_rejects_malformed(void)
{
    const uint8_t unterminated_wire[] = {0xC8, 5, 0x21, 0x41, 0x49, 0x52, 0x77};
    uint8_t text[CRSF_BROADCAST_PAYLOAD_SIZE_MAX];
    memset(text, 'X', sizeof(text));
    crsf_parsed_frame_t frame;
    crsf_flight_mode_t mode = {.text = "WAIT*", .length = 5};

    assert(crsf_parse_frame(unterminated_wire, sizeof(unterminated_wire), &frame));
    assert(!crsf_decode_flight_mode(&frame, &mode));
    frame.payload = text;
    frame.payload_length = sizeof(text);
    assert(!crsf_decode_flight_mode(&frame, &mode));
    frame.payload_length = sizeof(text) + 1;
    assert(!crsf_decode_flight_mode(&frame, &mode));
    frame.payload_length = 0;
    assert(!crsf_decode_flight_mode(&frame, &mode));
    frame.payload = NULL;
    frame.payload_length = 1;
    assert(!crsf_decode_flight_mode(&frame, &mode));
    frame.payload = text;
    assert(!crsf_decode_flight_mode(&frame, NULL));
    assert(!crsf_decode_flight_mode(NULL, &mode));
    assert(mode.length == 5 && strcmp(mode.text, "WAIT*") == 0);
}

static void test_decode_telemetry_rejects_wrong_header(void)
{
    const uint8_t mode_text[] = {0x41, 0x49, 0x52, 0, 0, 0};
    const uint8_t angles[] = {0, 0, 0, 0, 0, 0};
    crsf_parsed_frame_t frame = {.type = CRSF_FRAME_TYPE_ATTITUDE, .payload = angles, .payload_length = sizeof(angles)};
    crsf_attitude_t attitude;
    crsf_flight_mode_t mode;

    assert(!crsf_decode_flight_mode(&frame, &mode));
    frame.is_extended = true;
    assert(!crsf_decode_attitude(&frame, &attitude));
    frame.type = CRSF_FRAME_TYPE_FLIGHT_MODE;
    frame.payload = mode_text;
    frame.payload_length = sizeof(mode_text);
    assert(!crsf_decode_flight_mode(&frame, &mode));
    frame.is_extended = false;
    assert(!crsf_decode_attitude(&frame, &attitude));
}

static void test_decode_battery_betaflight_reference(void)
{
    // Betaflight 4.5.1 sends eight payload bytes in both voltage reporting modes.
    const uint8_t pack[] = {0xC8, 10, 0x08, 0x00, 0xA8, 0x00, 0x7B, 0x01, 0x23, 0x45, 75, 0xB6};
    const uint8_t cell[] = {0xC8, 10, 0x08, 0x00, 0x2A, 0xFF, 0xF1, 0xAB, 0xCD, 0xEF, 100, 0x07};
    crsf_parsed_frame_t frame;
    crsf_battery_t battery;

    assert(crsf_parse_frame(pack, sizeof(pack), &frame));
    assert(crsf_decode_battery(&frame, &battery));
    assert(battery.voltage_v == 16.8f && battery.current_a == 12.3f);
    assert(battery.capacity_mah == 74565 && battery.remaining_pct == 75 && battery.sensor_id == 0);

    assert(crsf_parse_frame(cell, sizeof(cell), &frame));
    assert(crsf_decode_battery(&frame, &battery));
    assert(battery.voltage_v == 4.2f && battery.current_a == -1.5f);
    assert(battery.capacity_mah == 11259375 && battery.remaining_pct == 100 && battery.sensor_id == 0);
}

static void test_decode_battery_spec_extensions(void)
{
    const uint8_t sensor[] = {0xC8, 11, 0x08, 0, 0x2A, 0xFF, 0xF1, 0xAB, 0xCD, 0xEF, 100, 0x7B, 0xBC};
    const uint8_t trailing[] = {0xC8, 12, 0x08, 0, 0x2A, 0xFF, 0xF1, 0xAB, 0xCD, 0xEF, 100, 0x7B, 0xAA, 0xD3};
    const uint8_t signed_voltage[] = {0xC8, 10, 0x08, 0xFF, 0xF5, 0, 0, 0, 0, 0, 0, 0x1C};
    crsf_parsed_frame_t frame;
    crsf_battery_t battery;

    assert(crsf_parse_frame(sensor, sizeof(sensor), &frame));
    assert(crsf_decode_battery(&frame, &battery));
    assert(battery.sensor_id == 0x7B);

    assert(crsf_parse_frame(trailing, sizeof(trailing), &frame));
    assert(crsf_decode_battery(&frame, &battery));
    assert(battery.sensor_id == 0x7B && battery.capacity_mah == 11259375);

    assert(crsf_parse_frame(signed_voltage, sizeof(signed_voltage), &frame));
    assert(crsf_decode_battery(&frame, &battery));
    assert(battery.voltage_v == -1.1f && battery.current_a == 0.0f);
    assert(battery.capacity_mah == 0 && battery.remaining_pct == 0 && battery.sensor_id == 0);
}

static void test_decode_battery_rejects_malformed(void)
{
    const uint8_t short_frame[] = {0xC8, 9, 0x08, 0, 0xA8, 0, 0x7B, 1, 0x23, 0x45, 0x0E};
    uint8_t payload[] = {0, 0xA8, 0, 0x7B, 1, 0x23, 0x45, 101};
    crsf_parsed_frame_t frame;
    crsf_battery_t battery = {12.0f, 4.0f, 20, 72, 3};

    assert(crsf_parse_frame(short_frame, sizeof(short_frame), &frame));
    assert(!crsf_decode_battery(&frame, &battery));

    frame.payload = payload;
    frame.payload_length = sizeof(payload);
    assert(!crsf_decode_battery(&frame, &battery));
    payload[7] = 100;
    frame.payload_length = CRSF_BROADCAST_PAYLOAD_SIZE_MAX + 1;
    assert(!crsf_decode_battery(&frame, &battery));
    frame.payload_length = sizeof(payload);
    frame.type = CRSF_FRAME_TYPE_ATTITUDE;
    assert(!crsf_decode_battery(&frame, &battery));
    frame.type = CRSF_FRAME_TYPE_BATTERY_SENSOR;
    frame.is_extended = true;
    assert(!crsf_decode_battery(&frame, &battery));
    frame.is_extended = false;
    frame.payload = NULL;
    assert(!crsf_decode_battery(&frame, &battery));
    frame.payload = payload;
    assert(!crsf_decode_battery(&frame, NULL));
    assert(!crsf_decode_battery(NULL, &battery));

    assert(battery.voltage_v == 12.0f && battery.current_a == 4.0f);
    assert(battery.capacity_mah == 20 && battery.remaining_pct == 72 && battery.sensor_id == 3);
}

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
    RUN_TEST(test_crc, passed);
    RUN_TEST(test_encode_rc_channels, passed);
    RUN_TEST(test_valid_frames, passed);
    RUN_TEST(test_corrupted_frames, passed);
    RUN_TEST(test_invalid_lengths, passed);
    RUN_TEST(test_parse_short_frame, passed);
    RUN_TEST(test_parse_extended_frame, passed);
    RUN_TEST(test_parse_short_header_exceptions, passed);
    RUN_TEST(test_parse_invalid_frames, passed);
    RUN_TEST(test_stream_fragmentation, passed);
    RUN_TEST(test_stream_consecutive_frames, passed);
    RUN_TEST(test_stream_corruption_and_resync, passed);
    RUN_TEST(test_stream_end_of_burst, passed);
    RUN_TEST(test_stream_buffer_boundaries, passed);
    RUN_TEST(test_stream_filter_and_arguments, passed);
    RUN_TEST(test_decode_attitude_reference, passed);
    RUN_TEST(test_decode_attitude_rejects_malformed, passed);
    RUN_TEST(test_decode_flight_mode_reference, passed);
    RUN_TEST(test_decode_flight_mode_rejects_malformed, passed);
    RUN_TEST(test_decode_telemetry_rejects_wrong_header, passed);
    RUN_TEST(test_decode_battery_betaflight_reference, passed);
    RUN_TEST(test_decode_battery_spec_extensions, passed);
    RUN_TEST(test_decode_battery_rejects_malformed, passed);
    RUN_TEST(test_supervision_startup_silence, passed);
    RUN_TEST(test_supervision_link_recovery, passed);
    RUN_TEST(test_supervision_independent_measurements, passed);
    RUN_TEST(test_supervision_ages_over_32_bit_range, passed);
    printf("\nTotal passed: %u\n", passed);
    return 0;
}

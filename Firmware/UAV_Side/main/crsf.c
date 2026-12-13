#include "crsf.h"

#include <string.h>

enum {
    CRSF_FRAME_PREFIX_SIZE = 2,   // Sync/address and length precede the type.
    CRSF_CRC8_DVB_S2_POLY = 0xD5, // CRC-8/DVB-S2 polynomial without its leading term.
    CRSF_SHORT_HEADER_SIZE = CRSF_FRAME_SIZE_MIN - 1, // Excludes the CRC.
    CRSF_EXTENDED_HEADER_SIZE = CRSF_SHORT_HEADER_SIZE + 2, // Destination and origin.
    CRSF_EXTENDED_TYPE_MIN = 0x28, // First type with an extended header by default.
    CRSF_BATTERY_PAYLOAD_SIZE = 8,  // Voltage, current, capacity, and remaining percentage.
    CRSF_ATTITUDE_PAYLOAD_SIZE = 6,  // Three signed 16-bit angles.
    CRSF_ATTITUDE_ANGLE_LIMIT = 31415, // Largest whole 100 microradian count within pi.
};

uint8_t crsf_crc8_dvb_s2(const uint8_t *data, size_t size)
{
    if (data == NULL) {
        return 0;
    }

    uint8_t crc = 0;
    for (size_t i = 0; i < size; ++i) {
        crc ^= data[i];
        for (unsigned int bit = 0; bit < 8; ++bit) {
            const bool high_bit = (crc & 0x80) != 0;
            crc = (uint8_t)(crc << 1);
            if (high_bit) {
                crc ^= CRSF_CRC8_DVB_S2_POLY;
            }
        }
    }

    return crc;
}

bool crsf_encode_rc_channels(const uint16_t channels[CRSF_RC_CHANNEL_COUNT],
                             uint8_t frame[CRSF_RC_FRAME_SIZE])
{
    if (channels == NULL || frame == NULL) {
        return false;
    }
    for (size_t i = 0; i < CRSF_RC_CHANNEL_COUNT; ++i) {
        if (channels[i] > CRSF_RC_CHANNEL_MAX) {
            return false;
        }
    }

    frame[0] = CRSF_SERIAL_SYNC_BYTE;
    frame[1] = CRSF_RC_FRAME_SIZE - CRSF_FRAME_PREFIX_SIZE;
    frame[2] = CRSF_FRAME_TYPE_RC_CHANNELS_PACKED;

    uint32_t pending = 0;
    unsigned int bits = 0;
    size_t position = CRSF_SHORT_HEADER_SIZE;
    for (size_t i = 0; i < CRSF_RC_CHANNEL_COUNT; ++i) {
        pending |= (uint32_t)channels[i] << bits;
        bits += CRSF_RC_CHANNEL_BITS;
        // Channels and bytes are emitted least-significant bits first.
        while (bits >= 8) {
            frame[position++] = (uint8_t)pending;
            pending >>= 8;
            bits -= 8;
        }
    }
    frame[position] = crsf_crc8_dvb_s2(frame + CRSF_FRAME_PREFIX_SIZE, 1 + CRSF_RC_PAYLOAD_SIZE);
    return true;
}

bool crsf_validate_frame(const uint8_t *frame, size_t size)
{
    if (frame == NULL || size < CRSF_FRAME_SIZE_MIN || size > CRSF_FRAME_SIZE_MAX) {
        return false;
    }

    const size_t declared_length = frame[1];
    if (declared_length != size - CRSF_FRAME_PREFIX_SIZE) {
        return false;
    }

    // CRC covers the type and all following bytes up to the final CRC byte.
    const uint8_t crc = crsf_crc8_dvb_s2(frame + CRSF_FRAME_PREFIX_SIZE, declared_length - 1);
    return crc == frame[size - 1];
}

/* The TBS specification defines short headers for these higher-numbered types. */
static bool crsf_has_extended_header(uint8_t type)
{
    switch (type) {
    case 0x34: // Logging.
    case 0x80: // ArduPilot passthrough.
    case 0x81: // mLRS to transmitter module.
    case 0x82: // mLRS to remote control.
    case 0xAA: // MAVLink envelope.
        return false;
    default:
        return type >= CRSF_EXTENDED_TYPE_MIN;
    }
}

bool crsf_parse_frame(const uint8_t *frame, size_t size, crsf_parsed_frame_t *out)
{
    if (out == NULL || !crsf_validate_frame(frame, size)) {
        return false;
    }

    crsf_parsed_frame_t parsed = {
        .sync_address = frame[0],
        .type = frame[CRSF_FRAME_PREFIX_SIZE],
    };
    size_t header_size = CRSF_SHORT_HEADER_SIZE;
    parsed.is_extended = crsf_has_extended_header(parsed.type);
    if (parsed.is_extended) {
        header_size = CRSF_EXTENDED_HEADER_SIZE;
        if (size <= header_size) { // Both routing bytes and the CRC must fit.
            return false;
        }
        parsed.destination = frame[CRSF_SHORT_HEADER_SIZE];
        parsed.origin = frame[CRSF_SHORT_HEADER_SIZE + 1];
    }

    parsed.payload_length = size - header_size - 1;
    if (parsed.payload_length != 0) {
        parsed.payload = frame + header_size;
    }
    *out = parsed;
    return true;
}

/* Convert the wire's two's-complement value using a wider signed type. */
static int32_t crsf_read_i16_be(const uint8_t *bytes)
{
    const uint32_t raw = ((uint32_t)bytes[0] << 8) | bytes[1];
    return raw < 0x8000 ? (int32_t)raw : (int32_t)raw - 0x10000;
}

bool crsf_decode_battery(const crsf_parsed_frame_t *frame, crsf_battery_t *out)
{
    if (frame == NULL || out == NULL || frame->type != CRSF_FRAME_TYPE_BATTERY_SENSOR || frame->is_extended ||
        frame->payload == NULL || frame->payload_length < CRSF_BATTERY_PAYLOAD_SIZE ||
        frame->payload_length > CRSF_BROADCAST_PAYLOAD_SIZE_MAX) {
        return false;
    }

    const uint8_t *payload = frame->payload;
    if (payload[7] > 100) {
        return false;
    }

    *out = (crsf_battery_t){
        .voltage_v = (float)crsf_read_i16_be(payload) / 10.0f,
        .current_a = (float)crsf_read_i16_be(payload + 2) / 10.0f,
        .capacity_mah = ((uint32_t)payload[4] << 16) | ((uint32_t)payload[5] << 8) | payload[6],
        .remaining_pct = payload[7],
        .sensor_id = frame->payload_length > CRSF_BATTERY_PAYLOAD_SIZE ? payload[8] : 0,
    };
    return true;
}

bool crsf_decode_attitude(const crsf_parsed_frame_t *frame, crsf_attitude_t *out)
{
    if (frame == NULL || out == NULL || frame->type != CRSF_FRAME_TYPE_ATTITUDE || frame->is_extended ||
        frame->payload == NULL || frame->payload_length < CRSF_ATTITUDE_PAYLOAD_SIZE ||
        frame->payload_length > CRSF_BROADCAST_PAYLOAD_SIZE_MAX) {
        return false;
    }

    const int32_t pitch = crsf_read_i16_be(frame->payload);
    const int32_t roll = crsf_read_i16_be(frame->payload + 2);
    const int32_t yaw = crsf_read_i16_be(frame->payload + 4);
    if (pitch < -CRSF_ATTITUDE_ANGLE_LIMIT || pitch > CRSF_ATTITUDE_ANGLE_LIMIT ||
        roll < -CRSF_ATTITUDE_ANGLE_LIMIT || roll > CRSF_ATTITUDE_ANGLE_LIMIT ||
        yaw < -CRSF_ATTITUDE_ANGLE_LIMIT || yaw > CRSF_ATTITUDE_ANGLE_LIMIT) {
        return false;
    }

    const float counts_per_radian = 10000.0f;
    *out = (crsf_attitude_t){
        .pitch_rad = (float)pitch / counts_per_radian,
        .roll_rad = (float)roll / counts_per_radian,
        .yaw_rad = (float)yaw / counts_per_radian,
    };
    return true;
}

bool crsf_decode_flight_mode(const crsf_parsed_frame_t *frame, crsf_flight_mode_t *out)
{
    if (frame == NULL || out == NULL || frame->type != CRSF_FRAME_TYPE_FLIGHT_MODE || frame->is_extended ||
        frame->payload == NULL || frame->payload_length == 0 || frame->payload_length > sizeof(out->text)) {
        return false;
    }

    const uint8_t *terminator = memchr(frame->payload, 0, frame->payload_length);
    if (terminator == NULL) {
        return false;
    }

    crsf_flight_mode_t mode = {.length = (size_t)(terminator - frame->payload)};
    memcpy(mode.text, frame->payload, mode.length + 1);
    *out = mode;
    return true;
}

void crsf_stream_init(crsf_stream_t *stream, crsf_stream_address_filter_t accept_address)
{
    if (stream != NULL) {
        *stream = (crsf_stream_t){.accept_address = accept_address};
    }
}

static size_t crsf_stream_drain(crsf_stream_t *stream, bool end_of_burst,
                                crsf_stream_frame_handler_t handler, void *context)
{
    size_t offset = 0;
    size_t delivered = 0;
    while (offset < stream->buffered) {
        const uint8_t *candidate = stream->buffer + offset;
        const bool accepted = stream->accept_address != NULL
            ? stream->accept_address(candidate[0]) : candidate[0] == CRSF_SERIAL_SYNC_BYTE;
        if (!accepted) {
            ++offset;
            continue;
        }

        const size_t available = stream->buffered - offset;
        size_t frame_size = 0;
        if (available >= CRSF_FRAME_PREFIX_SIZE) {
            frame_size = (size_t)candidate[1] + CRSF_FRAME_PREFIX_SIZE;
            if (frame_size < CRSF_FRAME_SIZE_MIN || frame_size > CRSF_FRAME_SIZE_MAX) {
                ++stream->errors.invalid_length;
                ++offset;
                continue;
            }
        }

        if (frame_size == 0 || available < frame_size) {
            if (!end_of_burst) {
                break;
            }
            ++stream->errors.truncated;
            ++offset;
            continue;
        }

        crsf_parsed_frame_t parsed;
        if (crsf_parse_frame(candidate, frame_size, &parsed)) {
            handler(&parsed, context);
            ++delivered;
            offset += frame_size;
        } else {
            if (crsf_validate_frame(candidate, frame_size)) {
                ++stream->errors.malformed_header;
            } else {
                ++stream->errors.invalid_crc;
            }
            // A damaged length may have included the start of the next frame.
            ++offset;
        }
    }

    if (offset != 0) {
        stream->buffered -= offset;
        memmove(stream->buffer, stream->buffer + offset, stream->buffered);
    }
    return delivered;
}

size_t crsf_stream_feed(crsf_stream_t *stream, const uint8_t *data, size_t size,
                        crsf_stream_frame_handler_t handler, void *context)
{
    if (stream == NULL || data == NULL || handler == NULL || stream->buffered >= sizeof(stream->buffer)) {
        return 0;
    }

    size_t delivered = 0;
    while (size != 0) {
        // A full buffer can always be drained because it fits the largest frame.
        const size_t space = sizeof(stream->buffer) - stream->buffered;
        const size_t copied = size < space ? size : space;
        memcpy(stream->buffer + stream->buffered, data, copied);
        stream->buffered += copied;
        delivered += crsf_stream_drain(stream, false, handler, context);
        data += copied;
        size -= copied;
    }
    return delivered;
}

size_t crsf_stream_end_burst(crsf_stream_t *stream, crsf_stream_frame_handler_t handler, void *context)
{
    if (stream == NULL || handler == NULL || stream->buffered > sizeof(stream->buffer)) {
        return 0;
    }
    return crsf_stream_drain(stream, true, handler, context);
}

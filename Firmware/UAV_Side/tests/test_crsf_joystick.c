#include "crsf_joystick.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

#ifdef NDEBUG
#error "Run CRSF joystick tests with assertions enabled."
#endif

enum { LOW = 172, CENTER = 992, HIGH = 1811 };

#define PACKET(axes, session, sequence) \
    "Report=7 | LT=1023 RT=1023 | " axes " | Buttons=A,LB,RB,LClick,RClick\nLink=" session ":" sequence "\n"

static bool accept(crsf_joystick_t *state, const char *packet, int64_t received_us, int64_t now_us)
{
    return crsf_joystick_accept(state, (const uint8_t *)packet, strlen(packet), received_us, now_us);
}

static uint16_t unpack_channel(const uint8_t *payload, size_t channel)
{
    uint16_t value = 0;
    for (size_t bit = 0; bit < 11; ++bit) {
        const size_t offset = channel * 11 + bit;
        const unsigned int payload_bit = ((unsigned int)payload[offset / 8] >> (offset % 8)) & 1u;
        value = (uint16_t)(value | (payload_bit << bit));
    }
    return value;
}

static void expect_frame(const crsf_joystick_t *state, int64_t now_us,
                         uint16_t roll, uint16_t pitch, uint16_t yaw)
{
    uint8_t frame[CRSF_RC_FRAME_SIZE];
    crsf_parsed_frame_t parsed;
    assert(crsf_joystick_encode(state, now_us, frame));
    assert(crsf_parse_frame(frame, sizeof(frame), &parsed));
    assert(parsed.type == CRSF_FRAME_TYPE_RC_CHANNELS_PACKED && parsed.payload_length == CRSF_RC_PAYLOAD_SIZE);
    assert(unpack_channel(parsed.payload, 0) == roll);
    assert(unpack_channel(parsed.payload, 1) == pitch);
    assert(unpack_channel(parsed.payload, 3) == yaw);
    assert(unpack_channel(parsed.payload, 2) == LOW);
    for (size_t channel = 4; channel < CRSF_RC_CHANNEL_COUNT; ++channel) {
        assert(unpack_channel(parsed.payload, channel) == LOW);
    }
}

static void test_neutral_and_dead_zone(void)
{
    crsf_joystick_t state = {0};
    assert(accept(&state, PACKET("L=(-1691,1000) R=(1600,-1900)", "00000001", "00000001"), 10, 10));
    expect_frame(&state, 10, CENTER, CENTER, CENTER);
    assert(accept(&state, PACKET("L=(-3000,3000) R=(3000,32767)", "00000001", "00000002"), 20, 20));
    expect_frame(&state, 20, CENTER, CENTER, CENTER);
    assert(accept(&state, PACKET("L=(3100,-3100) R=(-3100,-32768)", "00000001", "00000003"), 30, 30));
    expect_frame(&state, 30, CENTER + 3, CENTER - 3, CENTER - 3);
}

static void test_directions_and_bounds(void)
{
    crsf_joystick_t state = {0};
    // With buttons and triggers held in every fixture, throttle and AUX channels must still stay low.
    assert(accept(&state, PACKET("L=(-32768,0) R=(0,32767)", "00000001", "00000001"), 10, 10));
    expect_frame(&state, 10, LOW, CENTER, CENTER);
    assert(accept(&state, PACKET("L=(0,32767) R=(0,-32768)", "00000001", "00000002"), 20, 20));
    expect_frame(&state, 20, CENTER, HIGH, CENTER);
    assert(accept(&state, PACKET("L=(0,0) R=(-32768,32767)", "00000001", "00000003"), 30, 30));
    expect_frame(&state, 30, CENTER, CENTER, LOW);
    assert(accept(&state, PACKET("L=(32767,-32768) R=(32767,0)", "00000001", "00000004"), 40, 40));
    expect_frame(&state, 40, HIGH, LOW, HIGH);
}

static void test_loss_and_recovery(void)
{
    static const char active[] = PACKET("L=(32767,0) R=(0,0)", "00000001", "00000002");
    static const char old[] = PACKET("L=(0,32767) R=(0,0)", "00000001", "00000001");
    static const char next[] = PACKET("L=(0,32767) R=(0,0)", "00000001", "00000003");
    static const char restart[] = PACKET("L=(0,0) R=(32767,0)", "00000002", "00000001");
    crsf_joystick_t state = {0};
    uint8_t frame[CRSF_RC_FRAME_SIZE] = {0};

    assert(!crsf_joystick_encode(&state, 0, frame));
    assert(!accept(&state, active, 101, 100)); // Future timestamp.
    assert(accept(&state, active, 100, 120));
    assert(!accept(&state, active, 1000, 1000)); // Duplicate.
    assert(!accept(&state, old, 2000, 2000)); // Older sequence.
    assert(!accept(&state, next, 99, 2000)); // Reordered arrival.
    assert(!accept(&state, "invalid", 3000, 3000));
    expect_frame(&state, 100 + CRSF_JOYSTICK_TIMEOUT_US - 1, HIGH, CENTER, CENTER);
    assert(!crsf_joystick_encode(&state, 100 + CRSF_JOYSTICK_TIMEOUT_US, frame));
    assert(!accept(&state, next, 101, 101 + CRSF_JOYSTICK_TIMEOUT_US)); // Stale queued packet.
    assert(!crsf_joystick_encode(&state, 300000, frame));
    assert(accept(&state, next, 350000, 350100));
    expect_frame(&state, 350100, CENTER, HIGH, CENTER);
    assert(accept(&state, restart, 400000, 400000));
    expect_frame(&state, 400000, CENTER, CENTER, HIGH);
}

static void test_link_wrap(void)
{
    crsf_joystick_t state = {0};
    assert(accept(&state, PACKET("L=(0,0) R=(32767,0)", "89abcdef", "ffffffff"), 10, 10));
    assert(accept(&state, PACKET("L=(0,0) R=(-32768,0)", "89abcdef", "00000000"), 20, 20));
    expect_frame(&state, 20, CENTER, CENTER, LOW);
    assert(!accept(&state, PACKET("L=(0,0) R=(32767,0)", "89abcdef", "ffffffff"), 30, 30));
}

int main(void)
{
    test_neutral_and_dead_zone();
    puts("PASS measured neutral, dead-zone boundaries, and quantization");
    test_directions_and_bounds();
    puts("PASS independent AETR axes, endpoints, and fixed low throttle/AUX");
    test_loss_and_recovery();
    puts("PASS startup, packet rejection, link loss, and fresh-session recovery");
    test_link_wrap();
    puts("PASS link sequence wrap");
    return 0;
}

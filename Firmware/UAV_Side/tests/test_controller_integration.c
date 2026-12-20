#include "receiver_control.h"
#include "crsf_joystick.h"

#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#ifdef NDEBUG
#error "Run the controller integration tests with assertions enabled."
#endif

enum { LOW = CONTROLLER_CRSF_LOW, CENTER = CONTROLLER_CRSF_CENTER, HIGH = CONTROLLER_CRSF_HIGH };

typedef struct {
    receiver_control_t receiver;
    bool input_verified;
} controller_fixture_t;

// The host injects this evidence per accepted sample. The current wire format carries no such evidence.
typedef enum {
    INPUT_UNVERIFIED,
    INPUT_VERIFIED_BY_TEST,
} input_evidence_t;

static void revoke_input_evidence(controller_fixture_t *fixture)
{
    fixture->input_verified = false;
    fixture->receiver.throttle_state = (throttle_control_t){0};
}

static bool receive_candidate(controller_fixture_t *fixture, const uint8_t *payload, size_t length,
                              int64_t received_us, int64_t now_us, input_evidence_t evidence)
{
    if (!receiver_control_accept(&fixture->receiver, payload, length, received_us, now_us)) {
        return false;
    }

    if (evidence == INPUT_VERIFIED_BY_TEST) {
        fixture->input_verified = true;
    } else {
        revoke_input_evidence(fixture);
    }
    return true;
}

static size_t format_update(char payload[CONTROLLER_INPUT_MAX_PAYLOAD + 1], uint32_t session,
                            uint32_t sequence, unsigned int usb_report, const char *fields)
{
    const int length = snprintf(payload, CONTROLLER_INPUT_MAX_PAYLOAD + 1,
                                "Report=%u | LT=0 %s\nLink=%08" PRIx32 ":%08" PRIx32 "\n",
                                usb_report, fields, session, sequence);
    assert(length > 0 && length <= CONTROLLER_INPUT_MAX_PAYLOAD);
    return (size_t)length;
}

static bool send_verified_update(controller_fixture_t *fixture, int64_t at_us, uint32_t session,
                                 uint32_t sequence, unsigned int usb_report, const char *fields)
{
    char payload[CONTROLLER_INPUT_MAX_PAYLOAD + 1];
    const size_t length = format_update(payload, session, sequence, usb_report, fields);
    return receive_candidate(fixture, (const uint8_t *)payload, length, at_us, at_us, INPUT_VERIFIED_BY_TEST);
}

static bool submit_receiver_report(receiver_control_t *state, int64_t at_us, uint32_t session,
                                   uint32_t sequence, unsigned int usb_report, const char *fields)
{
    char payload[CONTROLLER_INPUT_MAX_PAYLOAD + 1];
    const size_t length = format_update(payload, session, sequence, usb_report, fields);
    return receiver_control_accept(state, (const uint8_t *)payload, length, at_us, at_us);
}

static void unpack_channels(const uint8_t frame[CRSF_RC_FRAME_SIZE], uint16_t channels[CRSF_RC_CHANNEL_COUNT])
{
    crsf_parsed_frame_t parsed;
    assert(crsf_parse_frame(frame, CRSF_RC_FRAME_SIZE, &parsed));
    assert(parsed.type == CRSF_FRAME_TYPE_RC_CHANNELS_PACKED && parsed.payload_length == CRSF_RC_PAYLOAD_SIZE);
    for (size_t channel = 0; channel < CRSF_RC_CHANNEL_COUNT; ++channel) {
        uint16_t value = 0;
        for (size_t bit = 0; bit < 11; ++bit) {
            const size_t offset = channel * 11 + bit;
            const unsigned int payload_bit = ((unsigned int)parsed.payload[offset / 8] >> (offset % 8)) & 1u;
            value = (uint16_t)(value | (payload_bit << bit));
        }
        channels[channel] = value;
    }
}

// Exercise the proposed input-evidence check with the main receiver encoder.
static bool encode_with_test_input_evidence(controller_fixture_t *fixture, int64_t now_us,
                                            receiver_output_t *output)
{
    if (fixture->input_verified && receiver_encode_main(&fixture->receiver, now_us, output)) {
        return true;
    }
    revoke_input_evidence(fixture);
    output->buzzer_on = false;
    return false;
}

static void check_frame(const receiver_output_t *output, uint16_t roll, uint16_t pitch,
                        uint16_t yaw, uint16_t throttle, bool aux1, bool buzzer)
{
    uint16_t channels[CRSF_RC_CHANNEL_COUNT];
    unpack_channels(output->frame, channels);
    assert(channels[0] == roll && channels[1] == pitch && channels[3] == yaw);
    assert(channels[2] == throttle && channels[4] == (aux1 ? HIGH : LOW));
    for (size_t channel = 5; channel < CRSF_RC_CHANNEL_COUNT; ++channel) {
        assert(channels[channel] == LOW);
    }
    assert(output->buzzer_on == buzzer);
}

static void expect_receiver_frame(receiver_control_t *state, int64_t at_us, uint16_t roll, uint16_t pitch,
                                  uint16_t yaw, uint16_t throttle, bool aux1, bool buzzer)
{
    receiver_output_t output;
    assert(receiver_encode_main(state, at_us, &output));
    check_frame(&output, roll, pitch, yaw, throttle, aux1, buzzer);
}

static void expect_frame(controller_fixture_t *fixture, int64_t at_us, uint16_t roll, uint16_t pitch,
                         uint16_t yaw, uint16_t throttle, bool arm, bool buzzer)
{
    receiver_output_t output;
    assert(encode_with_test_input_evidence(fixture, at_us, &output));
    check_frame(&output, roll, pitch, yaw, throttle, arm, buzzer);
}

static void expect_silence(controller_fixture_t *fixture, int64_t at_us)
{
    receiver_output_t output = {.buzzer_on = true};
    assert(!encode_with_test_input_evidence(fixture, at_us, &output));
    assert(!fixture->receiver.throttle_state.arm_requested);
    assert(!fixture->receiver.throttle_state.ready_to_arm);
    assert(!output.buzzer_on);
}

static void test_axis_and_throttle_independence(void)
{
    controller_fixture_t fixture = {0};
    expect_silence(&fixture, 0);
    assert(send_verified_update(&fixture, 10, 1, 1, 1, "RT=0 | L=(-1691,1000) R=(1600,-1900) | Buttons=none"));
    expect_frame(&fixture, 10, CENTER, CENTER, CENTER, LOW, false, false);
    assert(send_verified_update(&fixture, 20, 1, 2, 2, "RT=0 | L=(-3000,3000) R=(-3000,32767) | Buttons=none"));
    expect_frame(&fixture, 20, CENTER, CENTER, CENTER, LOW, false, false);
    assert(send_verified_update(&fixture, 30, 1, 3, 3, "RT=0 | L=(3100,0) R=(0,0) | Buttons=none"));
    expect_frame(&fixture, 30, CENTER + 3, CENTER, CENTER, LOW, false, false);
    assert(send_verified_update(&fixture, 40, 1, 4, 4, "RT=0 | L=(0,-32768) R=(0,0) | Buttons=A"));
    expect_frame(&fixture, 40, CENTER, LOW, CENTER, LOW, false, true);
    assert(send_verified_update(&fixture, 50, 1, 5, 5, "RT=0 | L=(0,0) R=(32767,0) | Buttons=LB"));
    expect_frame(&fixture, 50, CENTER, CENTER, HIGH, LOW, false, false);

    assert(send_verified_update(&fixture, 60, 1, 6, 6, "RT=0 | L=(-32768,32767) R=(32767,0) | Buttons=LB,RB"));
    expect_frame(&fixture, 60, LOW, HIGH, HIGH, LOW, true, false);
    assert(send_verified_update(&fixture, 100060, 1, 7, 7, "RT=512 | L=(-32768,32767) R=(32767,0) | Buttons=LB,RB,A"));
    expect_frame(&fixture, 100060, LOW, HIGH, HIGH, 992, true, true);
    assert(send_verified_update(&fixture, 110060, 1, 8, 8, "RT=512 | L=(32767,-32768) R=(-32768,0) | Buttons=LB,RB"));
    expect_frame(&fixture, 110060, HIGH, LOW, LOW, 992, true, false);
    assert(send_verified_update(&fixture, 120060, 2, 1, 9, "RT=1023 | L=(32767,-32768) R=(-32768,0) | Buttons=RB"));
    expect_frame(&fixture, 120060, HIGH, LOW, LOW, LOW, false, false);
}

#define CHORD_IDLE "RT=0 | L=(0,0) R=(0,0) | Buttons=LB,RB"
#define RELEASED "RT=0 | L=(0,0) R=(0,0) | Buttons=none"
#define CHORD_FULL "RT=1023 | L=(32767,0) R=(0,0) | Buttons=LB,RB"

static void test_arm_state_machine(void)
{
    controller_fixture_t fixture = {0};
    assert(send_verified_update(&fixture, 0, 1, 1, 1, CHORD_IDLE)); // Already held at startup.
    expect_frame(&fixture, 0, CENTER, CENTER, CENTER, LOW, false, false);
    assert(send_verified_update(&fixture, 1000, 2, 1, 2, RELEASED));
    assert(send_verified_update(&fixture, 2000, 2, 2, 3, CHORD_FULL)); // High RT consumes the attempt.
    expect_frame(&fixture, 2000, HIGH, CENTER, CENTER, LOW, false, false);
    assert(send_verified_update(&fixture, 3000, 2, 3, 4, CHORD_IDLE));
    expect_frame(&fixture, 3000, CENTER, CENTER, CENTER, LOW, false, false);

    assert(send_verified_update(&fixture, 4000, 3, 1, 5, RELEASED));
    assert(send_verified_update(&fixture, 5000, 3, 2, 6, CHORD_IDLE));
    expect_frame(&fixture, 5000, CENTER, CENTER, CENTER, LOW, true, false);
    assert(send_verified_update(&fixture, 104999, 3, 3, 7, CHORD_FULL)); // 1 us before dwell completion.
    expect_frame(&fixture, 104999, HIGH, CENTER, CENTER, LOW, false, false);
    assert(send_verified_update(&fixture, 110000, 3, 4, 8, CHORD_IDLE));
    expect_frame(&fixture, 110000, CENTER, CENTER, CENTER, LOW, false, false);
}

static void test_rejection_loss_and_recovery(void)
{
    static const char expired[] = "Report=7 | LT=0 " CHORD_FULL "\nLink=00000001:00000004\n";
    controller_fixture_t fixture = {0};
    assert(send_verified_update(&fixture, 10, 1, 1, 1, RELEASED));
    assert(send_verified_update(&fixture, 20, 1, 2, 2, CHORD_IDLE));
    assert(send_verified_update(&fixture, 100020, 1, 3, 3, CHORD_FULL));
    expect_frame(&fixture, 100020, HIGH, CENTER, CENTER, HIGH, true, false);

    assert(!send_verified_update(&fixture, 120000, 1, 4, 4, "RT=0 | L=(32768,0) R=(0,0) | Buttons=A"));
    assert(!send_verified_update(&fixture, 130000, 1, 3, 5, RELEASED));
    assert(!send_verified_update(&fixture, 140000, 1, 2, 6, RELEASED));
    expect_frame(&fixture, 350019, HIGH, CENTER, CENTER, HIGH, true, false);
    expect_silence(&fixture, 350020);
    assert(!receive_candidate(&fixture, (const uint8_t *)expired, sizeof(expired) - 1, 100021, 350021, INPUT_VERIFIED_BY_TEST));
    expect_silence(&fixture, 350021);

    assert(send_verified_update(&fixture, 360000, 1, 4, 8, CHORD_FULL)); // Fresh packet in the same session.
    expect_frame(&fixture, 360000, HIGH, CENTER, CENTER, LOW, false, false);
    assert(send_verified_update(&fixture, 370000, 2, 1, 9, CHORD_FULL)); // Restart with the chord held.
    expect_frame(&fixture, 370000, HIGH, CENTER, CENTER, LOW, false, false);
    assert(send_verified_update(&fixture, 380000, 3, 1, 10, RELEASED));
    assert(send_verified_update(&fixture, 390000, 3, 2, 11, CHORD_IDLE));
    assert(send_verified_update(&fixture, 490000, 3, 3, 12, CHORD_FULL));
    expect_frame(&fixture, 490000, HIGH, CENTER, CENTER, HIGH, true, false);

    // A changed session also clears the request while the previous sample is still fresh.
    assert(send_verified_update(&fixture, 500000, 4, 1, 13, CHORD_FULL));
    expect_frame(&fixture, 500000, HIGH, CENTER, CENTER, LOW, false, false);
}

static void test_cached_usb_input_limitation(void)
{
    controller_fixture_t fixture = {0};
    assert(send_verified_update(&fixture, 0, 1, 1, 40, RELEASED));
    assert(send_verified_update(&fixture, 50000, 1, 2, 41, CHORD_IDLE));
    assert(send_verified_update(&fixture, 150000, 1, 3, 42, CHORD_FULL ",A"));
    expect_frame(&fixture, 150000, HIGH, CENTER, CENTER, HIGH, true, true);
    receiver_control_t main_receiver = fixture.receiver;

    // Model GET_STATUS-only updates from a possibly frozen USB input path.
    // Stationary controls can produce the same trace, so the test supplies no freshness evidence.
    for (uint32_t sequence = 4; sequence <= 23; ++sequence) {
        const int64_t at_us = (int64_t)sequence * 50000;
        char payload[CONTROLLER_INPUT_MAX_PAYLOAD + 1];
        const size_t length = format_update(payload, 1, sequence, 42, CHORD_FULL ",A");
        assert(receiver_control_accept(&main_receiver, (const uint8_t *)payload, length, at_us, at_us));
        expect_receiver_frame(&main_receiver, at_us, HIGH, CENTER, CENTER, HIGH, true, true);

        assert(receive_candidate(&fixture, (const uint8_t *)payload, length, at_us, at_us, INPUT_UNVERIFIED));
        assert(controller_link_current(&fixture.receiver.link, at_us) != NULL);
        expect_silence(&fixture, at_us);
    }

    // An unverified release cannot prepare the next press.
    static const char unverified_release[] = "Report=42 | LT=0 " RELEASED "\nLink=00000001:00000018\n";
    assert(receive_candidate(&fixture, (const uint8_t *)unverified_release, sizeof(unverified_release) - 1,
                             1200000, 1200000, INPUT_UNVERIFIED));
    expect_silence(&fixture, 1200000);

    assert(send_verified_update(&fixture, 1250000, 1, 25, 43, CHORD_IDLE));
    expect_frame(&fixture, 1250000, CENTER, CENTER, CENTER, LOW, false, false);
    assert(send_verified_update(&fixture, 1300000, 2, 1, 44, RELEASED));
    assert(send_verified_update(&fixture, 1350000, 2, 2, 45, CHORD_IDLE));
    expect_frame(&fixture, 1350000, CENTER, CENTER, CENTER, LOW, true, false);
    assert(send_verified_update(&fixture, 1450000, 2, 3, 46, CHORD_FULL));
    expect_frame(&fixture, 1450000, HIGH, CENTER, CENTER, HIGH, true, false);
}

static void test_freshness_revocation_and_disarm(void)
{
    controller_fixture_t fixture = {0};
    assert(send_verified_update(&fixture, 0, 1, 1, 1, RELEASED));
    assert(send_verified_update(&fixture, 10000, 1, 2, 2, CHORD_IDLE));
    assert(send_verified_update(&fixture, 110000, 1, 3, 3, "RT=1023 | L=(0,0) R=(0,0) | Buttons=A,LB,RB"));
    expect_frame(&fixture, 110000, CENTER, CENTER, CENTER, HIGH, true, true);

    // Loss of evidence can occur between packets while the radio timestamp is still fresh.
    revoke_input_evidence(&fixture);
    assert(controller_link_current(&fixture.receiver.link, 111000) != NULL);
    assert(!send_verified_update(&fixture, 111000, 1, 3, 3, CHORD_FULL));
    expect_silence(&fixture, 111000);

    assert(send_verified_update(&fixture, 112000, 1, 4, 4, CHORD_FULL));
    expect_frame(&fixture, 112000, HIGH, CENTER, CENTER, LOW, false, false);
    assert(send_verified_update(&fixture, 120000, 2, 1, 5, RELEASED));
    assert(send_verified_update(&fixture, 130000, 2, 2, 6, CHORD_IDLE));
    assert(send_verified_update(&fixture, 230000, 2, 3, 7, CHORD_FULL));
    expect_frame(&fixture, 230000, HIGH, CENTER, CENTER, HIGH, true, false);

    // A verified chord release suppresses throttle immediately even if RT stays pressed.
    assert(send_verified_update(&fixture, 240000, 3, 1, 8, "RT=1023 | L=(32767,0) R=(0,0) | Buttons=A,LB"));
    expect_frame(&fixture, 240000, HIGH, CENTER, CENTER, LOW, false, true);
    assert(send_verified_update(&fixture, 250000, 3, 2, 9, "RT=1023 | L=(32767,0) R=(0,0) | Buttons=RB"));
    expect_frame(&fixture, 250000, HIGH, CENTER, CENTER, LOW, false, false);
}

static void test_link_admission(void)
{
    controller_link_t link = {0};
    controller_input_t input = {.link_session = 1, .link_sequence = UINT32_MAX, .usb_report_sequence = UINT8_MAX};
    assert(controller_link_current(&link, 0) == NULL);
    assert(controller_link_accept(&link, &input, -1, 0) == CONTROLLER_LINK_REJECTED);
    assert(controller_link_accept(&link, &input, 2, 1) == CONTROLLER_LINK_REJECTED);
    assert(controller_link_accept(&link, &input, 0, CONTROLLER_LINK_TIMEOUT_US) == CONTROLLER_LINK_REJECTED);

    assert(controller_link_accept(&link, &input, 10, 10) == CONTROLLER_LINK_DISCONTINUITY);
    input.link_sequence = 0;
    assert(controller_link_accept(&link, &input, 20, 20) == CONTROLLER_LINK_CONTINUOUS);
    input.usb_report_sequence = 0;
    assert(controller_link_accept(&link, &input, 21, 21) == CONTROLLER_LINK_REJECTED); // Duplicate Link.
    input.link_sequence = UINT32_C(0x80000000);
    assert(controller_link_accept(&link, &input, 22, 22) == CONTROLLER_LINK_REJECTED); // Ambiguous half-range.
    const controller_link_sample_t *accepted = controller_link_current(&link, 20 + CONTROLLER_LINK_TIMEOUT_US - 1);
    assert(accepted != NULL && accepted->received_us == 20 && accepted->input.usb_report_sequence == UINT8_MAX);
    assert(controller_link_current(&link, 20 + CONTROLLER_LINK_TIMEOUT_US) == NULL);
    input.link_sequence = 0;
    assert(controller_link_accept(&link, &input, 300000, 300000) == CONTROLLER_LINK_REJECTED);
    input.link_sequence = 1;
    assert(controller_link_accept(&link, &input, 300001, 300001) == CONTROLLER_LINK_DISCONTINUITY);

    input.link_session = 2;
    input.link_sequence = 0;
    assert(controller_link_accept(&link, &input, 300000, 300002) == CONTROLLER_LINK_REJECTED);
    assert(controller_link_accept(&link, &input, 300002, 300002) == CONTROLLER_LINK_DISCONTINUITY);
    accepted = controller_link_current(&link, 300002);
    assert(accepted != NULL && accepted->input.link_session == 2 && accepted->input.usb_report_sequence == 0);
}

static void test_backlog_clears_arm_on_expiry(void)
{
    static const char queued[] = "Report=4 | LT=0 " CHORD_FULL "\nLink=00000001:00000004\n";
    controller_fixture_t fixture = {0};
    assert(send_verified_update(&fixture, 10, 1, 1, 1, RELEASED));
    assert(send_verified_update(&fixture, 20, 1, 2, 2, CHORD_IDLE));
    assert(send_verified_update(&fixture, 100020, 1, 3, 3, CHORD_FULL));
    expect_frame(&fixture, 100020, HIGH, CENTER, CENTER, HIGH, true, false);

    // The queued packet is fresh, but processing it occurs after the previous state expired.
    const int64_t expired_at = 100020 + CONTROLLER_LINK_TIMEOUT_US;
    assert(receive_candidate(&fixture, (const uint8_t *)queued, sizeof(queued) - 1, 150020, expired_at, INPUT_VERIFIED_BY_TEST));
    expect_frame(&fixture, expired_at, HIGH, CENTER, CENTER, LOW, false, false);
}

static void test_axis_mapper_parity(void)
{
    uint16_t channels[CRSF_RC_CHANNEL_COUNT];
    for (size_t i = 0; i < CRSF_RC_CHANNEL_COUNT; ++i) {
        channels[i] = LOW;
    }

    // Ensure composition never overwrites throttle or AUX.
    controller_input_t neutral = {0};
    channels[CONTROLLER_AETR_THROTTLE] = HIGH;
    channels[CONTROLLER_AUX1] = HIGH;
    channels[CRSF_RC_CHANNEL_COUNT - 1] = CENTER;
    assert(controller_axes_apply(&neutral, channels));
    assert(channels[CONTROLLER_AETR_THROTTLE] == HIGH && channels[CONTROLLER_AUX1] == HIGH);
    assert(channels[CRSF_RC_CHANNEL_COUNT - 1] == CENTER);
    channels[CONTROLLER_AETR_THROTTLE] = LOW;
    channels[CONTROLLER_AUX1] = LOW;
    channels[CRSF_RC_CHANNEL_COUNT - 1] = LOW;

    for (int32_t raw = INT16_MIN; raw <= INT16_MAX; ++raw) {
        const crsf_joystick_t reference = {
            .latest = {.lx = (int16_t)raw, .ly = (int16_t)(-1 - raw), .rx = (int16_t)raw},
            .received_us = 0,
            .have_input = true,
        };
        uint8_t expected[CRSF_RC_FRAME_SIZE], actual[CRSF_RC_FRAME_SIZE];
        assert(crsf_joystick_encode(&reference, 0, expected));
        assert(controller_axes_apply(&reference.latest, channels));
        assert(crsf_encode_rc_channels(channels, actual));
        assert(memcmp(expected, actual, sizeof(actual)) == 0);
    }
}

static void test_receiver_channel_mapping_and_link_recovery(void)
{
    receiver_control_t state = {0};
    receiver_output_t output = {.buzzer_on = true};
    assert(!receiver_encode_main(&state, 0, &output));
    assert(!output.buzzer_on);
    assert(submit_receiver_report(&state, 10, 1, 1, 1, "RT=0 | L=(-3000,3000) R=(0,32767) | Buttons=none"));
    expect_receiver_frame(&state, 10, CENTER, CENTER, CENTER, LOW, false, false);

    assert(submit_receiver_report(&state, 20, 1, 2, 2, "RT=512 | L=(32767,-32768) R=(32767,0) | Buttons=A,LB,RB"));
    expect_receiver_frame(&state, 20, HIGH, LOW, HIGH, LOW, false, true); // High RT denies the request.
    assert(submit_receiver_report(&state, 30, 2, 1, 3, RELEASED));
    assert(submit_receiver_report(&state, 40, 2, 2, 4, CHORD_IDLE));
    expect_receiver_frame(&state, 40, CENTER, CENTER, CENTER, LOW, true, false);
    assert(submit_receiver_report(&state, 100040, 2, 3, 5, "RT=1023 | L=(-32768,32767) R=(-32768,0) | Buttons=A,LB,RB"));
    expect_receiver_frame(&state, 100040, LOW, HIGH, LOW, HIGH, true, true);

    assert(!submit_receiver_report(&state, 200040, 2, 3, 6, RELEASED)); // Duplicate cannot refresh or clear the request.
    expect_receiver_frame(&state, 350039, LOW, HIGH, LOW, HIGH, true, true);
    output.buzzer_on = true;
    assert(!receiver_encode_main(&state, 350040, &output));
    assert(!output.buzzer_on);
    assert(submit_receiver_report(&state, 400000, 3, 1, 7, CHORD_FULL));
    expect_receiver_frame(&state, 400000, HIGH, CENTER, CENTER, LOW, false, false);
}

static void test_qualification_receiver(void)
{
    receiver_control_t state = {0};
    receiver_output_t output = {.buzzer_on = true};
    assert(!receiver_encode_qualification(&state, 0, &output));
    assert(!output.buzzer_on && !output.arm_requested && output.supervised_rt == 0);

    assert(submit_receiver_report(&state, 10, 1, 1, 255, RELEASED));
    assert(state.link.latest.report_observation == CONTROLLER_REPORT_BASELINE);
    assert(state.link.latest.report_first_seen_us == 10);
    assert(submit_receiver_report(&state, 20, 1, 2, 0, CHORD_IDLE)); // GIP byte wrapped.
    assert(state.link.latest.report_observation == CONTROLLER_REPORT_CHANGED);
    assert(state.link.latest.report_first_seen_us == 20);
    assert(submit_receiver_report(&state, 100020, 1, 3, 1, "RT=1023 | L=(32767,-32768) R=(32767,0) | Buttons=A,LB,RB"));
    assert(submit_receiver_report(&state, 150020, 1, 4, 1, "RT=1023 | L=(32767,-32768) R=(32767,0) | Buttons=A,LB,RB"));
    assert(state.link.latest.report_observation == CONTROLLER_REPORT_REPEATED);
    assert(state.link.latest.report_first_seen_us == 100020);
    assert(!submit_receiver_report(&state, 200020, 1, 4, 2, RELEASED)); // Duplicate radio update.
    assert(state.link.latest.report_first_seen_us == 100020);

    assert(receiver_encode_qualification(&state, 400019, &output));
    assert(output.arm_requested && output.supervised_rt == 1023 && output.buzzer_on);
    uint16_t channels[CRSF_RC_CHANNEL_COUNT];
    unpack_channels(output.frame, channels);
    assert(channels[0] == HIGH && channels[1] == LOW && channels[3] == HIGH);
    assert(channels[2] == LOW); // Throttle stays low.
    for (size_t channel = 4; channel < CRSF_RC_CHANNEL_COUNT; ++channel) {
        assert(channels[channel] == LOW); // AUX1 and all former diagnostic channels.
    }

    assert(!receiver_encode_qualification(&state, 400020, &output));
    assert(!output.buzzer_on && !output.arm_requested && output.supervised_rt == 0);
    assert(submit_receiver_report(&state, 410000, 2, 1, 1, CHORD_FULL));
    assert(state.link.latest.report_observation == CONTROLLER_REPORT_BASELINE);
    assert(state.link.latest.report_first_seen_us == 410000);
    assert(receiver_encode_qualification(&state, 410000, &output));
    assert(!output.arm_requested && output.supervised_rt == 0);
}

int main(void)
{
    test_axis_and_throttle_independence();
    puts("PASS independent and simultaneous axes, neutral/dead zone, throttle and buzzer mapping");
    test_arm_state_machine();
    puts("PASS held chord, high-RT rejection, and idle dwell");
    test_rejection_loss_and_recovery();
    puts("PASS malformed/duplicate rejection, expiry, and recovery without rearming");
    test_cached_usb_input_limitation();
    puts("PASS main receiver accepts cached USB input and the test freshness gate suppresses it");
    test_freshness_revocation_and_disarm();
    puts("PASS input evidence revocation, release-to-disarm, buzzer off on loss, and held-chord recovery");
    test_link_admission();
    puts("PASS shared admission, radio sequence wrap, and expiry boundaries");
    test_backlog_clears_arm_on_expiry();
    puts("PASS expiry clears arm before accepting a queued update");
    test_axis_mapper_parity();
    puts("PASS all 65536 stick counts match the host joystick reference");
    test_receiver_channel_mapping_and_link_recovery();
    puts("PASS receiver channel mapping, buzzer output, and link expiry and recovery");
    test_qualification_receiver();
    puts("PASS qualification report observations, simulated outputs isolated from CRSF, and recovery");
    return 0;
}

#include "crsf.h"
#include "uart_interface.h"

#include <stdio.h>
#include <string.h>

enum {
    LOOPBACK_TIMEOUT_MS = 100,
    CRSF_PREFIX_SIZE = 2, // The sync/address and length bytes precede the counted bytes.
};

// Fixed diagnostic vectors with independently calculated CRCs.
static const uint8_t heartbeat[] = {0xC8, 0x04, 0x0B, 0x00, 0xC8, 0xED};
static const uint8_t device_info[] = {
    0xC8, 0x15, 0x29, 0xEA, 0xEC,       // Sync, length, type, destination, origin.
    0x4C, 0x42, 0x00,                   // Device name "LB".
    0x12, 0x34, 0x56, 0x78,             // Serial number.
    0x00, 0x00, 0x00, 0x01,             // Hardware ID.
    0x00, 0x00, 0x00, 0x02,             // Firmware ID.
    0x00, 0x01, 0x2B,                   // Parameter count, version, CRC.
};

typedef bool (*frame_check_t)(const uint8_t *frame, size_t size);

static bool check_frame(const uint8_t *frame, size_t size, const crsf_parsed_frame_t *expected)
{
    if (!crsf_validate_frame(frame, size)) {
        puts("  Received frame failed length or CRC validation");
        return false;
    }

    crsf_parsed_frame_t parsed;
    if (!crsf_parse_frame(frame, size, &parsed) ||
        parsed.sync_address != expected->sync_address || parsed.type != expected->type ||
        parsed.is_extended != expected->is_extended ||
        (parsed.is_extended && (parsed.destination != expected->destination || parsed.origin != expected->origin)) ||
        parsed.payload_length != expected->payload_length || parsed.payload == NULL ||
        memcmp(parsed.payload, expected->payload, expected->payload_length) != 0) {
        puts("  Received frame metadata or payload differed from the fixture");
        return false;
    }
    return true;
}

static bool check_heartbeat(const uint8_t *frame, size_t size)
{
    const crsf_parsed_frame_t expected = {
        .sync_address = 0xC8,
        .type = 0x0B,
        .payload = heartbeat + 3,
        .payload_length = 2,
    };
    return check_frame(frame, size, &expected);
}

static bool check_device_info(const uint8_t *frame, size_t size)
{
    const crsf_parsed_frame_t expected = {
        .sync_address = 0xC8,
        .type = 0x29,
        .is_extended = true,
        .destination = 0xEA,
        .origin = 0xEC,
        .payload = device_info + 5,
        .payload_length = 17,
    };
    return check_frame(frame, size, &expected);
}

static bool check_rejected(const uint8_t *frame, size_t size)
{
    crsf_parsed_frame_t parsed;
    const bool valid = crsf_validate_frame(frame, size);
    const bool parsed_ok = crsf_parse_frame(frame, size, &parsed);
    if (valid || parsed_ok) {
        puts("  Invalid frame was accepted");
        return false;
    }
    return true;
}

static bool check_consecutive(const uint8_t *frames, size_t size)
{
    if (size < 2 * CRSF_FRAME_SIZE_MIN) {
        return false;
    }
    // Locate the second frame using the received length byte, not the fixture size.
    const size_t first_size = (size_t)frames[1] + CRSF_PREFIX_SIZE;
    if (first_size < CRSF_FRAME_SIZE_MIN || first_size > size - CRSF_FRAME_SIZE_MIN) {
        puts("  First frame's declared length leaves no complete second frame");
        return false;
    }
    return check_heartbeat(frames, first_size) && check_device_info(frames + first_size, size - first_size);
}

static bool run_case(uart_port_t port, const char *name, const uint8_t *tx, size_t size, frame_check_t check)
{
    uint8_t rx[2 * CRSF_FRAME_SIZE_MAX + 1];
    if (size >= sizeof(rx)) {
        printf("%s: FAIL (fixture too large)\n", name);
        return false;
    }

    const int written = uart_interface_write(port, tx, size);
    // Ask for one extra byte so the finite read detects surplus data and captures truncated input.
    const int received = uart_interface_read(port, rx, size + 1, pdMS_TO_TICKS(LOOPBACK_TIMEOUT_MS));
    if (written != (int)size || received != written) {
        printf("%s: FAIL (expected %zu bytes, TX %d, RX %d)\n", name, size, written, received);
        return false;
    }
    if (memcmp(tx, rx, size) != 0) {
        printf("%s: FAIL (wire bytes differ)\n", name);
        return false;
    }

    const bool passed = check(rx, (size_t)received);
    printf("%s: %s (TX %d, RX %d)\n", name, passed ? "PASS" : "FAIL", written, received);
    return passed;
}

void app_main(void)
{
    const uart_interface_config_t config = {
        .port = UART_NUM_1,
        .tx_gpio = 17,
        .rx_gpio = 16,
        .baud_rate = 420000,
    };
    printf("CRSF loopback on UART1: GPIO%d TX -> GPIO%d RX, %d baud\n",
           config.tx_gpio, config.rx_gpio, config.baud_rate);
    esp_err_t err = uart_interface_init(&config);
    if (err != ESP_OK) {
        printf("CRSF loopback: FAIL (initialization: %s)\n", esp_err_to_name(err));
        return;
    }

    uint8_t bad_crc[sizeof(heartbeat)];
    memcpy(bad_crc, heartbeat, sizeof(bad_crc));
    bad_crc[3] ^= 0x01; // Change a payload byte while preserving the original CRC.

    uint8_t bad_length[sizeof(heartbeat)];
    memcpy(bad_length, heartbeat, sizeof(bad_length));
    --bad_length[1]; // Keep every byte on the wire and make the declaration too short.

    uint8_t consecutive[sizeof(heartbeat) + sizeof(device_info)];
    memcpy(consecutive, heartbeat, sizeof(heartbeat));
    memcpy(consecutive + sizeof(heartbeat), device_info, sizeof(device_info));

    const struct {
        const char *name;
        const uint8_t *bytes;
        size_t size;
        frame_check_t check;
    } cases[] = {
        {"Broadcast heartbeat", heartbeat, sizeof(heartbeat), check_heartbeat},
        {"Extended device info", device_info, sizeof(device_info), check_device_info},
        {"Corrupted payload rejected", bad_crc, sizeof(bad_crc), check_rejected},
        {"Incorrect declared length rejected", bad_length, sizeof(bad_length), check_rejected},
        {"Truncated frame rejected", heartbeat, sizeof(heartbeat) - 1, check_rejected},
        {"Consecutive frames", consecutive, sizeof(consecutive), check_consecutive},
    };

    const size_t total = sizeof(cases) / sizeof(cases[0]);
    size_t passed = 0;
    for (size_t i = 0; i < total; ++i) {
        if (run_case(config.port, cases[i].name, cases[i].bytes, cases[i].size, cases[i].check)) {
            ++passed;
        }
    }

    err = uart_interface_deinit(config.port);
    if (err != ESP_OK) {
        printf("UART deinitialization failed: %s\n", esp_err_to_name(err));
    }
    printf("CRSF loopback: %s (%zu/%zu cases passed)\n",
           passed == total && err == ESP_OK ? "PASS" : "FAIL", passed, total);
}

#ifndef RECEIVER_RUNTIME_H
#define RECEIVER_RUNTIME_H

#include "receiver_control.h"

#include "driver/uart.h"

#define RECEIVER_CRSF_UART_PORT UART_NUM_1

enum {
    RECEIVER_WIFI_CHANNEL = 1,
    RECEIVER_CRSF_BAUD_RATE = 420000,
    RECEIVER_CRSF_TX_GPIO = 17,
    RECEIVER_CRSF_RX_GPIO = 16,
    RECEIVER_CRSF_PERIOD_MS = 20,
    RECEIVER_BUZZER_GPIO = 47,
    RECEIVER_BUZZER_FREQUENCY_HZ = 1000,
};

typedef bool (*receiver_encoder_t)(receiver_control_t *state, int64_t now_us, receiver_output_t *output);
typedef void (*receiver_startup_t)(const uint8_t mac[6]);
// frame_ready indicates successful encoding. sample is present only if that cycle also accepted an update.
typedef void (*receiver_report_t)(int64_t now_us, bool frame_ready, const controller_link_sample_t *sample,
                                  const receiver_output_t *output);

void receiver_run(const uint8_t expected_sender_mac[6], receiver_encoder_t encode,
                  receiver_startup_t print_startup, receiver_report_t report);

#endif

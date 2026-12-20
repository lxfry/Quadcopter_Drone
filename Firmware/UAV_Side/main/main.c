#include "receiver_runtime.h"

#include <stdint.h>
#include <stdio.h>

#include "esp_mac.h"
#include "sdkconfig.h"

static const uint8_t transmitter_mac[6] = {0xE8, 0xF6, 0x0A, 0xA8, 0x9C, 0xF8};

static void print_startup(const uint8_t mac[6])
{
    puts("\nUAV Receiver Firmware");
    puts("Hardware: " CONFIG_IDF_TARGET);
    printf("Wireless: ESP-NOW, Wi-Fi channel %d\n", RECEIVER_WIFI_CHANNEL);
    printf("  Receiver station MAC: " MACSTR "\n", MAC2STR(mac));
    printf("  Transmitter MAC:      " MACSTR "\n", MAC2STR(transmitter_mac));
    printf("Flight controller: CRSF on UART%d, %d baud, 8N1, non-inverted, no flow control\n",
           (int)RECEIVER_CRSF_UART_PORT, RECEIVER_CRSF_BAUD_RATE);
    printf("  TX GPIO%d, RX GPIO%d | Output: %d Hz nominal | Radio timeout: %d ms\n",
           RECEIVER_CRSF_TX_GPIO, RECEIVER_CRSF_RX_GPIO, 1000 / RECEIVER_CRSF_PERIOD_MS,
           CONTROLLER_LINK_TIMEOUT_US / 1000);
    puts("Controller (AETR): LX = Roll, LY = Pitch, RX = Yaw, supervised RT = Throttle");
    puts("  LB+RB = AUX1 request, A = buzzer");
    printf("Buzzer: GPIO%d, %d Hz PWM\n", RECEIVER_BUZZER_GPIO, RECEIVER_BUZZER_FREQUENCY_HZ);
    puts("Validation: Isolated bench only. Disconnect propulsion power and keep AUX1 unassigned in Betaflight.");
    puts("  USB input freshness and flight qualification are unverified.");
    puts("Receiver initialized. Waiting for controller data.");
}

void app_main(void)
{
    receiver_run(transmitter_mac, receiver_encode_main, print_startup, NULL);
}

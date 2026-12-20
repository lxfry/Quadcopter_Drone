#include "receiver_runtime.h"

#include <stdint.h>
#include <stdio.h>

#include "esp_mac.h"
#include "sdkconfig.h"

#if CONFIG_IDF_TARGET_ESP32S3
#define APP_HARDWARE_NAME "ESP32-S3"
#else
#define APP_HARDWARE_NAME CONFIG_IDF_TARGET
#endif

static const uint8_t transmitter_mac[6] = {0xE8, 0xF6, 0x0A, 0xA8, 0x9C, 0xF8};

static void print_startup(const uint8_t mac[6])
{
    puts("\nUAV Receiver Firmware\n");
    puts("Hardware: " APP_HARDWARE_NAME);
    printf("\nWireless:\n"
           "  Protocol: ESP-NOW, Wi-Fi channel %d\n"
           "  Receiver MAC:    " MACSTR "\n"
           "  Transmitter MAC: " MACSTR "\n",
           RECEIVER_WIFI_CHANNEL, MAC2STR(mac), MAC2STR(transmitter_mac));
    printf("\nFlight controller:\n"
           "  CRSF on UART%d, %d baud, 8N1, non-inverted, no flow control\n"
           "  TX GPIO%d, RX GPIO%d\n",
           (int)RECEIVER_CRSF_UART_PORT, RECEIVER_CRSF_BAUD_RATE,
           RECEIVER_CRSF_TX_GPIO, RECEIVER_CRSF_RX_GPIO);
    printf("\nTiming:\n"
           "  Nominal output rate: %d Hz\n"
           "  Radio timeout: %d ms\n",
           1000 / RECEIVER_CRSF_PERIOD_MS,
           CONTROLLER_LINK_TIMEOUT_US / 1000);
    puts("\nValidation:\n"
         "  Hardware validation is limited to electrically isolated testing.\n"
         "  USB input freshness and flight qualification are unverified.\n"
         "  Disconnect propulsion power and keep AUX1 unassigned in Betaflight.");
    puts("\nReceiver initialized. Waiting for controller data.");
}

void app_main(void)
{
    receiver_run(transmitter_mac, receiver_encode_main, print_startup, NULL);
}

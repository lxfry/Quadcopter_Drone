#include "controller_message.h"
#include "espnow_tx.h"
#include "xbox_report.h"
#include "xbox_usb.h"

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "sdkconfig.h"

#define XBOX_TX_LOG_REPORTS 0

#if CONFIG_IDF_TARGET_ESP32S3
#define APP_HARDWARE_NAME "ESP32-S3"
#else
#define APP_HARDWARE_NAME CONFIG_IDF_TARGET
#endif

enum {
    CONTROLLER_MESSAGE_BUFFER_SIZE_BYTES = 250
};

static const char *TAG = "APP";

static void log_startup_banner(const uint8_t mac[ESPNOW_TX_MAC_SIZE_BYTES])
{
    const xbox_usb_config_t usb = xbox_usb_get_config();
    const espnow_tx_config_t wireless = espnow_tx_get_config();

    ESP_LOGI(
        TAG,
        "Xbox Controller Transmitter Firmware\n"
        "\n"
        "Hardware: %s\n"
        "\n"
        "USB Host:\n"
        "  Supported controller: %s\n"
        "  Vendor ID:  0x%04X\n"
        "  Product ID: 0x%04X\n"
        "\n"
        "Wireless:\n"
        "  Protocol: ESP-NOW\n"
        "  Frequency band: %s\n"
        "  Wi-Fi channel: %u\n"
        "  Transmitter MAC: " MACSTR "\n"
        "  Receiver MAC:    " MACSTR "\n"
        "\n"
        "Timing:\n"
        "  Nominal update rate: %u Hz\n"
        "  USB supervision deadline: %u ms\n",
        APP_HARDWARE_NAME,
        usb.controller_name,
        (unsigned)usb.vendor_id,
        (unsigned)usb.product_id,
        wireless.frequency_band,
        (unsigned)wireless.channel,
        MAC2STR(mac),
        MAC2STR(wireless.receiver_mac),
        usb.nominal_update_rate_hz,
        usb.supervision_deadline_ms
    );
}

static void send_report(const xbox_report_t *report, uint32_t session, uint32_t sequence)
{
    char message[CONTROLLER_MESSAGE_BUFFER_SIZE_BYTES];
    const int length = controller_message_format(message, sizeof(message), report, session, sequence);
    if (length == CONTROLLER_MESSAGE_REPORT_ERROR) {
        ESP_LOGW(TAG, "Controller message formatting failed");
    }
    if (length < 0) {
        return;
    }

    esp_err_t err = espnow_tx_send((const uint8_t *)message, (size_t)length);

    if (err != ESP_OK) {
        ESP_LOGW(TAG, "ESP-NOW submission failed: %s", esp_err_to_name(err));
    } else if (XBOX_TX_LOG_REPORTS) {
        ESP_LOGI(TAG, "ESP-NOW queued: %.*s", length, message);
    }
}

void app_main(void)
{
    espnow_tx_init();
    uint8_t mac[ESPNOW_TX_MAC_SIZE_BYTES];
    espnow_tx_get_station_mac(mac);
    log_startup_banner(mac);

    if (!xbox_usb_start(send_report)) {
        ESP_LOGE(TAG, "Failed to create USB Host task");
        return;
    }
}

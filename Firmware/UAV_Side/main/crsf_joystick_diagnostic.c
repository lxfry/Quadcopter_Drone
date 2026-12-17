#include "crsf_joystick.h"
#include "uart_interface.h"

#include <stdio.h>
#include <string.h>

#include "esp_event.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_now.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"

enum {
    ESPNOW_CHANNEL = 1,
    RECEIVE_QUEUE_DEPTH = 10,
    CRSF_BAUD_RATE = 420000,
    CRSF_PERIOD_MS = 20,
};

typedef struct {
    int64_t received_us;
    size_t length;
    uint8_t payload[CONTROLLER_INPUT_MAX_PAYLOAD];
} received_packet_t;

static uint8_t transmitter_mac[6];
static QueueHandle_t receive_queue;

static void receive_callback(const esp_now_recv_info_t *info, const uint8_t *data, int length)
{
    if (info == NULL || info->src_addr == NULL || data == NULL ||
        length <= 0 || length > CONTROLLER_INPUT_MAX_PAYLOAD ||
        memcmp(info->src_addr, transmitter_mac, sizeof(transmitter_mac)) != 0) {
        return;
    }

    received_packet_t packet = {.received_us = esp_timer_get_time(), .length = (size_t)length};
    memcpy(packet.payload, data, packet.length);
    (void)xQueueSend(receive_queue, &packet, 0);
}

static void wireless_init(void)
{
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    wifi_init_config_t config = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&config));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_channel(ESPNOW_CHANNEL, WIFI_SECOND_CHAN_NONE));
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));
    ESP_ERROR_CHECK(esp_now_init());
    ESP_ERROR_CHECK(esp_now_register_recv_cb(receive_callback));
}

void app_main(void)
{
    const int mac_parts = sscanf(UAV_XBOX_TX_MAC, "%2hhx:%2hhx:%2hhx:%2hhx:%2hhx:%2hhx",
                                 &transmitter_mac[0], &transmitter_mac[1], &transmitter_mac[2],
                                 &transmitter_mac[3], &transmitter_mac[4], &transmitter_mac[5]);
    ESP_ERROR_CHECK(mac_parts == 6 ? ESP_OK : ESP_ERR_INVALID_MAC);
    receive_queue = xQueueCreate(RECEIVE_QUEUE_DEPTH, sizeof(received_packet_t));
    ESP_ERROR_CHECK(receive_queue != NULL ? ESP_OK : ESP_ERR_NO_MEM);

    const uart_interface_config_t uart = {
        .port = UART_NUM_1,
        .tx_gpio = 17,
        .rx_gpio = 16,
        .baud_rate = CRSF_BAUD_RATE,
    };
    ESP_ERROR_CHECK(uart_interface_init(&uart));
    wireless_init();

    uint8_t mac[6];
    ESP_ERROR_CHECK(esp_wifi_get_mac(WIFI_IF_STA, mac));
    printf("CRSF joystick bench diagnostic, station MAC " MACSTR ", transmitter %s\n",
           MAC2STR(mac), UAV_XBOX_TX_MAC);
    puts("AETR: LX=roll LY=pitch RX=yaw. Throttle and AUX channels fixed low.");

    crsf_joystick_t state = {0};
    received_packet_t packet;
    uint8_t frame[CRSF_RC_FRAME_SIZE];
    const TickType_t period = pdMS_TO_TICKS(CRSF_PERIOD_MS);
    TickType_t last_wake = xTaskGetTickCount();

    while (true) {
        if (xTaskDelayUntil(&last_wake, period) == pdFALSE) {
            last_wake = xTaskGetTickCount();
            continue;
        }

        for (size_t i = 0; i < RECEIVE_QUEUE_DEPTH && xQueueReceive(receive_queue, &packet, 0) == pdTRUE; ++i) {
            crsf_joystick_accept(&state, packet.payload, packet.length, packet.received_us, esp_timer_get_time());
        }

        if (crsf_joystick_encode(&state, esp_timer_get_time(), frame) &&
            uart_interface_write(UART_NUM_1, frame, sizeof(frame)) != (int)sizeof(frame)) {
            last_wake = xTaskGetTickCount();
        }
    }
}

#include "controller_input.h"
#include "input_calibration.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "esp_event.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_now.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "nvs_flash.h"

enum { ESPNOW_CHANNEL = 1, RECEIVE_QUEUE_DEPTH = 10 };

typedef struct {
    uint8_t sender[6];
    int64_t received_us;
    size_t length;
    uint8_t payload[CONTROLLER_INPUT_MAX_PAYLOAD];
} diagnostic_packet_t;

static QueueHandle_t receive_queue;

// Each axis can be configured independently for a diagnostic build.
static const input_axis_calibration_t lx_calibration = {INT16_MIN, 0, INT16_MAX, 3000};
static const input_axis_calibration_t ly_calibration = {INT16_MIN, 0, INT16_MAX, 3000};
static const input_axis_calibration_t rx_calibration = {INT16_MIN, 0, INT16_MAX, 3000};
static const input_axis_calibration_t ry_calibration = {INT16_MIN, 0, INT16_MAX, 3000};

static void receive_callback(const esp_now_recv_info_t *info, const uint8_t *data, int length)
{
    if (info == NULL || info->src_addr == NULL || data == NULL ||
        length <= 0 || length > CONTROLLER_INPUT_MAX_PAYLOAD) {
        return;
    }

    diagnostic_packet_t packet = {.received_us = esp_timer_get_time(), .length = (size_t)length};
    memcpy(packet.sender, info->src_addr, sizeof(packet.sender));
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

static void print_input(const diagnostic_packet_t *packet, const controller_input_t *input)
{
    float lx, ly, rx, ry;
    if (!input_calibration_axis(input->lx, &lx_calibration, &lx) ||
        !input_calibration_axis(input->ly, &ly_calibration, &ly) ||
        !input_calibration_axis(input->rx, &rx_calibration, &rx) ||
        !input_calibration_axis(input->ry, &ry_calibration, &ry)) {
        puts("Invalid joystick diagnostic calibration.");
        return;
    }

    printf("t_us=%" PRId64 " src=" MACSTR " Report=%u Link=%08" PRIx32 ":%08" PRIx32
           " LX=%d/%.4f LY=%d/%.4f RX=%d/%.4f RY=%d/%.4f LT=%u/%.4f RT=%u/%.4f Buttons=",
           packet->received_us, MAC2STR(packet->sender), (unsigned int)input->usb_report_sequence,
           input->link_session, input->link_sequence,
           (int)input->lx, (double)lx, (int)input->ly, (double)ly,
           (int)input->rx, (double)rx, (int)input->ry, (double)ry,
           (unsigned int)input->lt, (double)input->lt / CONTROLLER_INPUT_TRIGGER_MAX,
           (unsigned int)input->rt, (double)input->rt / CONTROLLER_INPUT_TRIGGER_MAX);

    const char *separator = "";
    for (controller_button_t button = CONTROLLER_BUTTON_A; button < CONTROLLER_BUTTON_COUNT; ++button) {
        if (controller_input_button_pressed(input, button)) {
            printf("%s%s", separator, controller_input_button_name(button));
            separator = ",";
        }
    }
    puts(input->buttons == 0 ? "none" : "");
}

void app_main(void)
{
    receive_queue = xQueueCreate(RECEIVE_QUEUE_DEPTH, sizeof(diagnostic_packet_t));
    ESP_ERROR_CHECK(receive_queue != NULL ? ESP_OK : ESP_ERR_NO_MEM);
    wireless_init();

    uint8_t mac[6];
    ESP_ERROR_CHECK(esp_wifi_get_mac(WIFI_IF_STA, mac));
    printf("Xbox input diagnostic on channel %d, station MAC " MACSTR "\n", ESPNOW_CHANNEL, MAC2STR(mac));
    puts("Console only. Analog fields show raw/normalized. Use with propulsion power disconnected.");

    diagnostic_packet_t packet;
    controller_input_t input;
    while (true) {
        if (xQueueReceive(receive_queue, &packet, portMAX_DELAY) == pdTRUE) {
            if (controller_input_parse(packet.payload, packet.length, &input)) {
                print_input(&packet, &input);
            } else {
                printf("Rejected malformed Xbox payload from " MACSTR " (%zu bytes)\n",
                       MAC2STR(packet.sender), packet.length);
            }
        }
    }
}

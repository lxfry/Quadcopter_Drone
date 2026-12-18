#include "receiver_runtime.h"
#include "uart_interface.h"

#include <string.h>

#include "driver/ledc.h"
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
    BUZZER_GPIO = 47,
    BUZZER_FREQUENCY_HZ = 1000,
    BUZZER_ACTIVE_DUTY = 512,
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

static void buzzer_init(void)
{
    const ledc_timer_config_t timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = LEDC_TIMER_10_BIT,
        .timer_num = LEDC_TIMER_0,
        .freq_hz = BUZZER_FREQUENCY_HZ,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    ESP_ERROR_CHECK(ledc_timer_config(&timer));

    const ledc_channel_config_t channel = {
        .gpio_num = BUZZER_GPIO,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0,
        .intr_type = LEDC_INTR_DISABLE,
        .timer_sel = LEDC_TIMER_0,
        .duty = 0,
        .hpoint = 0,
    };
    ESP_ERROR_CHECK(ledc_channel_config(&channel));
}

static void buzzer_set(bool enabled)
{
    ESP_ERROR_CHECK(ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, enabled ? BUZZER_ACTIVE_DUTY : 0));
    ESP_ERROR_CHECK(ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0));
}

void receiver_run(const uint8_t expected_sender_mac[6], receiver_encoder_t encode,
                  receiver_startup_t print_startup, receiver_report_t report)
{
    memcpy(transmitter_mac, expected_sender_mac, sizeof(transmitter_mac));
    receive_queue = xQueueCreate(RECEIVE_QUEUE_DEPTH, sizeof(received_packet_t));
    ESP_ERROR_CHECK(receive_queue != NULL ? ESP_OK : ESP_ERR_NO_MEM);

    const uart_interface_config_t uart = {
        .port = UART_NUM_1,
        .tx_gpio = 17,
        .rx_gpio = 16,
        .baud_rate = CRSF_BAUD_RATE,
    };
    ESP_ERROR_CHECK(uart_interface_init(&uart));
    buzzer_init();
    wireless_init();

    uint8_t mac[6];
    ESP_ERROR_CHECK(esp_wifi_get_mac(WIFI_IF_STA, mac));
    print_startup(mac);

    receiver_control_t state = {0};
    received_packet_t packet;
    receiver_output_t output;
    bool buzzer_on = false;
    const TickType_t period = pdMS_TO_TICKS(CRSF_PERIOD_MS);
    TickType_t last_wake = xTaskGetTickCount();

    while (true) {
        if (xTaskDelayUntil(&last_wake, period) == pdFALSE) {
            last_wake = xTaskGetTickCount();
            continue;
        }

        bool accepted_packet = false;
        for (size_t i = 0; i < RECEIVE_QUEUE_DEPTH && xQueueReceive(receive_queue, &packet, 0) == pdTRUE; ++i) {
            const bool accepted = receiver_control_accept(&state, packet.payload, packet.length,
                                                          packet.received_us, esp_timer_get_time());
            accepted_packet |= accepted;
        }

        const int64_t now_us = esp_timer_get_time();
        const bool frame_ready = encode(&state, now_us, &output);
        if (buzzer_on != output.buzzer_on) {
            buzzer_set(output.buzzer_on);
            buzzer_on = output.buzzer_on;
        }

        if (frame_ready &&
            uart_interface_write(UART_NUM_1, output.frame, sizeof(output.frame)) != (int)sizeof(output.frame)) {
            last_wake = xTaskGetTickCount();
        }

        if (report != NULL) {
            const controller_link_sample_t *sample = frame_ready && accepted_packet
                ? controller_link_current(&state.link, now_us) : NULL;
            report(now_us, frame_ready, sample, &output);
        }
    }
}

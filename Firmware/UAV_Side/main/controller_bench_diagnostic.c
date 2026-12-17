#include "controller_bench.h"
#include "uart_interface.h"

#ifdef UAV_CONTROLLER_QUALIFICATION
#include <inttypes.h>
#endif
#include <stdio.h>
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

#ifdef UAV_CONTROLLER_QUALIFICATION
static void log_qualification(const controller_link_sample_t *sample, const controller_bench_output_t *output)
{
    static const char *const observations[] = {
        [CONTROLLER_REPORT_BASELINE] = "baseline",
        [CONTROLLER_REPORT_REPEATED] = "repeated",
        [CONTROLLER_REPORT_CHANGED] = "changed",
    };
    const controller_input_t *input = &sample->input;
    printf("arrival_us=%" PRId64 " Link=%08" PRIx32 ":%08" PRIx32 " Report=%u %s observed_age_us=%" PRId64
           " RT=%u simulated_RT=%u simulated_arm=%u\n",
           sample->received_us, input->link_session, input->link_sequence, (unsigned int)input->usb_report_sequence,
           observations[sample->report_observation], sample->received_us - sample->report_first_seen_us,
           (unsigned int)input->rt, (unsigned int)output->simulated_rt, (unsigned int)output->simulated_arm);
}
#endif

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
    buzzer_init();
    wireless_init();

    uint8_t mac[6];
    ESP_ERROR_CHECK(esp_wifi_get_mac(WIFI_IF_STA, mac));
#ifdef UAV_CONTROLLER_QUALIFICATION
    puts("Xbox receiver qualification. Physically disconnect propulsion power.");
    puts("Actual throttle and all AUX channels are fixed low. RT and simulated arm are logged on UART0.");
    puts("Report observations measure received bytes. Controller-input validity is unverified.");
    printf("Station MAC " MACSTR ", transmitter %s\n", MAC2STR(mac), UAV_XBOX_TX_MAC);
    puts("LX=roll LY=pitch RX=yaw. A drives GPIO47 buzzer.");
    bool was_sending = false;
#else
    printf("Combined CRSF controller bench diagnostic, station MAC " MACSTR ", transmitter %s\n",
           MAC2STR(mac), UAV_XBOX_TX_MAC);
    puts("Isolated bench only. Disconnect propulsion power and keep AUX1 unassigned in Betaflight.");
    puts("AETR: LX=roll LY=pitch RX=yaw. Supervised RT=throttle. LB+RB request=AUX1.");
    puts("A drives GPIO47 buzzer. USB input freshness is unverified.");
#endif

    controller_bench_t state = {0};
    received_packet_t packet;
    controller_bench_output_t output;
    bool buzzer_on = false;
    const TickType_t period = pdMS_TO_TICKS(CRSF_PERIOD_MS);
    TickType_t last_wake = xTaskGetTickCount();

    while (true) {
        if (xTaskDelayUntil(&last_wake, period) == pdFALSE) {
            last_wake = xTaskGetTickCount();
            continue;
        }

#ifdef UAV_CONTROLLER_QUALIFICATION
        bool accepted_packet = false;
#endif
        for (size_t i = 0; i < RECEIVE_QUEUE_DEPTH && xQueueReceive(receive_queue, &packet, 0) == pdTRUE; ++i) {
            const bool accepted = controller_bench_accept(&state, packet.payload, packet.length,
                                                          packet.received_us, esp_timer_get_time());
#ifdef UAV_CONTROLLER_QUALIFICATION
            accepted_packet |= accepted;
#else
            (void)accepted;
#endif
        }

        const int64_t now_us = esp_timer_get_time();
#ifdef UAV_CONTROLLER_QUALIFICATION
        const bool send_frame = controller_qualification_encode(&state, now_us, &output);
#else
        const bool send_frame = controller_bench_encode(&state, now_us, &output);
#endif
        if (buzzer_on != output.buzzer_on) {
            buzzer_set(output.buzzer_on);
            buzzer_on = output.buzzer_on;
        }

        if (send_frame &&
            uart_interface_write(UART_NUM_1, output.frame, sizeof(output.frame)) != (int)sizeof(output.frame)) {
            last_wake = xTaskGetTickCount();
        }

#ifdef UAV_CONTROLLER_QUALIFICATION
        if (send_frame && accepted_packet) {
            log_qualification(controller_link_current(&state.link, now_us), &output);
        } else if (was_sending && !send_frame) {
            printf("time_us=%" PRId64 " accepted radio data expired; CRSF and buzzer stopped\n", now_us);
        }
        was_sending = send_frame;
#endif
    }
}

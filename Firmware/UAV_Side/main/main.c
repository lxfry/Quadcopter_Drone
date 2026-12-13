/*
 * UAV-side ESP-NOW receiver.
 *
 * This firmware receives controller reports over ESP-NOW on Wi-Fi channel 1
 * and prints them to the serial console. It reads the received button list
 * and enables a 1 kHz, 50% duty-cycle PWM signal on GPIO47 while button A is
 * reported as pressed. Otherwise, the output is held low.
 *
 * The code is organized into PWM initialization and buzzer control, button
 * detection, ESP-NOW reception and wireless initialization, and app_main().
 * The receive callback copies incoming reports into a FreeRTOS queue.
 * The main loop processes queued reports, updates the buzzer, and prints
 * each report. Reception and processing therefore run separately.
 *
 * A separate task sends right-trigger samples on CRSF UART1. The default maps
 * RT to AUX5 and expires old samples. USB bench hold and throttle are opt-in.
 * The buzzer retains its last state until another report is processed.
*/




#include <stdint.h>                 // Fixed-width integer types such as uint8_t and uint32_t.
#include <stdio.h>
#include <string.h>
#include <stdbool.h>  

#include "freertos/FreeRTOS.h"      // FreeRTOS types and constants such as BaseType_t, pdPASS, and portMAX_DELAY.
#include "freertos/queue.h"         // Task functions such as xTaskCreate().
#include "freertos/task.h"

#include "esp_err.h"                // ESP-IDF error codes and helpers such as ESP_OK, ESP_ERROR_CHECK(), and esp_err_to_name().
#include "esp_event.h"              // Creates the default event loop used for Wi-Fi system notifications.
#include "esp_mac.h"
#include "esp_netif.h"              // Provides esp_netif_init() to initialize the network stack infrastructure
#include "esp_now.h"                // Initializes ESP-NOW, registers the receiver, and sends controller reports
#include "esp_timer.h"
#include "esp_wifi.h"               // Configures and starts the Wi-Fi driver and radio required by ESP-NOW
#include "nvs_flash.h"              // Initializes persistent flash storage used by the wireless subsystem. Allow you to use nvs_flash_init()

#include "driver/ledc.h"            // LEDC Hardware peripheral allowing PWM generation

#include "crsf.h"
#include "uart_interface.h"
#ifdef UAV_OPERATIONAL_THROTTLE
#include "throttle_control.h"
#endif



#define ESPNOW_CHANNEL 1                //define the WiFi channel for ESP-NOW, should be the same as the transmitter
#define MESSAGE_BUFFER_SIZE 250         // The sender uses char message[250], sending at most 249 bytes.

typedef struct {
    char text[MESSAGE_BUFFER_SIZE];     // Buffer holding the message characters and final '\0'.
    int64_t received_us;
} received_message_t;                   // Name of this new type.

static QueueHandle_t receive_queue;

enum {
    XBOX_RT_MAX = 1023,
    CRSF_BAUD_RATE = 420000,
    CRSF_TX_PERIOD_MS = 20,
    CONTROLLER_TIMEOUT_US = 250000,
    CRSF_CHANNEL_LOW = 172,
    CRSF_CHANNEL_CENTER = 992,
    CRSF_CHANNEL_HIGH = 1811,
    CRSF_AUX5_INDEX = 8, // First four channels are flight controls. AUX5 is channel 9.
#ifdef UAV_OPERATIONAL_THROTTLE
    CRSF_THROTTLE_INDEX = 2, // AETR channel 3.
    CRSF_ARM_INDEX = 4, // AUX1.
    THROTTLE_QUEUE_DEPTH = 10,
#endif
};

#ifdef UAV_OPERATIONAL_THROTTLE
static uint8_t xbox_tx_mac[6];
static QueueHandle_t throttle_queue;
#else
typedef struct {
    uint16_t value;
    int64_t received_us;
} right_trigger_sample_t;

static QueueHandle_t right_trigger_queue;
#endif

static bool parse_right_trigger(const char *text, uint16_t *value)
{
    const char digits[] = "0123456789";
    const char report_prefix[] = "Report=";
    const char trigger_prefix[] = " | LT=";
    const char rt_prefix[] = " RT=";
    if (strncmp(text, report_prefix, sizeof(report_prefix) - 1) != 0) {
        return false;
    }

    const char *sequence = text + sizeof(report_prefix) - 1;
    size_t sequence_length = strspn(sequence, digits);
    if (sequence_length == 0 ||
        strncmp(sequence + sequence_length, trigger_prefix, sizeof(trigger_prefix) - 1) != 0) {
        return false;
    }

    const char *lt = sequence + sequence_length + sizeof(trigger_prefix) - 1;
    size_t lt_length = strspn(lt, digits);
    if (lt_length == 0 || strncmp(lt + lt_length, rt_prefix, sizeof(rt_prefix) - 1) != 0) {
        return false;
    }

    const char *rt = lt + lt_length + sizeof(rt_prefix) - 1;
    size_t rt_length = strspn(rt, digits);
    if (rt_length == 0 || strncmp(rt + rt_length, " | L=(", sizeof(" | L=(") - 1) != 0) {
        return false;
    }

    unsigned int parsed = 0;
    for (size_t i = 0; i < rt_length; ++i) {
        parsed = parsed * 10 + (unsigned int)(rt[i] - '0');
        if (parsed > XBOX_RT_MAX) {
            return false;
        }
    }
    *value = (uint16_t)parsed;
    return true;
}

#ifdef UAV_OPERATIONAL_THROTTLE
static bool read_hex_word(const char **cursor, uint32_t *value)
{
    uint32_t word = 0;
    const char *text = *cursor;
    for (size_t i = 0; i < 8; ++i) {
        const char c = *text++;
        if (c >= '0' && c <= '9') {
            word = (word << 4) | (uint32_t)(c - '0');
        } else if (c >= 'a' && c <= 'f') {
            word = (word << 4) | (uint32_t)(c - 'a' + 10);
        } else {
            return false;
        }
    }
    *cursor = text;
    *value = word;
    return true;
}

static bool parse_link_update(const char *text, throttle_sample_t *sample)
{
    const char *link = strchr(text, '\n');
    if (link == NULL || strncmp(link, "\nLink=", sizeof("\nLink=") - 1) != 0) {
        return false;
    }
    link += sizeof("\nLink=") - 1;
    return read_hex_word(&link, &sample->session) && *link++ == ':' &&
           read_hex_word(&link, &sample->sequence) && strcmp(link, "\n") == 0;
}
#endif

static uint16_t scale_right_trigger(uint16_t rt)
{
    const uint32_t span = CRSF_CHANNEL_HIGH - CRSF_CHANNEL_LOW;
    return (uint16_t)(CRSF_CHANNEL_LOW + (rt * span + XBOX_RT_MAX / 2) / XBOX_RT_MAX);
}

static void crsf_tx_task(void *arg)
{
    (void)arg;
    uint16_t channels[CRSF_RC_CHANNEL_COUNT];
    for (size_t i = 0; i < CRSF_RC_CHANNEL_COUNT; ++i) {
        channels[i] = CRSF_CHANNEL_LOW;
    }
    // AETR wire order: roll, pitch and yaw centered, throttle low (channel 3).
    channels[0] = CRSF_CHANNEL_CENTER;
    channels[1] = CRSF_CHANNEL_CENTER;
    channels[3] = CRSF_CHANNEL_CENTER;

#ifdef UAV_OPERATIONAL_THROTTLE
    throttle_control_t control = {0};
#endif
    const TickType_t period = pdMS_TO_TICKS(CRSF_TX_PERIOD_MS);
    TickType_t last_wake = xTaskGetTickCount();
    while (true) {
        if (xTaskDelayUntil(&last_wake, period) == pdFALSE) {
            // Skip a missed slot rather than sending catch-up frames.
            last_wake = xTaskGetTickCount();
            continue;
        }

#ifdef UAV_OPERATIONAL_THROTTLE
        uint16_t rt;
        bool arm_requested;
        // Expire the previous state before processing a backlog of reports.
        (void)throttle_control_output(&control, esp_timer_get_time(), &rt, &arm_requested);
        throttle_sample_t sample;
        for (size_t i = 0; i < THROTTLE_QUEUE_DEPTH && xQueueReceive(throttle_queue, &sample, 0) == pdTRUE; ++i) {
            throttle_control_accept(&control, &sample, esp_timer_get_time());
        }
        if (!throttle_control_output(&control, esp_timer_get_time(), &rt, &arm_requested)) {
            continue;
        }
        channels[CRSF_THROTTLE_INDEX] = scale_right_trigger(rt);
        channels[CRSF_ARM_INDEX] = arm_requested ? CRSF_CHANNEL_HIGH : CRSF_CHANNEL_LOW;
#else
        right_trigger_sample_t sample;
        if (xQueuePeek(right_trigger_queue, &sample, 0) != pdTRUE) {
            continue;
        }
#ifndef UAV_AUX5_BENCH_HOLD
        if (esp_timer_get_time() - sample.received_us >= CONTROLLER_TIMEOUT_US) {
            continue;
        }
#endif

        channels[CRSF_AUX5_INDEX] = scale_right_trigger(sample.value);
#endif
        uint8_t frame[CRSF_RC_FRAME_SIZE];
        if (crsf_encode_rc_channels(channels, frame) &&
            uart_interface_write(UART_NUM_1, frame, sizeof(frame)) != (int)sizeof(frame)) {
            // Leave a full interval after an incomplete write before the next frame.
            last_wake = xTaskGetTickCount();
        }
    }
}









/////////////////////////////////////// BUZZER //////////////////////////////////////////////////
// Generate continuous 1 kHz PWM at 50% duty cycle on GPIO47.
static void pwm_init(void)
{
    // Configure the timer that determines PWM frequency and resolution.
    const ledc_timer_config_t timer = {                 // Use PLL(480MHz) -> APB at 80MHz (/6) -> Timer at 1.024MHz (/78.125)
        .speed_mode      = LEDC_LOW_SPEED_MODE,
        .duty_resolution = LEDC_TIMER_10_BIT,           // With 10bit each period has 1024counts
        .timer_num       = LEDC_TIMER_0,
        .freq_hz         = 1000,                        // f_PWM = f_TIM/1024
        .clk_cfg         = LEDC_AUTO_CLK,               // Let the LEDC driver choose a suitable source clock for the frequency and resolution I requested
    };

    ESP_ERROR_CHECK(ledc_timer_config(&timer));

    // Route the PWM channel to GPIO47.
    const ledc_channel_config_t channel = {
        .gpio_num   = 47,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel    = LEDC_CHANNEL_0,
        .intr_type  = LEDC_INTR_DISABLE,
        .timer_sel  = LEDC_TIMER_0,
        .duty       = 0,                        // Initialize the signal with 0 duty cycle (off)
        .hpoint     = 0,
    };

    ESP_ERROR_CHECK(ledc_channel_config(&channel));
}


// Match a complete token in the received button list.
static bool button_pressed(const char *text, const char *name)
{
    const char *buttons = strstr(text, "Buttons=");         // Check if there is "Buttons=" inside the text, character per character
    if (buttons == NULL) {
        return false;
    }

    buttons += strlen("Buttons=");          // Move the pointer toward directly after "Buttons="
    size_t name_length = strlen(name);

    while (*buttons != '\0' && *buttons != '\r' && *buttons != '\n') {
        size_t length = strcspn(buttons, ",\r\n");          // Return the length before a coma, carriage return (\r), and newline (\n)

        if (length == name_length && memcmp(buttons, name, length) == 0) {
            return true;
        }

        buttons += length;

        if (*buttons != ',') {
            break;
        }

        ++buttons;
    }

    return false;
}

// Switch between a 50% PWM signal and a constant low output.
static void buzzer_set(bool enabled)
{
    ESP_ERROR_CHECK(ledc_set_duty(
        LEDC_LOW_SPEED_MODE,
        LEDC_CHANNEL_0,
        enabled ? 512 : 0       // 50% of duty cycle
    ));

    ESP_ERROR_CHECK(ledc_update_duty(
        LEDC_LOW_SPEED_MODE,
        LEDC_CHANNEL_0
    ));
}
////////////////////////////////////////////////////////////////////////////////////////////////////












//////////////////////////////////// ESP-NOW ////////////////////////////////////////////////////
// Called by the Wi-Fi task whenever an ESP-NOW packet arrives.
static void receive_callback(const esp_now_recv_info_t *info, const uint8_t *data, int length) {

    if (info == NULL || data == NULL || length <= 0 || length >= MESSAGE_BUFFER_SIZE) {
        return;
    }
#ifdef UAV_OPERATIONAL_THROTTLE
    if (info->src_addr == NULL || memcmp(info->src_addr, xbox_tx_mac, sizeof(xbox_tx_mac)) != 0 ||
        memchr(data, '\0', (size_t)length) != NULL) {
        return;
    }
#endif

    received_message_t message = {0};
    message.received_us = esp_timer_get_time();

    // ESP-NOW supplies bytes and a length, not necessarily a C string.
    memcpy(message.text, data, (size_t)length);
    message.text[length] = '\0';        // Mark the end of the copied text.

    // Do not block the Wi-Fi task. Drop the message if the queue is full.
    (void)xQueueSend(receive_queue, &message, 0);
}


// Initialisation of ESP-NOW
static void wireless_init(void)
{
    ESP_ERROR_CHECK(nvs_flash_init());                  // Initialize Non-Volatile Storage, used by the default Wi-Fi configuration.

    ESP_ERROR_CHECK(esp_netif_init());                  // Initialize ESP-IDF's network interface infrastructure.
    ESP_ERROR_CHECK(esp_event_loop_create_default());   // Create the default event loop used for system events, including Wi-Fi events.

    wifi_init_config_t config = WIFI_INIT_CONFIG_DEFAULT();     // Supplies the standard settings for the ESP-IDF build

    ESP_ERROR_CHECK(esp_wifi_init(&config));                    // Initialize the driver using the config defined in previous line and create the Wifi task
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));    // Select which RAM to use
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));          // Select the WiFi station mode
    ESP_ERROR_CHECK(esp_wifi_start());                          // Start the WiFi with the defined mode

    ESP_ERROR_CHECK(esp_wifi_set_channel(ESPNOW_CHANNEL, WIFI_SECOND_CHAN_NONE));   // Set the radio channel, WIFI_SECOND_CHAN_NONE means no second channel choosen

    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));     // Disable the WiFi power saving -> better response but consumes more
    ESP_ERROR_CHECK(esp_now_init());                    // Initialize ESP-NOW now that WiFi is running

    ESP_ERROR_CHECK(esp_now_register_recv_cb(receive_callback));
}
/////////////////////////////////////////////////////////////////////////////////////////////////////////////



















// Entry point of the firmware
void app_main(void)
{
    pwm_init();  // Start PWM on GPIO47.
    
    receive_queue = xQueueCreate(10, sizeof(received_message_t));       // Create a queue holding up to 10 message structures. 
    ESP_ERROR_CHECK(receive_queue != NULL ? ESP_OK : ESP_ERR_NO_MEM);   // Abort if allocating the queue failed.

#ifdef UAV_OPERATIONAL_THROTTLE
    const int mac_parts = sscanf(UAV_XBOX_TX_MAC, "%2hhx:%2hhx:%2hhx:%2hhx:%2hhx:%2hhx",
                                &xbox_tx_mac[0], &xbox_tx_mac[1], &xbox_tx_mac[2],
                                &xbox_tx_mac[3], &xbox_tx_mac[4], &xbox_tx_mac[5]);
    ESP_ERROR_CHECK(mac_parts == 6 ? ESP_OK : ESP_ERR_INVALID_MAC);
    throttle_queue = xQueueCreate(THROTTLE_QUEUE_DEPTH, sizeof(throttle_sample_t));
    ESP_ERROR_CHECK(throttle_queue != NULL ? ESP_OK : ESP_ERR_NO_MEM);
#else
    // An empty mailbox represents inactive input until the first valid report.
    right_trigger_queue = xQueueCreate(1, sizeof(right_trigger_sample_t));
    ESP_ERROR_CHECK(right_trigger_queue != NULL ? ESP_OK : ESP_ERR_NO_MEM);
#endif

    const uart_interface_config_t crsf_uart = {
        .port = UART_NUM_1,
        .tx_gpio = 17,
        .rx_gpio = 16,
        .baud_rate = CRSF_BAUD_RATE,
    };
    ESP_ERROR_CHECK(uart_interface_init(&crsf_uart));

    const BaseType_t task_created = xTaskCreate(crsf_tx_task, "crsf_tx", 3072, NULL,
                                              tskIDLE_PRIORITY + 2, NULL);
    ESP_ERROR_CHECK(task_created == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);

    wireless_init();    // Start Wi-Fi and ESP-NOW, and register the receive callback.

    uint8_t mac[6];
    ESP_ERROR_CHECK(esp_wifi_get_mac(WIFI_IF_STA, mac));    // Read the station MAC into mac; abort on error.

    printf("UAV station MAC: " MACSTR "\n", MAC2STR(mac));
    printf("Listening for ESP-NOW messages on channel %d\n", ESPNOW_CHANNEL);
#ifdef UAV_AUX5_BENCH_HOLD
    puts("AUX5 BENCH ONLY: unsuitable for powered propulsion. Holds the last valid RT after link loss.");
#endif
#ifdef UAV_OPERATIONAL_THROTTLE
    printf("AETR throttle with AUX1 arm request. Waiting for supervised Xbox transmitter %s.\n", UAV_XBOX_TX_MAC);
#endif

    received_message_t message;

    while (1) {
        if (xQueueReceive(receive_queue, &message, portMAX_DELAY) == pdTRUE) {  // Wait for a queued message, copy it into message, and remove it from the queue.
#ifdef UAV_OPERATIONAL_THROTTLE
            throttle_sample_t sample = {.received_us = message.received_us};
            if (parse_right_trigger(message.text, &sample.rt) && parse_link_update(message.text, &sample)) {
                sample.arm_pressed = button_pressed(message.text, "LB") && button_pressed(message.text, "RB");
                (void)xQueueSend(throttle_queue, &sample, 0);
            }
#else
            right_trigger_sample_t sample = {.received_us = message.received_us};
            if (parse_right_trigger(message.text, &sample.value)) {
                xQueueOverwrite(right_trigger_queue, &sample);
            }
#endif

            // Buzz if A pressed
            buzzer_set(button_pressed(message.text, "A"));
            
            // The firmware of the sender already includes a newline.
            printf("%s", message.text);
        }
    }
}

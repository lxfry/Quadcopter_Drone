#include "crsf.h"
#include "crsf_telemetry_supervision.h"
#include "uart_interface.h"

#include <inttypes.h>
#include <stdio.h>

#include "driver/gpio.h"
#include "esp_timer.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "sdkconfig.h"

#if defined(CONFIG_ESP_CONSOLE_UART) && CONFIG_ESP_CONSOLE_UART_NUM == 1
#error "UART1 is reserved for CRSF reception. Select a different console."
#endif

enum {
    RX_CHUNK_SIZE = 128,
    RX_WAIT_MS = 20,
    UART_EVENT_QUEUE_LENGTH = 64,
    REPORT_INTERVAL_MS = 1000,
    CRSF_TYPE_COUNT = UINT8_MAX + 1,
};

// Message names from the TBS frame catalog and Betaflight's CRSF extensions.
static const char *const crsf_type_names[CRSF_TYPE_COUNT] = {
    [0x02] = "GPS",
    [0x03] = "GPS Time",
    [0x06] = "Extended GPS",
    [0x07] = "Variometer",
    [CRSF_FRAME_TYPE_BATTERY_SENSOR] = "Battery Sensor",
    [0x09] = "Barometric Altitude and Vertical Speed",
    [0x0A] = "Airspeed",
    [0x0B] = "Heartbeat",
    [0x0C] = "RPM",
    [0x0D] = "Temperature",
    [0x0E] = "Voltages",
    [0x10] = "VTX Telemetry",
    [0x11] = "Barometer",
    [0x12] = "Magnetometer",
    [0x13] = "Accelerometer and Gyroscope",
    [0x14] = "Link Statistics",
    [0x15] = "Repeater Link Statistics",
    [0x16] = "Packed RC Channels",
    [0x17] = "Subset RC Channels",
    [0x18] = "11-bit Packed RC Channels",
    [0x1C] = "Link Statistics RX",
    [0x1D] = "Link Statistics TX",
    [CRSF_FRAME_TYPE_ATTITUDE] = "Attitude",
    [0x1F] = "MAVLink FC",
    [CRSF_FRAME_TYPE_FLIGHT_MODE] = "Flight Mode",
    [0x22] = "ESP-NOW Messages",
    [0x23] = "GPS Home",
    [0x28] = "Device Ping",
    [0x29] = "Device Information",
    [0x2B] = "Parameter Entry",
    [0x2C] = "Parameter Read",
    [0x2D] = "Parameter Write",
    [0x32] = "Direct Command",
    [0x34] = "Logging",
    [0x3A] = "Remote Related Frame",
    [0x3C] = "Game",
    [0x7A] = "MSP Request",
    [0x7B] = "MSP Response",
    [0x7C] = "MSP Write",
    [0x7D] = "DisplayPort",
    [0x80] = "ArduPilot Passthrough",
    [0x81] = "mLRS to Transmitter Module",
    [0x82] = "mLRS to Remote Control",
    [0x88] = "Rotorflight Telemetry",
    [0xAA] = "MAVLink Envelope",
    [0xAC] = "MAVLink System Status",
};

// Totals count driver notifications. The driver can drop events if its queue fills.
typedef struct {
    uint64_t fifo_overflows;   // Incoming data exceeded the hardware RX FIFO capacity.
    uint64_t rx_buffer_full;   // The driver's RX ring could not accept another batch.
    uint64_t framing_errors;   // The receiver detected an invalid UART frame (e.g. stop bit).
    uint64_t parity_errors;    // The receiver reported a parity mismatch. 8N1 disables parity.
    uint64_t breaks;           // The receiver detected a break (RX held low).
} uart_error_counts_t;

typedef struct {
    TickType_t start_tick;
    TickType_t sample_tick;
    uint64_t sample_ms;
    crsf_telemetry_supervision_t supervision;
    uint64_t type_counts[CRSF_TYPE_COUNT];
    size_t rx_bytes;
    size_t idle_reads;
    size_t read_errors;
    size_t valid_frames;
    size_t unsupported_frames;
    size_t malformed_payloads;
    size_t battery_frames;
    size_t attitude_frames;
    size_t flight_mode_frames;
    crsf_battery_t battery;
    crsf_attitude_t attitude;
    crsf_flight_mode_t flight_mode;
    crsf_stream_errors_t parser_errors;
    uart_error_counts_t uart_errors;
} telemetry_report_t;

static void count_uart_errors(QueueHandle_t events, uart_error_counts_t *counts)
{
    // Bound the work to events already queued so a busy line cannot starve reads.
    UBaseType_t pending = uxQueueMessagesWaiting(events);
    uart_event_t event;
    while (pending > 0 && xQueueReceive(events, &event, 0) == pdTRUE) {
        --pending;
        switch (event.type) {
        case UART_FIFO_OVF:
            ++counts->fifo_overflows;
            break;
        case UART_BUFFER_FULL:
            ++counts->rx_buffer_full;
            break;
        case UART_FRAME_ERR:
            ++counts->framing_errors;
            break;
        case UART_PARITY_ERR:
            ++counts->parity_errors;
            break;
        case UART_BREAK:
            ++counts->breaks;
            break;
        default:
            // RX bytes are consumed through uart_interface_read().
            break;
        }
    }
}

static uint64_t telemetry_now_ms(void)
{
    return (uint64_t)esp_timer_get_time() / 1000;
}

static void handle_frame(const crsf_parsed_frame_t *frame, void *context)
{
    telemetry_report_t *report = context;
    const uint64_t now_ms = telemetry_now_ms();
    crsf_telemetry_note_frame(&report->supervision, now_ms);
    ++report->valid_frames;
    ++report->type_counts[frame->type];

    switch (frame->type) {
    case CRSF_FRAME_TYPE_BATTERY_SENSOR:
        if (crsf_decode_battery(frame, &report->battery)) {
            ++report->battery_frames;
            crsf_telemetry_note_measurement(&report->supervision, CRSF_TELEMETRY_BATTERY, now_ms);
        } else {
            ++report->malformed_payloads;
        }
        break;
    case CRSF_FRAME_TYPE_ATTITUDE:
        if (crsf_decode_attitude(frame, &report->attitude)) {
            ++report->attitude_frames;
            crsf_telemetry_note_measurement(&report->supervision, CRSF_TELEMETRY_ATTITUDE, now_ms);
        } else {
            ++report->malformed_payloads;
        }
        break;
    case CRSF_FRAME_TYPE_FLIGHT_MODE:
        if (crsf_decode_flight_mode(frame, &report->flight_mode)) {
            ++report->flight_mode_frames;
            crsf_telemetry_note_measurement(&report->supervision, CRSF_TELEMETRY_FLIGHT_MODE, now_ms);
        } else {
            ++report->malformed_payloads;
        }
        break;
    default:
        ++report->unsupported_frames;
        break;
    }
}

static void report_frame_types(const telemetry_report_t *report, const telemetry_report_t *previous)
{
    const TickType_t elapsed_ticks = report->sample_tick - previous->sample_tick;
    if (elapsed_ticks == 0) {
        return;
    }
    const double seconds = (double)elapsed_ticks / configTICK_RATE_HZ;

    for (unsigned int type = 0; type < CRSF_TYPE_COUNT; ++type) {
        const uint64_t total = report->type_counts[type];
        if (total == 0) {
            continue;
        }
        const char *name = crsf_type_names[type];
        const bool has_decoder = type == CRSF_FRAME_TYPE_BATTERY_SENSOR ||
                                 type == CRSF_FRAME_TYPE_ATTITUDE || type == CRSF_FRAME_TYPE_FLIGHT_MODE;
        const double hz = (double)(total - previous->type_counts[type]) / seconds;
        printf("  0x%02X %-35s total=%" PRIu64 "  %.2f Hz%s\n",
               type, name != NULL ? name : "Unknown", total, hz, has_decoder ? "" : " [unsupported]");
    }
}

static void report_link(const telemetry_report_t *report, const telemetry_report_t *previous)
{
    const crsf_telemetry_supervision_t *state = &report->supervision;
    if (state->recoveries != previous->supervision.recoveries) {
        printf("CRSF communication recovered (total recoveries=%" PRIu64 ")\n", state->recoveries);
    }

    uint64_t age_ms;
    switch (crsf_telemetry_link_status(state, report->sample_ms, &age_ms)) {
    case CRSF_TELEMETRY_WAITING:
        puts("CRSF link: waiting for first valid frame");
        break;
    case CRSF_TELEMETRY_ACTIVE:
        printf("CRSF link: active (last valid frame age=%" PRIu64 " ms at snapshot)\n", age_ms);
        break;
    case CRSF_TELEMETRY_SILENT:
        printf("CRSF link: silent (%s=%" PRIu64 " ms at snapshot)\n",
               state->last_frame.seen ? "last valid frame age" : "time since startup", age_ms);
        break;
    }
}

static bool report_measurement_freshness(const telemetry_report_t *report, const char *label,
                                         crsf_telemetry_measurement_t measurement, uint64_t *age_ms)
{
    // Measure against the current clock so a delayed report cannot show old samples as fresh.
    switch (crsf_telemetry_measurement_status(&report->supervision, measurement, telemetry_now_ms(), age_ms)) {
    case CRSF_TELEMETRY_FRESH:
        return true;
    case CRSF_TELEMETRY_STALE:
        printf("%s: stale (age=%" PRIu64 " ms)\n", label, *age_ms);
        break;
    case CRSF_TELEMETRY_UNAVAILABLE:
        printf("%s: unavailable\n", label);
        break;
    }
    return false;
}

static void report_telemetry(void *context)
{
    const QueueHandle_t reports = context;
    const double degrees_per_radian = 57.29577951308232;
    static telemetry_report_t report;
    static telemetry_report_t previous;
    bool have_previous = false;

    for (;;) {
        if (xQueueReceive(reports, &report, portMAX_DELAY) != pdTRUE) {
            continue;
        }
        if (!have_previous) {
            previous.sample_tick = report.start_tick;
            have_previous = true;
        }
        report_link(&report, &previous);
        uint64_t age_ms;
        if (report_measurement_freshness(&report, "Battery", CRSF_TELEMETRY_BATTERY, &age_ms)) {
            printf("Battery sensor %u: %.1f V reported, %.1f A, %" PRIu32 " mAh used, %u%% remaining "
                   "(fresh, age=%" PRIu64 " ms)\n",
                   (unsigned int)report.battery.sensor_id, (double)report.battery.voltage_v,
                   (double)report.battery.current_a, report.battery.capacity_mah,
                   (unsigned int)report.battery.remaining_pct, age_ms);
        }
        if (report_measurement_freshness(&report, "Attitude", CRSF_TELEMETRY_ATTITUDE, &age_ms)) {
            const double pitch = (double)report.attitude.pitch_rad;
            const double roll = (double)report.attitude.roll_rad;
            const double yaw = (double)report.attitude.yaw_rad;
            printf("Attitude: pitch %.4f rad (%.2f deg), roll %.4f rad (%.2f deg), yaw %.4f rad (%.2f deg) "
                   "(fresh, age=%" PRIu64 " ms)\n",
                   pitch, pitch * degrees_per_radian, roll, roll * degrees_per_radian,
                   yaw, yaw * degrees_per_radian, age_ms);
        }
        if (report_measurement_freshness(&report, "Flight mode", CRSF_TELEMETRY_FLIGHT_MODE, &age_ms)) {
            // Keep received control characters from affecting the serial terminal.
            for (size_t i = 0; i < report.flight_mode.length; ++i) {
                const unsigned char byte = (unsigned char)report.flight_mode.text[i];
                if (byte < 0x20 || byte > 0x7E) {
                    report.flight_mode.text[i] = '?';
                }
            }
            printf("Flight mode: %s (fresh, age=%" PRIu64 " ms)\n", report.flight_mode.text, age_ms);
        }
        printf("CRSF totals: valid=%zu battery=%zu attitude=%zu mode=%zu unsupported=%zu payload_errors=%zu "
               "bad_length=%zu bad_crc=%zu bad_header=%zu truncated=%zu\n",
               report.valid_frames, report.battery_frames, report.attitude_frames, report.flight_mode_frames,
               report.unsupported_frames, report.malformed_payloads, report.parser_errors.invalid_length,
               report.parser_errors.invalid_crc, report.parser_errors.malformed_header,
               report.parser_errors.truncated);
        printf("UART RX totals: bytes=%zu idle_reads=%zu read_errors=%zu\n",
               report.rx_bytes, report.idle_reads, report.read_errors);
        printf("UART error events: fifo_overflow=%" PRIu64 " rx_buffer_full=%" PRIu64
               " framing=%" PRIu64 " parity=%" PRIu64 " break=%" PRIu64 "\n",
               report.uart_errors.fifo_overflows, report.uart_errors.rx_buffer_full,
               report.uart_errors.framing_errors, report.uart_errors.parity_errors, report.uart_errors.breaks);
        report_frame_types(&report, &previous);
        previous = report;
    }
}

void app_main(void)
{
    const uart_interface_config_t config = {
        .port = UART_NUM_1,
        .tx_gpio = GPIO_NUM_17,
        .rx_gpio = GPIO_NUM_16,
        .baud_rate = 420000,
    };
    QueueHandle_t uart_events;
    esp_err_t err = uart_interface_init_with_events(&config, UART_EVENT_QUEUE_LENGTH, &uart_events);
    if (err != ESP_OK) {
        printf("CRSF telemetry UART initialization failed: %s\n", esp_err_to_name(err));
        return;
    }

    // The abstraction requires a TX GPIO. Release the pin before starting reception.
    err = gpio_reset_pin(config.tx_gpio);
    if (err != ESP_OK) {
        uart_interface_deinit(config.port);
        printf("CRSF telemetry TX pin reset failed: %s\n", esp_err_to_name(err));
        return;
    }

    const QueueHandle_t reports = xQueueCreate(1, sizeof(telemetry_report_t));
    if (reports == NULL) {
        uart_interface_deinit(config.port);
        puts("CRSF telemetry could not allocate the report queue");
        return;
    }
    if (xTaskCreate(report_telemetry, "crsf_report", 4096, reports, tskIDLE_PRIORITY, NULL) != pdPASS) {
        vQueueDelete(reports);
        uart_interface_deinit(config.port);
        puts("CRSF telemetry could not start the reporting task");
        return;
    }

    printf("CRSF telemetry listening on UART1 RX GPIO%d at %d baud, 8N1\n", config.rx_gpio, config.baud_rate);
    crsf_stream_t stream;
    crsf_stream_init(&stream, NULL);
    static telemetry_report_t report;
    uint8_t bytes[RX_CHUNK_SIZE];
    crsf_telemetry_supervision_init(&report.supervision, telemetry_now_ms());
    TickType_t last_report = xTaskGetTickCount();
    report.start_tick = last_report;
    const TickType_t report_interval = pdMS_TO_TICKS(REPORT_INTERVAL_MS);

    for (;;) {
        // Wait for one byte, then drain buffered data without starting another timed wait.
        int read_result = uart_interface_read(config.port, bytes, 1, pdMS_TO_TICKS(RX_WAIT_MS));
        if (read_result > 0) {
            read_result = uart_interface_read(config.port, bytes + 1, sizeof(bytes) - 1, 0);
            const size_t count = 1 + (read_result > 0 ? (size_t)read_result : 0);
            report.rx_bytes += count;
            crsf_stream_feed(&stream, bytes, count, handle_frame, &report);
        } else if (read_result == 0) {
            ++report.idle_reads;
            crsf_stream_end_burst(&stream, handle_frame, &report);
        }
        if (read_result < 0) {
            ++report.read_errors;
            crsf_stream_end_burst(&stream, handle_frame, &report);
            vTaskDelay(1);
        }

        count_uart_errors(uart_events, &report.uart_errors);

        const TickType_t now = xTaskGetTickCount();
        if (now - last_report >= report_interval) {
            report.sample_tick = now;
            report.sample_ms = telemetry_now_ms();
            report.parser_errors = stream.errors;
            // Keep the latest snapshot when the console is slow. The receive task never waits for it.
            xQueueOverwrite(reports, &report);
            last_report = now;
        }
    }
}

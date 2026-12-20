#include "xbox_usb.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "esp_err.h"
#include "esp_intr_alloc.h"
#include "esp_log.h"
#include "esp_random.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "usb/usb_host.h"

#define XBOX_USB_INTERFACE_NUMBER 0
#define XBOX_USB_CHECK(expr) ESP_ERROR_CHECK(expr)

enum {
    XBOX_USB_VENDOR_ID = 0x045E,
    XBOX_USB_PRODUCT_ID = 0x0B12,
    XBOX_USB_ALTERNATE_SETTING = 0,
    XBOX_USB_CONTROL_ENDPOINT = 0,
    XBOX_IN_EP = 0x82,
    XBOX_OUT_EP = 0x02,
    XBOX_USB_PACKET_SIZE_BYTES = 64,
    XBOX_USB_STATUS_RESPONSE_SIZE_BYTES = 2,
    GIP_HEADER_SIZE_BYTES = 4,
    GIP_PAYLOAD_LENGTH_OFFSET = 3,
    GIP_STARTUP_COMMAND_MAX_SIZE_BYTES = 7,
    XBOX_USB_CAPTURE_EVENT_WAIT_MS = 10,
    XBOX_USB_PROBE_PERIOD_MS = 50,
    XBOX_USB_PROBE_DEADLINE_MS = 100,
    XBOX_USB_CLIENT_EVENT_QUEUE_LENGTH = 5,
    XBOX_USB_TASK_STACK_SIZE_BYTES = 4096,
    XBOX_USB_TASK_PRIORITY = 5,
    XBOX_USB_ARM_BUTTON_MASK = XBOX_BUTTON_LB | XBOX_BUTTON_RB
};

static const uint8_t startup_commands[][GIP_STARTUP_COMMAND_MAX_SIZE_BYTES] = {
    {0x05, 0x20, 0x00, 0x01, 0x00},
    {0x0A, 0x20, 0x01, 0x03, 0x00, 0x01, 0x14},
    {0x06, 0x20, 0x02, 0x02, 0x01, 0x00},
};

static const char *TAG = "USB_HOST";

static xbox_usb_report_callback_t on_report;
static uint8_t pending_usb_address;
static usb_device_handle_t active_xbox;
static bool xbox_disconnected;

static void usb_client_event_cb(const usb_host_client_event_msg_t *event, void *arg)
{
    (void)arg;

    if (event->event == USB_HOST_CLIENT_EVENT_NEW_DEV) {
        pending_usb_address = event->new_dev.address;
    } else if (event->event == USB_HOST_CLIENT_EVENT_DEV_GONE &&
               event->dev_gone.dev_hdl == active_xbox) {
        xbox_disconnected = true;
        ESP_LOGI(TAG, "Xbox controller disconnected");
    }
}

static void xbox_transfer_done(usb_transfer_t *transfer)
{
    bool *pending = transfer->context;
    *pending = false;
}

static void read_xbox_packets(usb_host_client_handle_t client, usb_device_handle_t device)
{
    esp_err_t err = usb_host_interface_claim(client, device, XBOX_USB_INTERFACE_NUMBER, XBOX_USB_ALTERNATE_SETTING);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Could not claim Xbox interface: %s", esp_err_to_name(err));
        return;
    }

    usb_transfer_t *input = NULL;
    usb_transfer_t *output = NULL;
    bool input_pending = false;
    bool output_pending = false;
    usb_transfer_t *probe = NULL;
    bool probe_pending = false;
    bool probe_started = false;
    bool have_report = false;
    xbox_report_t latest_report;
    uint32_t session = esp_random();
    uint32_t sequence = 0;
    bool arm_was_held = false;
    const TickType_t probe_period_ticks = pdMS_TO_TICKS(XBOX_USB_PROBE_PERIOD_MS);
    const TickType_t probe_deadline_ticks = pdMS_TO_TICKS(XBOX_USB_PROBE_DEADLINE_MS);
    TickType_t probe_started_at = xTaskGetTickCount();
    size_t command = 0;

    xbox_disconnected = false;
    active_xbox = device;

    err = usb_host_transfer_alloc(XBOX_USB_PACKET_SIZE_BYTES, 0, &input);
    if (err != ESP_OK) {
        goto cleanup;
    }

    err = usb_host_transfer_alloc(XBOX_USB_PACKET_SIZE_BYTES, 0, &output);
    if (err != ESP_OK) {
        goto cleanup;
    }

    const int status_transfer_size_bytes = sizeof(usb_setup_packet_t) + XBOX_USB_STATUS_RESPONSE_SIZE_BYTES;
    err = usb_host_transfer_alloc((size_t)status_transfer_size_bytes, 0, &probe);
    if (err != ESP_OK) {
        goto cleanup;
    }
    probe->device_handle = device;
    probe->bEndpointAddress = XBOX_USB_CONTROL_ENDPOINT;
    probe->num_bytes = status_transfer_size_bytes;
    probe->callback = xbox_transfer_done;
    probe->context = &probe_pending;
    usb_setup_packet_t *setup = (usb_setup_packet_t *)probe->data_buffer;
    USB_SETUP_PACKET_INIT_GET_STATUS(setup);

    input->device_handle = device;
    input->bEndpointAddress = XBOX_IN_EP;
    input->num_bytes = XBOX_USB_PACKET_SIZE_BYTES;
    input->callback = xbox_transfer_done;
    input->context = &input_pending;

    output->device_handle = device;
    output->bEndpointAddress = XBOX_OUT_EP;
    output->callback = xbox_transfer_done;
    output->context = &output_pending;

    err = usb_host_transfer_submit(input);
    input_pending = (err == ESP_OK);

    while (err == ESP_OK && !xbox_disconnected) {
        if (!output_pending && command < sizeof(startup_commands) / sizeof(startup_commands[0])) {

            output->num_bytes = GIP_HEADER_SIZE_BYTES + startup_commands[command][GIP_PAYLOAD_LENGTH_OFFSET];
            memcpy(output->data_buffer, startup_commands[command], output->num_bytes);

            err = usb_host_transfer_submit(output);
            if (err != ESP_OK) {
                break;
            }
            output_pending = true;
            ++command;
        }

        err = usb_host_client_handle_events(client, pdMS_TO_TICKS(XBOX_USB_CAPTURE_EVENT_WAIT_MS));
        if (err == ESP_ERR_TIMEOUT) {
            err = ESP_OK;
        }
        if (err != ESP_OK || xbox_disconnected) {
            break;
        }

        if (command > 0 && !output_pending && output->status != USB_TRANSFER_STATUS_COMPLETED) {
            ESP_LOGW(TAG, "Xbox startup command %u failed, status %d", (unsigned)command, (int)output->status);
            break;
        }

        if (!input_pending) {
            if (input->status != USB_TRANSFER_STATUS_COMPLETED) {
                ESP_LOGW(TAG, "Xbox In transfer failed, status %d", (int)input->status);
                break;
            }

            xbox_report_t report;
            if (xbox_report_decode(input->data_buffer, (size_t)input->actual_num_bytes, &report)) {
                const bool arm_held = (report.button_bits & XBOX_USB_ARM_BUTTON_MASK) == XBOX_USB_ARM_BUTTON_MASK;
                if (arm_was_held && !arm_held) {

                    session = esp_random();
                    sequence = 0;
                }
                arm_was_held = arm_held;
                latest_report = report;
                have_report = true;
            }

            err = usb_host_transfer_submit(input);
            input_pending = (err == ESP_OK);
        }

        if (err != ESP_OK) {
            break;
        }

        const TickType_t now = xTaskGetTickCount();
        const TickType_t age = now - probe_started_at;
        if (probe_started && !probe_pending) {
            probe_started = false;
            if (probe->status != USB_TRANSFER_STATUS_COMPLETED ||
                probe->actual_num_bytes != status_transfer_size_bytes || age >= probe_deadline_ticks) {
                ESP_LOGW(TAG, "Xbox USB supervision failed; reconnect the controller");
                break;
            }
            on_report(&latest_report, session, ++sequence);
        }

        if (have_report && !output_pending && command == sizeof(startup_commands) / sizeof(startup_commands[0]) &&
            !probe_pending && age >= probe_period_ticks) {
            err = usb_host_transfer_submit_control(client, probe);
            probe_pending = (err == ESP_OK);
            probe_started = probe_pending;
            probe_started_at = now;
        }
    }

cleanup:
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Xbox capture stopped: %s", esp_err_to_name(err));
    }

    if (input_pending) {
        ESP_ERROR_CHECK(usb_host_endpoint_halt(device, XBOX_IN_EP));
        ESP_ERROR_CHECK(usb_host_endpoint_flush(device, XBOX_IN_EP));
    }

    if (output_pending) {
        ESP_ERROR_CHECK(usb_host_endpoint_halt(device, XBOX_OUT_EP));
        ESP_ERROR_CHECK(usb_host_endpoint_flush(device, XBOX_OUT_EP));
    }

    while (input_pending || output_pending || probe_pending) {
        ESP_ERROR_CHECK(usb_host_client_handle_events(client, portMAX_DELAY));
    }

    ESP_ERROR_CHECK(usb_host_transfer_free(probe));
    ESP_ERROR_CHECK(usb_host_transfer_free(output));
    ESP_ERROR_CHECK(usb_host_transfer_free(input));
    XBOX_USB_CHECK(usb_host_interface_release(client, device, XBOX_USB_INTERFACE_NUMBER));
    active_xbox = NULL;
}

static void usb_client_task(void *arg)
{
    usb_host_client_handle_t client = arg;
    ESP_LOGI(TAG, "USB Host ready. Waiting for compatible controller.");

    while (true) {

        ESP_ERROR_CHECK(usb_host_client_handle_events(client, portMAX_DELAY));

        uint8_t address = pending_usb_address;
        pending_usb_address = 0;

        if (address == 0) {
            continue;
        }

        usb_device_handle_t device;
        esp_err_t err = usb_host_device_open(client, address, &device);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "Could not open USB device address %u: %s", (unsigned)address, esp_err_to_name(err));
            continue;
        }

        const usb_device_desc_t *descriptor;
        err = usb_host_get_device_descriptor(device, &descriptor);

        if (err == ESP_OK) {
            ESP_LOGI(
                TAG,
                "USB device connected at address %u: VID=0x%04X PID=0x%04X",
                (unsigned)address,
                (unsigned)descriptor->idVendor,
                (unsigned)descriptor->idProduct
            );

            if (descriptor->idVendor == XBOX_USB_VENDOR_ID && descriptor->idProduct == XBOX_USB_PRODUCT_ID) {
                read_xbox_packets(client, device);
            }
        } else {
            ESP_LOGW(TAG, "Could not read USB descriptor: %s", esp_err_to_name(err));
        }

        ESP_ERROR_CHECK(usb_host_device_close(client, device));
    }
}

static void usb_host_task(void *arg)
{
    usb_host_config_t host_config = {
        .skip_phy_setup = false,
        .intr_flags = ESP_INTR_FLAG_LEVEL1
    };

    ESP_ERROR_CHECK(usb_host_install(&host_config));

    const usb_host_client_config_t client_config = {
        .is_synchronous = false,
        .max_num_event_msg = XBOX_USB_CLIENT_EVENT_QUEUE_LENGTH,
        .async = {.client_event_callback = usb_client_event_cb}
    };

    usb_host_client_handle_t client;
    ESP_ERROR_CHECK(usb_host_client_register(&client_config, &client));

    BaseType_t result = xTaskCreate(
        usb_client_task,
        "usb_client_task",
        XBOX_USB_TASK_STACK_SIZE_BYTES,
        client,
        XBOX_USB_TASK_PRIORITY,
        NULL
    );

    ESP_ERROR_CHECK(result == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);

    while (true) {
        uint32_t event_flags = 0;

        esp_err_t err = usb_host_lib_handle_events(portMAX_DELAY, &event_flags);

        if (err != ESP_OK) {
            ESP_LOGE(TAG, "USB event error: %s", esp_err_to_name(err));
        }
    }
}

xbox_usb_config_t xbox_usb_get_config(void)
{
    return (xbox_usb_config_t) {
        .controller_name = "Xbox Series",
        .vendor_id = XBOX_USB_VENDOR_ID,
        .product_id = XBOX_USB_PRODUCT_ID,
        .nominal_update_rate_hz = 1000U / XBOX_USB_PROBE_PERIOD_MS,
        .supervision_deadline_ms = XBOX_USB_PROBE_DEADLINE_MS,
    };
}

bool xbox_usb_start(xbox_usb_report_callback_t callback)
{
    on_report = callback;

    BaseType_t result = xTaskCreate(
        usb_host_task,
        "usb_host_task",
        XBOX_USB_TASK_STACK_SIZE_BYTES,
        NULL,
        XBOX_USB_TASK_PRIORITY,
        NULL
    );

    return result == pdPASS;
}

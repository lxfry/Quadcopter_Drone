
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "driver/usb_serial_jtag.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"



enum {
    HEADER_SIZE = 4,                                // Expected header: 20 00 <sequence> 2C.
    PAYLOAD_SIZE = 0x2C,
    REPORT_SIZE = HEADER_SIZE + PAYLOAD_SIZE,
};


static uint16_t read_u16_le(const uint8_t *bytes) {
    return (uint16_t)(bytes[0] | (bytes[1] << 8));
}


static int read_stick_axis(const uint8_t *bytes) {
    int value = read_u16_le(bytes);
    return value >= 0x8000 ? value - 0x10000 : value;   // Interpret the field as a signed 16-bit two's-complement value.
}


static void print_report(const uint8_t *report)
{
    static const struct {
        const char *name;
        uint16_t mask;
    } 
    
    buttons[] = {
        {"A",      0x0010}, {"B",      0x0020},
        {"X",      0x0040}, {"Y",      0x0080},
        {"Menu",   0x0004}, {"View",   0x0008},
        {"Up",     0x0100}, {"Down",   0x0200},
        {"Left",   0x0400}, {"Right",  0x0800},
        {"LB",     0x1000}, {"RB",     0x2000},
        {"LClick", 0x4000}, {"RClick", 0x8000}
    };

    const uint16_t button_bits = read_u16_le(report + 4);

    char pressed[128] = {0};
    size_t used = 0;

    for (size_t i = 0; i < sizeof(buttons) / sizeof(buttons[0]); ++i) {
        if ((button_bits & buttons[i].mask) == 0) {
            continue;
        }

        int written = snprintf(
            pressed + used,
            sizeof(pressed) - used,
            "%s%s",
            used == 0 ? "" : ",",
            buttons[i].name
        );

        if (written < 0) {
            break;
        }

        if ((size_t)written >= sizeof(pressed) - used) {
            break;
        }

        used += (size_t)written;
    }

    printf(
        "Report=%u | LT=%u RT=%u | L=(%d,%d) R=(%d,%d) | Buttons=%s\n",
        (unsigned)report[2],
        (unsigned)read_u16_le(report + 6),
        (unsigned)read_u16_le(report + 8),
        read_stick_axis(report + 10),
        read_stick_axis(report + 12),
        read_stick_axis(report + 14),
        read_stick_axis(report + 16),
        pressed[0] != '\0' ? pressed : "none"
    );
}




void app_main(void)
{
    usb_serial_jtag_driver_config_t usb_config = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
    usb_config.rx_buffer_size = 1024;
    ESP_ERROR_CHECK(usb_serial_jtag_driver_install(&usb_config));

    printf("Waiting for 48-byte XBOX reports on native USB \n");

    uint8_t input[64];
    uint8_t report[REPORT_SIZE];
    size_t used = 0;

    for (;;) {
        int count = usb_serial_jtag_read_bytes(input, sizeof(input), pdMS_TO_TICKS(250));

        if (count == 0) {
            used = 0; // Discard any partial report when the USB read returns no bytes.
            continue;
        }

        for (int i = 0; i < count; ++i) {
            report[used++] = input[i];

            if (used == HEADER_SIZE && (report[0] != 0x20 || report[1] != 0x00 || report[3] != PAYLOAD_SIZE)) {
                memmove(report, report + 1, HEADER_SIZE - 1);                                                       // Keep the last three bytes to test the next possible header.
                --used;
            }

            if (used == REPORT_SIZE) {
                print_report(report);
                used = 0;
            }
        }
    }
}
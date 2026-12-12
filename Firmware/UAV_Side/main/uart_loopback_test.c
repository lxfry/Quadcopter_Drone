#include "uart_interface.h"

#include <stdio.h>

enum {
    LOOPBACK_PATTERN_SIZE = 8,
    LOOPBACK_TIMEOUT_MS = 250,
};

static void print_bytes(const char *label, const uint8_t *data, int count)
{
    printf("  %s (%d bytes):", label, count);
    if (count < 0) {
        printf(" error");
    } else if (count == 0) {
        printf(" none");
    }
    for (int i = 0; i < count; ++i) {
        printf(" %02X", (unsigned int)data[i]);
    }
    putchar('\n');
}

static bool run_pattern(uart_port_t port, const uint8_t *tx)
{
    // Reserve one extra byte so unexpected received data also fails the count check.
    uint8_t rx[LOOPBACK_PATTERN_SIZE + 1];
    const int written = uart_interface_write(port, tx, LOOPBACK_PATTERN_SIZE);
    const int received = uart_interface_read(port, rx, sizeof(rx), pdMS_TO_TICKS(LOOPBACK_TIMEOUT_MS));

    print_bytes("TX requested", tx, LOOPBACK_PATTERN_SIZE);
    printf("  TX accepted: %d bytes\n", written);
    print_bytes("RX", rx, received);

    if (written != LOOPBACK_PATTERN_SIZE || received != written) {
        puts("  FAIL: byte count mismatch or UART I/O error");
        return false;
    }
    for (size_t i = 0; i < LOOPBACK_PATTERN_SIZE; ++i) {
        if (tx[i] != rx[i]) {
            printf("  FAIL: byte %zu differs\n", i);
            return false;
        }
    }
    puts("  PASS");
    return true;
}

void app_main(void)
{
    static const uint8_t patterns[][LOOPBACK_PATTERN_SIZE] = {
        {0x00, 0xFF, 0x55, 0xAA, 0x01, 0x80, 0x7F, 0xFE},
        {0xFF, 0x00, 0x12, 0x34, 0xAB, 0xCD, 0x5A, 0xA5},
    };
    const uart_interface_config_t config = {
        .port = UART_NUM_1,
        .tx_gpio = 17,
        .rx_gpio = 16,
        .baud_rate = 420000,
    };

    printf("UART1 hardware loopback: GPIO%d TX -> GPIO%d RX, %d baud, 8N1\n",
           config.tx_gpio, config.rx_gpio, config.baud_rate);
    esp_err_t err = uart_interface_init(&config);
    if (err != ESP_OK) {
        printf("UART loopback: FAIL (initialization: %s)\n", esp_err_to_name(err));
        return;
    }

    bool passed = true;
    for (size_t i = 0; i < sizeof(patterns) / sizeof(patterns[0]); ++i) {
        printf("Pattern %zu\n", i + 1);
        if (!run_pattern(config.port, patterns[i])) {
            passed = false;
        }
    }

    err = uart_interface_deinit(config.port);
    if (err != ESP_OK) {
        printf("UART loopback: FAIL (deinitialization: %s)\n", esp_err_to_name(err));
        return;
    }
    printf("UART loopback: %s\n", passed ? "PASS" : "FAIL");
}

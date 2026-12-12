#ifndef UART_INTERFACE_H
#define UART_INTERFACE_H

#include <stddef.h>
#include <stdint.h>

#include "driver/uart.h"
#include "freertos/queue.h"

/** Port and pin settings for a non-inverted 8N1 UART. */
typedef struct {
    uart_port_t port;  /**< ESP-IDF UART port. Use a port dedicated to this module. */
    int tx_gpio;       /**< Output-capable TX GPIO number. */
    int rx_gpio;       /**< RX GPIO number, distinct from TX. */
    int baud_rate;     /**< Line speed in bits per second. */
} uart_interface_config_t;

/**
 * Install and configure a UART driver. Call from task context and serialize
 * initialization and deinitialization with all access to the same port.
 *
 * @param config UART settings. The module does not retain this pointer.
 * @return ESP_OK on success, ESP_ERR_INVALID_ARG for invalid settings,
 *         ESP_ERR_INVALID_STATE if a driver is already installed, or a driver error.
 */
esp_err_t uart_interface_init(const uart_interface_config_t *config);

/**
 * Initialize a UART as in uart_interface_init() and enable its ESP-IDF event queue.
 *
 * @param config UART settings.
 * @param event_queue_length Maximum number of queued uart_event_t entries. Must be positive.
 * @param event_queue Output handle. Set to NULL on failure. On success, consume events
 *        from this driver-owned queue and stop accessing it before deinitializing the port.
 * @return Same results as uart_interface_init(), with ESP_ERR_INVALID_ARG also returned
 *         for invalid queue arguments.
 */
esp_err_t uart_interface_init_with_events(const uart_interface_config_t *config,
                                         int event_queue_length, QueueHandle_t *event_queue);

/**
 * Write bytes from task context. May block while waiting for TX FIFO space.
 *
 * @param port Port initialized by uart_interface_init().
 * @param data Source buffer with at least size bytes. NULL is allowed for size zero.
 * @param size Number of bytes to write, at most INT_MAX.
 * @return Number of bytes accepted, or -1 on invalid input, an uninitialized port,
 *         or a driver error. A short count leaves the remaining bytes to the caller.
 *         Accepted bytes may still be in the hardware FIFO or on the wire.
 */
int uart_interface_write(uart_port_t port, const uint8_t *data, size_t size);

/**
 * Read bytes from task context.
 *
 * @param port Port initialized by uart_interface_init().
 * @param data Destination buffer with room for size bytes. NULL is allowed for size zero.
 * @param size Maximum number of bytes to read, at most INT_MAX.
 * @param timeout_ticks ESP-IDF wait in FreeRTOS ticks. Use 0 to poll or portMAX_DELAY
 *        to wait indefinitely. The driver can apply the wait again between chunks.
 * @return Number of bytes read, which may be less than size. Zero means no bytes
 *         were read. Returns -1 on invalid input, an uninitialized port, or a driver error.
 */
int uart_interface_read(uart_port_t port, uint8_t *data, size_t size, TickType_t timeout_ticks);

/**
 * Delete the driver from task context once reads, writes and event queue access have stopped.
 * Wait for TX completion first if pending bytes must reach the wire.
 *
 * @param port Port initialized by uart_interface_init().
 * @return ESP_OK on success, ESP_ERR_INVALID_ARG for an invalid port,
 *         ESP_ERR_INVALID_STATE for a port this module did not initialize, or a driver error.
 */
esp_err_t uart_interface_deinit(uart_port_t port);

#endif // UART_INTERFACE_H

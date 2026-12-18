#include "uart_interface.h"

#include <limits.h>

#include "driver/gpio.h"
#include "soc/uart_reg.h"

enum {
    UART_INTERFACE_RX_BUFFER_SIZE = 1024,
};

static bool initialized_ports[UART_NUM_MAX];

static bool is_valid_port(uart_port_t port)
{
    return (unsigned int)port < UART_NUM_MAX;
}

static esp_err_t init_uart(const uart_interface_config_t *config, int event_queue_length,
                           QueueHandle_t *event_queue)
{
    if (config == NULL || !is_valid_port(config->port) || config->baud_rate <= 0 ||
        config->baud_rate > UART_BITRATE_MAX || !GPIO_IS_VALID_OUTPUT_GPIO(config->tx_gpio) ||
        !GPIO_IS_VALID_GPIO(config->rx_gpio) || config->tx_gpio == config->rx_gpio) {
        return ESP_ERR_INVALID_ARG;
    }

    const uart_port_t port = config->port;
    if (initialized_ports[port] || uart_is_driver_installed(port)) {
        return ESP_ERR_INVALID_STATE;
    }

    // Buffer RX in the driver and write directly to the hardware TX FIFO.
    QueueHandle_t driver_queue = NULL;
    esp_err_t err = uart_driver_install(port, UART_INTERFACE_RX_BUFFER_SIZE, 0, event_queue_length,
                                       event_queue != NULL ? &driver_queue : NULL, 0);
    if (err != ESP_OK) {
        return err;
    }

    const uart_config_t uart_config = {
        .baud_rate = config->baud_rate,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };

    err = uart_param_config(port, &uart_config);
    if (err == ESP_OK) {
        err = uart_set_mode(port, UART_MODE_UART);
    }
    if (err == ESP_OK) {
        err = uart_set_line_inverse(port, UART_SIGNAL_INV_DISABLE);
    }
    if (err == ESP_OK) {
        err = uart_set_sw_flow_ctrl(port, false, 0, 0);
    }
    if (err == ESP_OK && event_queue != NULL) {
        // The ESP-IDF driver handles framing errors but omits them from its default mask.
        err = uart_enable_intr_mask(port, UART_FRM_ERR_INT_ENA_M);
    }
    if (err == ESP_OK) {
        err = uart_set_pin(port, config->tx_gpio, config->rx_gpio, UART_PIN_NO_CHANGE,
                           UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    }
    if (err != ESP_OK) {
        uart_driver_delete(port);
        return err;
    }

    initialized_ports[port] = true;
    if (event_queue != NULL) {
        *event_queue = driver_queue;
    }
    return ESP_OK;
}

esp_err_t uart_interface_init(const uart_interface_config_t *config)
{
    return init_uart(config, 0, NULL);
}

esp_err_t uart_interface_init_with_events(const uart_interface_config_t *config,
                                          int event_queue_length, QueueHandle_t *event_queue)
{
    if (event_queue == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    *event_queue = NULL;
    if (event_queue_length <= 0) {
        return ESP_ERR_INVALID_ARG;
    }
    return init_uart(config, event_queue_length, event_queue);
}

int uart_interface_write(uart_port_t port, const uint8_t *data, size_t size)
{
    if (!is_valid_port(port) || !initialized_ports[port] || size > INT_MAX ||
        (data == NULL && size != 0)) {
        return -1;
    }
    if (size == 0) {
        return 0;
    }
    return uart_write_bytes(port, data, size);
}

int uart_interface_read(uart_port_t port, uint8_t *data, size_t size, TickType_t timeout_ticks)
{
    if (!is_valid_port(port) || !initialized_ports[port] || size > INT_MAX ||
        (data == NULL && size != 0)) {
        return -1;
    }
    if (size == 0) {
        return 0;
    }
    return uart_read_bytes(port, data, (uint32_t)size, timeout_ticks);
}

esp_err_t uart_interface_deinit(uart_port_t port)
{
    if (!is_valid_port(port)) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!initialized_ports[port]) {
        return ESP_ERR_INVALID_STATE;
    }

    const esp_err_t err = uart_driver_delete(port);
    if (err == ESP_OK) {
        initialized_ports[port] = false;
    }
    return err;
}

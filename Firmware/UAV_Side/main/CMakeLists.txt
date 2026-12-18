# Combined controller application for an electrically isolated bench.
idf_component_register(
    SRCS
        main.c
        receiver_runtime.c
        receiver_control.c
        controller_input.c
        controller_axes.c
        input_calibration.c
        controller_link.c
        throttle_control.c
        crsf.c
        uart_interface.c
    PRIV_INCLUDE_DIRS "."
    PRIV_REQUIRES
        esp_driver_gpio
        esp_driver_ledc
        esp_driver_uart
        esp_hw_support
        esp_wifi
        esp_event
        esp_netif
        esp_timer
        nvs_flash
        freertos
)

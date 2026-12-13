option(UAV_UART_LOOPBACK_TEST "Build the standalone UART hardware loopback app" OFF)
option(UAV_CRSF_LOOPBACK_TEST "Build the standalone CRSF hardware integration test" OFF)
option(UAV_CRSF_TELEMETRY_TEST "Build the receive-only CRSF telemetry diagnostic app" OFF)
option(UAV_AUX5_BENCH_HOLD "Hold the last valid AUX5 sample for USB bench use only, unsuitable for powered propulsion" OFF)

if(UAV_AUX5_BENCH_HOLD AND (UAV_UART_LOOPBACK_TEST OR UAV_CRSF_LOOPBACK_TEST OR UAV_CRSF_TELEMETRY_TEST))
    message(FATAL_ERROR "UAV_AUX5_BENCH_HOLD requires the ESP-NOW receiver application")
endif()

if((UAV_UART_LOOPBACK_TEST AND UAV_CRSF_LOOPBACK_TEST) OR
   (UAV_CRSF_TELEMETRY_TEST AND (UAV_UART_LOOPBACK_TEST OR UAV_CRSF_LOOPBACK_TEST)))
    message(FATAL_ERROR "Select only one diagnostic application per build directory")
endif()

if(UAV_CRSF_TELEMETRY_TEST)
    set(app_main_source "crsf_telemetry_test.c")
    set(app_support_sources "crsf_telemetry_supervision.c")
elseif(UAV_CRSF_LOOPBACK_TEST)
    set(app_main_source "crsf_loopback_test.c")
elseif(UAV_UART_LOOPBACK_TEST)
    set(app_main_source "uart_loopback_test.c")
else()
    set(app_main_source "main.c")
endif()

idf_component_register(
    SRCS
        "${app_main_source}"
        ${app_support_sources}
        "crsf.c"
        "uart_interface.c"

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

if(UAV_AUX5_BENCH_HOLD)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE UAV_AUX5_BENCH_HOLD=1)
endif()

option(UAV_UART_LOOPBACK_TEST "Build the standalone UART hardware loopback app" OFF)
option(UAV_CRSF_LOOPBACK_TEST "Build the standalone CRSF hardware integration test" OFF)
option(UAV_CRSF_TELEMETRY_TEST "Build the receive-only CRSF telemetry diagnostic app" OFF)
option(UAV_AUX5_BENCH_HOLD "Hold the last valid AUX5 sample for USB bench use only, unsuitable for powered propulsion" OFF)
option(UAV_CONTROLLER_INPUT_DIAGNOSTIC "Build the console-only Xbox input diagnostic" OFF)
option(UAV_CRSF_JOYSTICK_DIAGNOSTIC "Build the non-arming CRSF joystick bench diagnostic" OFF)
option(UAV_COMBINED_CONTROLLER_DIAGNOSTIC "Build the combined CRSF controller bench diagnostic" OFF)
option(UAV_CONTROLLER_QUALIFICATION "Build the interlocked Xbox receiver for input qualification" OFF)
option(UAV_OPERATIONAL_THROTTLE "Build the supervised AETR throttle receiver" OFF)
set(UAV_XBOX_TX_MAC "" CACHE STRING "Xbox transmitter station MAC for supervised throttle or CRSF controller diagnostics")

if(UAV_COMBINED_CONTROLLER_DIAGNOSTIC AND UAV_CONTROLLER_QUALIFICATION)
    message(FATAL_ERROR "Select either the combined diagnostic or controller qualification")
endif()

if((UAV_COMBINED_CONTROLLER_DIAGNOSTIC OR UAV_CONTROLLER_QUALIFICATION) AND
   (UAV_CRSF_JOYSTICK_DIAGNOSTIC OR UAV_CONTROLLER_INPUT_DIAGNOSTIC OR UAV_OPERATIONAL_THROTTLE OR
    UAV_AUX5_BENCH_HOLD OR UAV_UART_LOOPBACK_TEST OR UAV_CRSF_LOOPBACK_TEST OR UAV_CRSF_TELEMETRY_TEST))
    message(FATAL_ERROR "The combined diagnostic and controller qualification are standalone modes")
endif()

if(UAV_CRSF_JOYSTICK_DIAGNOSTIC AND
   (UAV_CONTROLLER_INPUT_DIAGNOSTIC OR UAV_OPERATIONAL_THROTTLE OR UAV_AUX5_BENCH_HOLD OR
    UAV_UART_LOOPBACK_TEST OR UAV_CRSF_LOOPBACK_TEST OR UAV_CRSF_TELEMETRY_TEST))
    message(FATAL_ERROR "UAV_CRSF_JOYSTICK_DIAGNOSTIC must be built by itself")
endif()

if(UAV_CONTROLLER_INPUT_DIAGNOSTIC AND
   (UAV_OPERATIONAL_THROTTLE OR UAV_AUX5_BENCH_HOLD OR UAV_UART_LOOPBACK_TEST OR
    UAV_CRSF_LOOPBACK_TEST OR UAV_CRSF_TELEMETRY_TEST))
    message(FATAL_ERROR "UAV_CONTROLLER_INPUT_DIAGNOSTIC must be built by itself")
endif()

if(UAV_OPERATIONAL_THROTTLE)
    if(UAV_AUX5_BENCH_HOLD OR UAV_UART_LOOPBACK_TEST OR UAV_CRSF_LOOPBACK_TEST OR UAV_CRSF_TELEMETRY_TEST)
        message(FATAL_ERROR "UAV_OPERATIONAL_THROTTLE requires the receiver without bench hold or diagnostics")
    endif()
endif()

if(UAV_OPERATIONAL_THROTTLE OR UAV_CRSF_JOYSTICK_DIAGNOSTIC OR UAV_COMBINED_CONTROLLER_DIAGNOSTIC OR
   UAV_CONTROLLER_QUALIFICATION)
    if(NOT UAV_XBOX_TX_MAC MATCHES "^[0-9A-Fa-f][0-9A-Fa-f](:[0-9A-Fa-f][0-9A-Fa-f])(:[0-9A-Fa-f][0-9A-Fa-f])(:[0-9A-Fa-f][0-9A-Fa-f])(:[0-9A-Fa-f][0-9A-Fa-f])(:[0-9A-Fa-f][0-9A-Fa-f])$")
        message(FATAL_ERROR "Set UAV_XBOX_TX_MAC to the transmitter station MAC (XX:XX:XX:XX:XX:XX)")
    endif()
endif()

if(UAV_AUX5_BENCH_HOLD AND (UAV_UART_LOOPBACK_TEST OR UAV_CRSF_LOOPBACK_TEST OR UAV_CRSF_TELEMETRY_TEST))
    message(FATAL_ERROR "UAV_AUX5_BENCH_HOLD requires the ESP-NOW receiver application")
endif()

if((UAV_UART_LOOPBACK_TEST AND UAV_CRSF_LOOPBACK_TEST) OR
   (UAV_CRSF_TELEMETRY_TEST AND (UAV_UART_LOOPBACK_TEST OR UAV_CRSF_LOOPBACK_TEST)))
    message(FATAL_ERROR "Select only one diagnostic application per build directory")
endif()

set(app_transport_sources "crsf.c" "uart_interface.c")
if(UAV_COMBINED_CONTROLLER_DIAGNOSTIC OR UAV_CONTROLLER_QUALIFICATION)
    set(app_main_source "controller_bench_diagnostic.c")
    set(app_support_sources
        "controller_bench.c"
        "controller_input.c"
        "controller_axes.c"
        "input_calibration.c"
        "controller_link.c"
        "throttle_control.c"
    )
elseif(UAV_CRSF_JOYSTICK_DIAGNOSTIC)
    set(app_main_source "crsf_joystick_diagnostic.c")
    set(app_support_sources "crsf_joystick.c" "controller_input.c" "input_calibration.c")
elseif(UAV_CONTROLLER_INPUT_DIAGNOSTIC)
    set(app_main_source "controller_input_diagnostic.c")
    set(app_support_sources "controller_input.c" "input_calibration.c")
    set(app_transport_sources "")
elseif(UAV_CRSF_TELEMETRY_TEST)
    set(app_main_source "crsf_telemetry_test.c")
    set(app_support_sources "crsf_telemetry_supervision.c")
elseif(UAV_CRSF_LOOPBACK_TEST)
    set(app_main_source "crsf_loopback_test.c")
elseif(UAV_UART_LOOPBACK_TEST)
    set(app_main_source "uart_loopback_test.c")
else()
    set(app_main_source "main.c")
    if(UAV_OPERATIONAL_THROTTLE)
        set(app_support_sources "throttle_control.c")
    endif()
endif()

idf_component_register(
    SRCS
        "${app_main_source}"
        ${app_support_sources}
        ${app_transport_sources}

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

if(UAV_OPERATIONAL_THROTTLE)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE
        UAV_OPERATIONAL_THROTTLE=1 UAV_XBOX_TX_MAC="${UAV_XBOX_TX_MAC}")
endif()

if(UAV_CRSF_JOYSTICK_DIAGNOSTIC OR UAV_COMBINED_CONTROLLER_DIAGNOSTIC OR UAV_CONTROLLER_QUALIFICATION)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE UAV_XBOX_TX_MAC="${UAV_XBOX_TX_MAC}")
endif()

if(UAV_CONTROLLER_QUALIFICATION)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE UAV_CONTROLLER_QUALIFICATION=1)
endif()

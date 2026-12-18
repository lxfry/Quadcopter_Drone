set(shared_dir "${CMAKE_CURRENT_LIST_DIR}/../../../main")
set(transport_sources "${shared_dir}/crsf.c" "${shared_dir}/uart_interface.c")

if(UAV_DIAG_PROFILE STREQUAL "xbox-input")
    set(app_sources controller_input_diagnostic.c
        "${shared_dir}/controller_input.c" "${shared_dir}/input_calibration.c")
    set(transport_sources "")
elseif(UAV_DIAG_PROFILE STREQUAL "uart-loopback")
    set(app_sources uart_loopback_test.c)
elseif(UAV_DIAG_PROFILE STREQUAL "crsf-loopback")
    set(app_sources crsf_loopback_test.c)
elseif(UAV_DIAG_PROFILE STREQUAL "crsf-telemetry")
    set(app_sources crsf_telemetry_test.c crsf_telemetry_supervision.c)
elseif(UAV_DIAG_PROFILE STREQUAL "crsf-joystick")
    set(app_sources crsf_joystick_diagnostic.c
        "${shared_dir}/crsf_joystick.c" "${shared_dir}/controller_input.c" "${shared_dir}/input_calibration.c")
elseif(UAV_DIAG_PROFILE STREQUAL "controller-qualification")
    set(app_sources
        controller_qualification.c
        "${shared_dir}/receiver_runtime.c"
        "${shared_dir}/receiver_control.c"
        "${shared_dir}/controller_input.c"
        "${shared_dir}/controller_axes.c"
        "${shared_dir}/input_calibration.c"
        "${shared_dir}/controller_link.c"
        "${shared_dir}/throttle_control.c"
    )
endif()

idf_component_register(
    SRCS ${app_sources} ${transport_sources}
    PRIV_INCLUDE_DIRS "." "${shared_dir}"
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

if(UAV_DIAG_PROFILE STREQUAL "crsf-joystick" OR UAV_DIAG_PROFILE STREQUAL "controller-qualification")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE UAV_XBOX_TX_MAC="${UAV_XBOX_TX_MAC}")
endif()

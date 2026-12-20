set(shared_dir "${CMAKE_CURRENT_LIST_DIR}/../../../main")
idf_build_get_property(UAV_DIAG_PROFILE UAV_DIAG_PROFILE)

if(UAV_DIAG_PROFILE STREQUAL "xbox-input")
    set(app_sources
        controller_input_diagnostic.c
        "${shared_dir}/controller_input.c"
        "${shared_dir}/axis_processing.c"
    )
    set(app_requires esp_wifi esp_event esp_netif esp_timer nvs_flash)
elseif(UAV_DIAG_PROFILE STREQUAL "serial-loopback")
    set(app_sources
        serial_loopback_test.c
        "${shared_dir}/crsf.c"
        "${shared_dir}/uart_interface.c"
    )
    set(app_requires esp_driver_gpio esp_driver_uart)
elseif(UAV_DIAG_PROFILE STREQUAL "crsf-telemetry")
    set(app_sources
        crsf_telemetry_test.c
        crsf_telemetry_supervision.c
        "${shared_dir}/crsf.c"
        "${shared_dir}/uart_interface.c"
    )
    set(app_requires esp_driver_gpio esp_driver_uart esp_timer)
elseif(UAV_DIAG_PROFILE STREQUAL "controller-qualification")
    set(app_sources
        controller_qualification.c
        "${shared_dir}/receiver_runtime.c"
        "${shared_dir}/receiver_control.c"
        "${shared_dir}/controller_input.c"
        "${shared_dir}/axis_processing.c"
        "${shared_dir}/controller_link.c"
        "${shared_dir}/throttle_control.c"
        "${shared_dir}/crsf.c"
        "${shared_dir}/uart_interface.c"
    )
    set(app_requires
        esp_driver_gpio
        esp_driver_ledc
        esp_driver_uart
        esp_wifi
        esp_event
        esp_netif
        esp_timer
        nvs_flash
    )
endif()

idf_component_register(
    SRCS ${app_sources}
    PRIV_INCLUDE_DIRS "." "${shared_dir}"
    PRIV_REQUIRES ${app_requires}
)

if(UAV_DIAG_PROFILE STREQUAL "controller-qualification")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE UAV_XBOX_TX_MAC="${UAV_XBOX_TX_MAC}")
endif()

cmake_minimum_required(VERSION 3.22)

get_cmake_property(cache_entries CACHE_VARIABLES)
foreach(entry IN LISTS cache_entries)
    if(entry MATCHES "^UAV_" AND NOT entry STREQUAL "UAV_DIAG_PROFILE" AND NOT entry STREQUAL "UAV_XBOX_TX_MAC")
        message(FATAL_ERROR "Unsupported UAV build setting '${entry}'. Use a fresh build directory and select UAV_DIAG_PROFILE.")
    endif()
endforeach()

set(UAV_DIAG_PROFILE "" CACHE STRING "UAV standalone diagnostic profile")
set(UAV_XBOX_TX_MAC "" CACHE STRING "Xbox transmitter station MAC for the joystick or qualification diagnostic")

# Validate cache selections before ESP-IDF scans component requirements.
set(diag_profiles xbox-input uart-loopback crsf-loopback crsf-telemetry crsf-joystick controller-qualification)
set_property(CACHE UAV_DIAG_PROFILE PROPERTY STRINGS ${diag_profiles})
if(NOT UAV_DIAG_PROFILE IN_LIST diag_profiles)
    list(JOIN diag_profiles ", " valid_profiles)
    message(FATAL_ERROR "Set UAV_DIAG_PROFILE to one of: ${valid_profiles}")
endif()

if(UAV_DIAG_PROFILE STREQUAL "crsf-joystick" OR UAV_DIAG_PROFILE STREQUAL "controller-qualification")
    set(mac_octet "[0-9A-Fa-f][0-9A-Fa-f]")
    if(NOT UAV_XBOX_TX_MAC MATCHES "^${mac_octet}:${mac_octet}:${mac_octet}:${mac_octet}:${mac_octet}:${mac_octet}$")
        message(FATAL_ERROR "Set UAV_XBOX_TX_MAC to the transmitter station MAC (XX:XX:XX:XX:XX:XX) for ${UAV_DIAG_PROFILE}")
    endif()
endif()

# Seed a per-build config from the receiver settings unless one was supplied.
if(NOT DEFINED SDKCONFIG)
    set(SDKCONFIG "${CMAKE_BINARY_DIR}/sdkconfig")
    if(NOT EXISTS "${SDKCONFIG}")
        configure_file("${CMAKE_CURRENT_LIST_DIR}/../../sdkconfig" "${SDKCONFIG}" COPYONLY)
    endif()
endif()

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(uav_diagnostics)

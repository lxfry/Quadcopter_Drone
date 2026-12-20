cmake_minimum_required(VERSION 3.22)
project(uav_host_tests LANGUAGES C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

if(NOT CMAKE_C_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
    message(FATAL_ERROR "Use a native GCC or Clang toolchain for the UAV host tests.")
endif()

enable_testing()

set(firmware_dir "${CMAKE_CURRENT_SOURCE_DIR}/../main")
set(diagnostic_dir "${CMAKE_CURRENT_SOURCE_DIR}/../apps/diagnostics/main")
set(test_support_dir "${CMAKE_CURRENT_SOURCE_DIR}/support")

function(add_uav_host_test name)
    add_executable(${name} "${name}.c" ${ARGN})
    target_include_directories(${name} PRIVATE "${firmware_dir}")
    target_compile_options(${name} PRIVATE -Wall -Wextra -Wconversion -pedantic -Werror -UNDEBUG)
    add_test(NAME ${name} COMMAND ${name})
endfunction()

add_uav_host_test(test_controller_input
    "${firmware_dir}/controller_input.c"
)
add_uav_host_test(test_controller_integration
    "${firmware_dir}/controller_input.c"
    "${test_support_dir}/crsf_joystick.c"
    "${firmware_dir}/throttle_control.c"
    "${firmware_dir}/crsf.c"
    "${firmware_dir}/controller_link.c"
    "${firmware_dir}/axis_processing.c"
    "${firmware_dir}/receiver_control.c"
)
target_include_directories(test_controller_integration PRIVATE "${test_support_dir}")

add_uav_host_test(test_crsf
    "${firmware_dir}/crsf.c"
)

add_uav_host_test(test_crsf_telemetry_supervision
    "${diagnostic_dir}/crsf_telemetry_supervision.c"
)
target_include_directories(test_crsf_telemetry_supervision PRIVATE "${diagnostic_dir}")

add_uav_host_test(test_crsf_joystick
    "${test_support_dir}/crsf_joystick.c"
    "${firmware_dir}/controller_input.c"
    "${firmware_dir}/axis_processing.c"
    "${firmware_dir}/crsf.c"
)
target_include_directories(test_crsf_joystick PRIVATE "${test_support_dir}")

add_uav_host_test(test_axis_processing
    "${firmware_dir}/axis_processing.c"
)
add_uav_host_test(test_throttle_control
    "${firmware_dir}/throttle_control.c"
)

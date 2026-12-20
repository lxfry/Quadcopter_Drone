cmake_minimum_required(VERSION 3.22)
project(xbox_controller_host_tests LANGUAGES C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

if(CMAKE_CROSSCOMPILING OR NOT CMAKE_C_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
    message(FATAL_ERROR "Use a native GCC or Clang toolchain for the Xbox controller host tests.")
endif()

enable_testing()

set(transmitter_dir "${CMAKE_CURRENT_SOURCE_DIR}/../main")
set(receiver_dir "${CMAKE_CURRENT_SOURCE_DIR}/../../UAV_Side/main")

function(add_xbox_host_test name)
    add_executable(${name} "${name}.c" ${ARGN})
    target_include_directories(${name} PRIVATE "${transmitter_dir}")
    target_compile_options(${name} PRIVATE -Wall -Wextra -Wconversion -Wformat=2 -pedantic -Werror -UNDEBUG)
    add_test(NAME ${name} COMMAND ${name})
endfunction()

add_xbox_host_test(test_xbox_report
    "${transmitter_dir}/xbox_report.c"
)

add_xbox_host_test(test_controller_message
    "${transmitter_dir}/controller_message.c"
)

add_xbox_host_test(test_controller_integration
    "${transmitter_dir}/xbox_report.c"
    "${transmitter_dir}/controller_message.c"
    "${receiver_dir}/controller_input.c"
)
target_include_directories(test_controller_integration PRIVATE "${receiver_dir}")

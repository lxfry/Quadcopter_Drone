cmake_minimum_required(VERSION 3.22)

get_cmake_property(cache_entries CACHE_VARIABLES)
foreach(entry IN LISTS cache_entries)
    if(entry MATCHES "^UAV_")
        message(FATAL_ERROR
            "Unsupported UAV build setting '${entry}'. Use a fresh build directory. This project builds the isolated-bench controller. Standalone diagnostics are in apps/diagnostics."
        )
    endif()
endforeach()

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(uav_side)

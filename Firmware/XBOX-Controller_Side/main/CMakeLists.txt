option(UAV_XBOX_SUPERVISED "Send periodic Xbox updates backed by a USB liveness check" OFF)

idf_component_register(SRCS "main.c")

if(UAV_XBOX_SUPERVISED)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE UAV_XBOX_SUPERVISED=1)
endif()

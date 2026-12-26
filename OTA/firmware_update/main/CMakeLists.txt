set(app_components firmware_update console)
if(SWAP_BOARD_ROLE STREQUAL "anchor" AND SWAP_VARIANT STREQUAL "A")
    list(APPEND app_components ota_transport)
endif()

idf_component_register(SRCS "app_main.cpp" REQUIRES ${app_components})

if(SWAP_BOARD_ROLE STREQUAL "anchor" AND SWAP_VARIANT STREQUAL "A")
    target_link_libraries(${COMPONENT_LIB} PRIVATE idf::ota_transport)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE ENABLE_OTA_TRANSPORT=1)
endif()

target_compile_features(${COMPONENT_LIB} PRIVATE cxx_std_17)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Werror)

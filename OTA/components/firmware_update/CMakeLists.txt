set(update_requirements boot_swap_port esp_app_format bootloader_support esp_partition
    spi_flash esp_security log console esp_system utils)

if(SWAP_BOARD_ROLE STREQUAL "anchor")
    list(APPEND update_requirements pi_uart)
endif()
if(SWAP_BOARD_ROLE STREQUAL "anchor" AND SWAP_VARIANT STREQUAL "B")
    list(APPEND update_requirements anchor_trial board ranging uwb dw3000)
endif()

idf_component_register(SRCS "src/firmware_update.cpp"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES ${update_requirements})

file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated")
configure_file("${CMAKE_CURRENT_LIST_DIR}/include/firmware_update_config.h.in"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/firmware_update_config.h" @ONLY)
target_include_directories(${COMPONENT_LIB} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_compile_features(${COMPONENT_LIB} PRIVATE cxx_std_17)
if(OTA_NO_SWAP)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE OTA_NO_SWAP=1)
endif()
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Werror)

if(SWAP_BOARD_ROLE STREQUAL "anchor")
    target_link_libraries(${COMPONENT_LIB} PRIVATE idf::pi_uart)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE ENABLE_PI_STATUS=1)
endif()
if(SWAP_BOARD_ROLE STREQUAL "anchor" AND SWAP_VARIANT STREQUAL "A")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE ENABLE_OTA_PROBE=1)
endif()
if(SWAP_BOARD_ROLE STREQUAL "anchor" AND SWAP_VARIANT STREQUAL "B")
    target_link_libraries(${COMPONENT_LIB} PRIVATE idf::anchor_trial)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE ENABLE_ANCHOR_RADIO=1)
endif()

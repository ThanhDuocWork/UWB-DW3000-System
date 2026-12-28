set(transport_sources "src/ota_probe.cpp" "src/ota_fetch.cpp")
if(OTA_NO_SWAP)
    list(APPEND transport_sources "src/ota_download.cpp" "src/ota_http.cpp" "src/manifest.cpp")
endif()
# IDF discovers component dependencies before project options are available.
if(OTA_NO_SWAP OR CMAKE_BUILD_EARLY_EXPANSION)
    set(download_dependencies json http_parser lwip esp_timer)
endif()
idf_component_register(SRCS ${transport_sources}
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "src" "../../firmware_update/main"
    REQUIRES firmware_update boot_swap_port pi_uart
    PRIV_REQUIRES bootloader_support esp_app_format console esp_http_client log esp_partition
                   esp_wifi esp_netif esp_event freertos nvs_flash mbedtls utils ${download_dependencies})

target_compile_features(${COMPONENT_LIB} PRIVATE cxx_std_17)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Werror)

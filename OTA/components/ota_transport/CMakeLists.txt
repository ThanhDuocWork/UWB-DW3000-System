idf_component_register(SRCS "src/ota_probe.cpp" "src/ota_fetch.cpp"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "src" "../../firmware_update/main"
    REQUIRES firmware_update boot_swap_port
    PRIV_REQUIRES bootloader_support esp_app_format console esp_http_client log esp_partition
                   esp_wifi esp_netif esp_event freertos nvs_flash mbedtls utils)

target_compile_features(${COMPONENT_LIB} PRIVATE cxx_std_17)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Werror)

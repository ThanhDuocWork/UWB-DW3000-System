idf_component_register(SRCS "src/pi_status_uart.cpp"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES esp_driver_uart esp_app_format log freertos utils)

target_compile_features(${COMPONENT_LIB} PRIVATE cxx_std_17)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Werror)

option(PI_UART_DIAG "Send periodic UART2 test frames and log received bytes" OFF)
if(PI_UART_DIAG)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE PI_UART_DIAG=1)
endif()

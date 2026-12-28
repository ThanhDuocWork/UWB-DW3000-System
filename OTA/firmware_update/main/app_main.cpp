#include "firmware_update.h"

#ifdef ENABLE_OTA_TRANSPORT
#include "ota_transport.h"
#endif

#include "esp_console.h"
#ifdef OTA_NO_SWAP
#include "pi_status_uart.h"
#endif

extern "C" void app_main()
{
#ifdef OTA_NO_SWAP
    firmware_update::start(ota_download);
#else
    firmware_update::start();
#ifdef ENABLE_OTA_TRANSPORT
    ota_transport::register_commands();
#endif

    esp_console_repl_config_t repl_config = ESP_CONSOLE_REPL_CONFIG_DEFAULT();
    repl_config.prompt = "firmware-update>";
    repl_config.task_stack_size = 16384;
    esp_console_dev_uart_config_t uart_config = ESP_CONSOLE_DEV_UART_CONFIG_DEFAULT();
    esp_console_repl_t *repl = nullptr;
    ESP_ERROR_CHECK(esp_console_new_repl_uart(&uart_config, &repl_config, &repl));
    ESP_ERROR_CHECK(esp_console_start_repl(repl));
#endif
}

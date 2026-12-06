#include "pi_status_uart.h"
#include "pi_status_codec.h"
#include <atomic>
#include "driver/uart.h"
#include "esp_app_desc.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace pi_status {
namespace {
constexpr auto port = UART_NUM_2;
std::atomic<State> snapshot{State::Error};
void worker(void *)
{
    Decoder parser;
    uint8_t input[64], output[64];
    const auto *app = esp_app_get_description();
    for (;;) {
        int count = uart_read_bytes(port, input, sizeof(input), pdMS_TO_TICKS(100));
        if (count <= 0) { parser.reset(); continue; }
        for (int i = 0; i < count; ++i) parser.push(input[i], [&](uint8_t cmd, uint8_t reason) {
            uint8_t nack[] = {cmd, reason};
            size_t n = reason ? encode(output, 0xff, nack, sizeof(nack)) :
                status_frame(output, uint8_t(snapshot.load()), app->version,
                             strnlen(app->version, sizeof(app->version)));
            if (uart_write_bytes(port, output, n) != int(n))
                ESP_LOGW("pi_uart", "Incomplete UART2 response");
        });
    }
}
}
void publish(State state) { snapshot.store(state); }
void start(State initial)
{
    publish(initial);
    uart_config_t cfg{};
    cfg.baud_rate = 115200;
    cfg.data_bits = UART_DATA_8_BITS;
    cfg.parity = UART_PARITY_DISABLE;
    cfg.stop_bits = UART_STOP_BITS_1;
    cfg.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    cfg.source_clk = UART_SCLK_DEFAULT;
    auto err = uart_param_config(port, &cfg);
    if (err == ESP_OK) err = uart_set_pin(port, 26, 25, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    if (err == ESP_OK) err = uart_driver_install(port, 2048, 0, 0, nullptr, 0);
    if (err != ESP_OK) { ESP_LOGE("pi_uart", "UART2 init: %s", esp_err_to_name(err)); return; }
    if (xTaskCreate(worker, "pi_status", 4096, nullptr, 5, nullptr) != pdPASS) {
        uart_driver_delete(port);
        ESP_LOGE("pi_uart", "UART2 task failed");
        return;
    }
    ESP_LOGI("pi_uart", "GET_STATUS ready: UART2 TX=26 RX=25 115200 8N1");
}
}

#include "pi_status_uart.h"
#include "pi_status_codec.h"
#include <atomic>
#include "driver/uart.h"
#include "esp_app_desc.h"
#include "task_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace pi_status {
namespace {
constexpr auto port = UART_NUM_2;
constexpr int tx_gpio = 26;
constexpr int rx_gpio = 25;
constexpr int baud_rate = 115200;
std::atomic<State> snapshot{State::Error};
void worker(void *)
{
    Decoder parser;
    uint8_t input[64], output[64];
    const auto *app = esp_app_get_description();
    const size_t version_len = strnlen(app->version, sizeof(app->version));
    // Notify once at task startup, before handling any GET_STATUS requests.
    const auto boot_state = snapshot.load();
    const size_t boot_len = status_frame(output, uint8_t(boot_state), app->version, version_len,
                                         StatusKind::Notification);
    if (boot_len == 0) {
        TASK_LOGE("pi_uart", "Cannot encode boot status");
    } else {
        const int sent = uart_write_bytes(port, output, boot_len);
        if (sent != int(boot_len)) {
            TASK_LOGE("pi_uart", "Incomplete boot status TX cmd=0x71 driver=%d/%u", sent, unsigned(boot_len));
        } else {
            TASK_LOGI("pi_uart", "Boot TX cmd=0x71 state=%u driver=%d/%u",
                     unsigned(boot_state), sent, unsigned(boot_len));
        }
    }
    auto send_reply = [&](uint8_t cmd, uint8_t reason, const uint8_t *payload) {
        const size_t frame_len = reply_frame(output, cmd, reason, payload, uint8_t(snapshot.load()),
                                             app->version, version_len);
        const int written = uart_write_bytes(port, output, frame_len);
        TASK_LOGI("pi_uart", "RX cmd=0x%02X reason=%u; TX cmd=0x%02X driver=%d/%u",
                 unsigned(cmd), unsigned(reason), unsigned(output[2]), written, unsigned(frame_len));
        if (output[2] == 0xb1) {
            const auto result = output[header_bytes];
            const char *name = result == 2 ? "SAME_VERSION" : result == 3 ? "BAD_PARAM" : "UNKNOWN";
            TASK_LOGI("pi_uart", "OTA_TRIGGER result=%u (%s)", unsigned(result), name);
        } else if (output[2] == 0xb2) {
            TASK_LOGI("pi_uart", "GET_STATUS state=%u progress=%u%% err=%u version=%.32s",
                     unsigned(output[header_bytes]), unsigned(output[header_bytes + 1]),
                     unsigned(output[header_bytes + 2]), app->version);
        }
        if (written != int(frame_len)) TASK_LOGW("pi_uart", "Incomplete UART2 response");
    };
#ifdef PI_UART_DIAG
    TickType_t last_probe = xTaskGetTickCount();
    TASK_LOGW("pi_uart", "DIAG active: unsolicited B2 every second");
#endif
    for (;;) {
        int count = uart_read_bytes(port, input, sizeof(input), pdMS_TO_TICKS(100));
#ifdef PI_UART_DIAG
        const TickType_t now = xTaskGetTickCount();
        if (now - last_probe >= pdMS_TO_TICKS(1000)) {
            last_probe = now;
            static constexpr uint8_t probe[] = {
                0xaa, 0x55, 0xb2, 0x0e, 0, 0, 0, 0, 3, 'A', '.', '1',
                6, 'a', 'n', 'c', 'h', 'o', 'r', 0xd0, 0x8d
            };
            const int sent = uart_write_bytes(port, probe, sizeof(probe));
            TASK_LOGI("pi_uart", "DIAG probe TX driver=%d/%u", sent, unsigned(sizeof(probe)));
        }
        if (count > 0) ESP_LOG_BUFFER_HEX("pi_uart_rx", input, count);
#endif
        if (count <= 0) { parser.reset(); continue; }
        TASK_LOGD("pi_uart", "UART2 RX bytes=%d", count);
        for (int i = 0; i < count; ++i) parser.push(input[i], send_reply);
    }
}
}
void publish(State state) { snapshot.store(state); }
void start(State initial)
{
    publish(initial);
    uart_config_t cfg{};
    cfg.baud_rate = baud_rate;
    cfg.data_bits = UART_DATA_8_BITS;
    cfg.parity = UART_PARITY_DISABLE;
    cfg.stop_bits = UART_STOP_BITS_1;
    cfg.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    cfg.source_clk = UART_SCLK_DEFAULT;
    auto err = uart_param_config(port, &cfg);
    if (err == ESP_OK) err = uart_set_pin(port, tx_gpio, rx_gpio, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    if (err == ESP_OK) err = uart_driver_install(port, 2048, 0, 0, nullptr, 0);
    if (err != ESP_OK) { TASK_LOGE("pi_uart", "UART2 init: %s", esp_err_to_name(err)); return; }
    if (xTaskCreate(worker, "pi_status", 4096, nullptr, 5, nullptr) != pdPASS) {
        uart_driver_delete(port);
        TASK_LOGE("pi_uart", "UART2 task failed");
        return;
    }
    TASK_LOGI("pi_uart", "GET_STATUS ready: UART2 TX=%d RX=%d %d 8N1", tx_gpio, rx_gpio, baud_rate);
}
}

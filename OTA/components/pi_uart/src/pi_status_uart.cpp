#include "pi_status_uart.h"
#include "pi_status_codec.h"
#include <atomic>
#include "driver/uart.h"
#include "esp_app_desc.h"
#include "task_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#if OTA_NO_SWAP
#include "pi_status_session.h"
#include "freertos/semphr.h"
#include <mutex>
#endif

namespace pi_status {
namespace {
constexpr auto port = UART_NUM_2;
constexpr int tx_gpio = 26;
constexpr int rx_gpio = 25;
constexpr int baud_rate = 115200;
#if OTA_NO_SWAP
Session session;
std::mutex session_mutex;
using Lock = std::lock_guard<std::mutex>;
Download download = nullptr;
SemaphoreHandle_t pending = nullptr;

void notify_status()
{
    const auto *app = esp_app_get_description();
    uint8_t frame[64];
    const size_t length = status_frame(frame, session.status(), app->version,
        strnlen(app->version, sizeof(app->version)), StatusKind::Notification);
    if (!length || uart_write_bytes(port, frame, length) != int(length)) {
        TASK_LOGW("pi_uart", "Incomplete status notification");
        return;
    }
    const auto status = session.status();
    TASK_LOGI("pi_uart", "TX cmd=0x71 state=%u progress=%u%% err=%u driver=%u",
              unsigned(status.state), unsigned(status.percent), unsigned(status.error), unsigned(length));
}

void download_worker(void *)
{
    for (;;) {
        if (xSemaphoreTake(pending, portMAX_DELAY) != pdTRUE) continue;
        const uint8_t error = download(session.version(), session.url());
        Lock lock(session_mutex);
        session.finish(error);
        notify_status();
    }
}

void prepare_worker()
{
    constexpr unsigned stack_bytes = 16384;
    if (!download || pending) return;
    pending = xSemaphoreCreateBinary();
    if (pending && xTaskCreate(download_worker, "pi_download", stack_bytes, nullptr, 4, nullptr) == pdPASS)
        return;
    if (pending) vSemaphoreDelete(pending);
    pending = nullptr;
    TASK_LOGE("pi_uart", "Cannot create download worker");
}
#else
std::atomic<State> snapshot{State::Error};
#endif
void worker(void *)
{
#if OTA_NO_SWAP
    Decoder parser(true);
    prepare_worker();
#else
    Decoder parser;
#endif
    uint8_t input[64], output[64];
    const auto *app = esp_app_get_description();
    const size_t version_len = strnlen(app->version, sizeof(app->version));
    // Notify once at task startup, before handling any GET_STATUS requests.
#if OTA_NO_SWAP
    notify_status();
#else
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
#endif
    auto send_reply = [&](uint8_t cmd, uint8_t reason, const uint8_t *payload) {
#if OTA_NO_SWAP
        Lock lock(session_mutex);
        if (!reason && cmd == abort_command) {
            TASK_LOGI("pi_uart", "RX cmd=0x51");
            if (session.abort()) notify_status();
            return;
        }
        if (!reason && cmd == trigger_command) {
            auto send_result = [&](Result result) {
                const uint8_t value = uint8_t(result);
                const size_t length = encode(output, 0xb1, &value, 1);
                if (uart_write_bytes(port, output, length) == int(length) &&
                    uart_wait_tx_done(port, pdMS_TO_TICKS(100)) == ESP_OK) {
                    TASK_LOGI("pi_uart", "RX cmd=0x31; TX cmd=0xB1 result=%u", unsigned(value));
                    return true;
                }
                TASK_LOGW("pi_uart", "Incomplete trigger response");
                return false;
            };
            if (session.trigger(payload, app->version, version_len, pending != nullptr, send_result))
                xSemaphoreGive(pending);
            return;
        }
        const size_t frame_len = reason
            ? reply_frame(output, cmd, reason, payload, 0, app->version, version_len)
            : status_frame(output, session.status(), app->version, version_len);
#else
        const size_t frame_len = reply_frame(output, cmd, reason, payload, uint8_t(snapshot.load()),
                                             app->version, version_len);
#endif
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
#if OTA_NO_SWAP
        {
            Lock lock(session_mutex);
            if (session.periodic(xTaskGetTickCount(), pdMS_TO_TICKS(1000))) notify_status();
        }
#endif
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
#if OTA_NO_SWAP
void set_download(Download callback) { download = callback; }
bool cancelled() { return session.cancelled(); }
void progress(uint8_t percent)
{
    Lock lock(session_mutex);
    if (session.progress(percent, xTaskGetTickCount())) notify_status();
}
void verifying()
{
    Lock lock(session_mutex);
    if (session.verifying()) notify_status();
}
void publish(State state)
{
    Lock lock(session_mutex);
    session.publish(state);
}
#else
void set_download(Download) {}
bool cancelled() { return false; }
void progress(uint8_t) {}
void verifying() {}
void publish(State state) { snapshot.store(state); }
#endif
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

#include "anchor_radio.h"
#include <atomic>
#include "board.h"
#include "board_config.h"
#include "dw3000_driver.h"
#include "task_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "ranging_protocol.h"
#include "ranging_service.h"
#include "uwb_mac.h"

namespace anchor_radio {
namespace {
constexpr char tag[] = "anchor_radio";
constexpr uint16_t expected_tag = 1;
constexpr uint32_t expected_device_id = 0xdeca0302U;
constexpr uint32_t receive_timeout_ms = 1000U;
constexpr uint16_t broadcast_address = 0xffffU;
std::atomic<bool> has_received_tag_frame{false};

void run(void *)
{
    board::init();
    const auto local = static_cast<uint16_t>(board::config().node_id);
    if (!dw3000::init(dw3000::Config{}) || dw3000::read_device_id() != expected_device_id) {
        TASK_LOGE(tag, "DW3000 bring-up failed; confirmation blocked");
        vTaskDelete(nullptr);
        return;
    }
    ranging::init();
    TASK_LOGI(tag, "DW3000 ready; waiting for Tag %u at Anchor %u", unsigned(expected_tag), unsigned(local));
    for (;;) {
        uwb::Frame frame{};
        if (uwb::receive(frame, receive_timeout_ms) && frame.src == expected_tag) {
            const bool ping = frame.type == uwb::FrameType::Ping &&
                              (frame.dst == local || frame.dst == broadcast_address);
            const bool poll = ranging::matches_frame(frame, uwb::FrameType::Poll,
                                                     local, expected_tag, frame.payload[1]);
            if (ping || poll) {
                has_received_tag_frame.store(true);
                TASK_LOGI(tag, "UWB RX PASS: %s src=%u dst=%u; confirm permitted",
                         ping ? "PING" : "POLL", unsigned(frame.src), unsigned(frame.dst));
                break;
            }
        }
        vTaskDelay(1);
    }
    // The first frame proves RX; respond to subsequent ranging exchanges normally.
    for (;;) {
        (void)ranging::run_anchor_once(local);
        vTaskDelay(1);
    }
}
}

bool received_from_tag() { return has_received_tag_frame.load(); }

void start()
{
    if (xTaskCreate(run, "anchor_radio", 8192, nullptr, 5, nullptr) != pdPASS)
        TASK_LOGE(tag, "Cannot start radio task; confirmation blocked");
}
}

#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>
#include "app.h"
#include "app_context.h"
#include "board.h"
#include "dw3000_driver.h"
#include "hal_log.h"
#include "hal_storage.h"
#include "ranging_service.h"
#include "anchor_role.h"
#include "tag_role.h"
#include "uwb_events.h"
#include "uwb_log.h"

#define CHECK(expr) do { if (!(expr)) { std::cerr << "Line " << __LINE__ << ": " #expr "\n"; std::exit(1); } } while (false)

namespace {
board::BoardConfig config_value{};
bool storage_ok = true;
bool radio_ok = true;
std::vector<std::string> calls;
void before_ready(const char *name) {
    CHECK(!app::context().initialized);
    calls.emplace_back(name);
}
void role(const char *name) {
    CHECK(app::context().initialized);
    CHECK(app::context().config.role == config_value.default_role);
    CHECK(app::context().config.node_id == config_value.node_id);
    calls.emplace_back(name);
}
}
namespace board {
void init() { before_ready("board"); }
const BoardConfig &config() { before_ready("config"); return config_value; }
}
namespace hal::log { void banner(const char *) { before_ready("banner"); } }
namespace hal::storage { bool init() { before_ready("storage"); return storage_ok; } }
namespace uwb { void log_startup() { before_ready("uwb"); } }
namespace ranging { void init() { before_ready("ranging"); } }
namespace dw3000 {
bool init(const Config &config) {
    before_ready("radio");
    CHECK(config.tx_antenna_delay == 16385);
    CHECK(config.rx_antenna_delay == 16386);
    return radio_ok;
}
}
namespace roles::anchor { void run() { role("anchor"); } }
namespace roles::tag { void run() { role("tag"); } }
extern "C" bool uwb_log_set_tag_flags(const char *, uint32_t) { return true; }
extern "C" void uwb_log_write(uwb_log_level_t, uint32_t, const char *, const char *, int, const char *, ...) {}

int main() {
    CHECK(!app::context().initialized);
    // Exercise first failure, recovery, and failure after a successful start.
    for (auto node_role : {board::NodeRole::Tag, board::NodeRole::Anchor}) {
        for (bool storage : {false, true}) {
            for (bool radio : {false, true, false}) {
                config_value = {node_role, node_role == board::NodeRole::Tag ? 17 : 42};
                storage_ok = storage;
                radio_ok = radio;
                calls.clear();
                app::start();
                CHECK(app::context().initialized == radio);
                std::vector<std::string> expected{"banner", "board", "storage", "config", "uwb", "ranging", "radio"};
                if (radio) expected.emplace_back(node_role == board::NodeRole::Tag ? "tag" : "anchor");
                CHECK(calls == expected);
            }
        }
    }
}

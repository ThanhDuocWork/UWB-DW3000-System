#include "swap_core.h"
#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

// Compile the real command bodies, substituting hardware boundaries only.
#define OTA_COMMAND_HOST_TEST
#define ENABLE_OTA_PROBE
#define ENABLE_ANCHOR_RADIO
#define ENABLE_PI_STATUS
#define TASK_LOGE(...) ((void)0)
#define TASK_LOGI(...) ((void)0)
#define TASK_LOGW(...) ((void)0)

namespace boot_swap { using BootCore = Core<64, 3>; }
using Engine = boot_swap::BootCore;
static void check(bool ok) {
    if (!ok) throw std::runtime_error("command preflight invariant failed");
}
static std::vector<std::string> events;
struct Memory : Engine::Flash {
    std::array<uint8_t, Engine::sector_count * 64> bytes{};
    unsigned reads = 0, writes = 0, erases = 0;
    bool fail_read = false;
    Memory() { bytes.fill(0xff); }
    bool read(unsigned s, unsigned o, void *p, unsigned n) override {
        ++reads; events.push_back("read");
        if (fail_read) return false;
        check(s < Engine::sector_count && o <= 64 && n <= 64 - o);
        std::memcpy(p, bytes.data() + s * 64 + o, n);
        return true;
    }
    bool erase(unsigned s) override {
        ++erases; events.push_back("erase");
        check(s < Engine::sector_count);
        std::fill_n(bytes.begin() + s * 64, 64, uint8_t{0xff});
        return true;
    }
    bool write(unsigned s, unsigned o, const void *p, unsigned n) override {
        ++writes; events.push_back("write");
        check(s < Engine::sector_count && o <= 64 && n <= 64 - o);
        const auto *src = static_cast<const uint8_t *>(p);
        for (unsigned i = 0; i < n; ++i) {
            auto &dest = bytes[s * 64 + o + i];
            check((dest & src[i]) == src[i]);
            dest &= src[i];
        }
        return true;
    }
    void reset() { reads = writes = erases = 0; events.clear(); }
};
namespace {
constexpr uint32_t PRIMARY_ADDRESS = 0, SECONDARY_ADDRESS = 192;
const char *SWAP_VARIANT = "A";
Engine *active_core = nullptr;
bool layout_ok = true, descriptor_ok = true, primary_ok = true, secondary_ok = true;
bool radio_ok = true;
Engine &app_core() { return *active_core; }
bool actual_layout_valid() { events.push_back("layout"); return layout_ok; }
bool running_is(const char *version) {
    events.push_back(std::string("running:") + version); return descriptor_ok;
}
bool valid_image(uint32_t address, const char *version, size_t = 0) {
    events.push_back(std::string(address == PRIMARY_ADDRESS ? "primary:" : "secondary:") + version);
    return address == PRIMARY_ADDRESS ? primary_ok : secondary_ok;
}
}
namespace anchor_radio {
bool received_from_tag() { events.push_back("radio"); return radio_ok; }
}
namespace pi_status {
enum class State { SwapRequested, Confirmed, Idle };
void publish(State state) {
    events.push_back(state == State::SwapRequested ? "publish:swap" :
                     state == State::Confirmed ? "publish:confirm" : "publish:idle");
}
}
void esp_restart() { events.push_back("restart"); }
#include "../components/firmware_update/src/firmware_update.cpp"

enum class Command { Swap, Confirm, Provision, Stage };
static int invoke(Command command) {
    char name[] = "provision", erase[] = "ERASE";
    char *argv[] = {name, erase};
    switch (command) {
    case Command::Swap: return swap_command(0, nullptr);
    case Command::Confirm: return confirm_command(0, nullptr);
    case Command::Provision: return provision_command(2, argv);
    case Command::Stage: return ota_staging_allowed() ? 0 : 1;
    }
    throw std::runtime_error("unknown command");
}
static void setup(Memory &memory, Engine &core, Command command) {
    active_core = &core;
    SWAP_VARIANT = command == Command::Confirm ? "B" : "A";
    layout_ok = descriptor_ok = primary_ok = secondary_ok = radio_ok = true;
    if (command != Command::Provision) check(core.provision());
    if (command == Command::Confirm) check(core.request_update() && core.boot());
    memory.reset();
}
static void preflight_failures() {
    for (auto command : {Command::Swap, Command::Confirm, Command::Provision, Command::Stage}) {
        const int checks = command == Command::Swap || command == Command::Provision ? 4 : 3;
        for (int fault = 0; fault < checks; ++fault) {
            Memory memory; Engine core(memory); setup(memory, core, command);
            bool *flags[] = {&layout_ok, &descriptor_ok, &primary_ok, &secondary_ok};
            *flags[fault] = false;
            const auto before = memory.bytes;
            check(invoke(command) == 1);
            // Even a transient write/erase followed by restoration must fail this test.
            check(memory.reads == 0 && memory.writes == 0 && memory.erases == 0);
            check(memory.bytes == before);
            const std::string version = command == Command::Confirm ? "B.1" : "A.1";
            std::vector<std::string> expected = {"layout", "running:" + version,
                                                "primary:" + version, "secondary:B.1"};
            expected.resize(static_cast<size_t>(fault + 1));
            check(events == expected);
        }
    }
}
static size_t position(const char *event) {
    const auto it = std::find(events.begin(), events.end(), event);
    check(it != events.end());
    return static_cast<size_t>(it - events.begin());
}
static void successful_commands() {
    for (auto command : {Command::Swap, Command::Confirm, Command::Provision}) {
        Memory memory; Engine core(memory); setup(memory, core, command);
        check(invoke(command) == 0 && memory.writes > 0);
        check(position(command == Command::Confirm ? "primary:B.1" : "secondary:B.1") <
              position("read"));
        check(position("read") < position("write"));
        if (command == Command::Swap) {
            check(core.mode() == Engine::Mode::Forward);
            check(position("write") < position("publish:swap"));
            check(position("publish:swap") < position("restart"));
        } else if (command == Command::Confirm) {
            check(core.mode() == Engine::Mode::Idle);
            check(position("read") < position("radio") && position("radio") < position("write"));
            check(position("write") < position("publish:confirm"));
            check(events.back() == "publish:confirm");
        } else {
            check(core.mode() == Engine::Mode::Idle);
            check(position("write") < position("publish:idle"));
            check(events.back() == "publish:idle");
        }
    }
}
static void staging_invalid_secondary() {
    Memory memory; Engine core(memory); setup(memory, core, Command::Stage);
    secondary_ok = false;
    memory.bytes[SECONDARY_ADDRESS] = 0; // Unstaged/corrupt candidate.
    const auto before = memory.bytes;
    check(ota_staging_allowed());
    check(memory.reads > 0 && memory.writes == 0 && memory.erases == 0);
    check(memory.bytes == before);
    check(std::find(events.begin(), events.end(), "secondary:B.1") == events.end());
    check(!ota_verify_candidate(64)); // Staging permission is not candidate acceptance.
    check(core.request_update());
    memory.reset();
    check(!ota_staging_allowed() && memory.writes == 0 && memory.erases == 0);
}
static void journal_and_radio_failures() {
    for (auto command : {Command::Swap, Command::Confirm, Command::Provision, Command::Stage}) {
        Memory memory; Engine core(memory); setup(memory, core, command);
        memory.fail_read = true;
        const auto before = memory.bytes;
        check(invoke(command) == 1 && memory.reads > 0);
        check(memory.writes == 0 && memory.erases == 0 && memory.bytes == before);
        check(std::find(events.begin(), events.end(), "radio") == events.end());
    }
    Memory memory; Engine core(memory); setup(memory, core, Command::Confirm);
    radio_ok = false;
    const auto before = memory.bytes;
    check(invoke(Command::Confirm) == 1);
    check(core.mode() == Engine::Mode::Trial && memory.bytes == before);
    check(memory.writes == 0 && memory.erases == 0 && events.back() == "radio");
    radio_ok = true;
    check(core.confirm()); // Idle must not be accepted by confirm_command.
    memory.reset();
    check(invoke(Command::Confirm) == 1 && memory.writes == 0 && memory.erases == 0);
    check(std::find(events.begin(), events.end(), "radio") == events.end());
}
static void input_guards() {
    for (auto command : {Command::Swap, Command::Confirm, Command::Provision}) {
        Memory memory; Engine core(memory); setup(memory, core, command);
        SWAP_VARIANT = command == Command::Confirm ? "A" : "B";
        check(invoke(command) == 1 && events.empty());
        check(memory.reads == 0 && memory.writes == 0 && memory.erases == 0);
    }
    Memory memory; Engine core(memory); setup(memory, core, Command::Provision);
    check(provision_command(0, nullptr) == 1 && events.empty());
    char name[] = "provision", wrong[] = "erase";
    char *argv[] = {name, wrong};
    check(provision_command(2, argv) == 1 && events.empty());
}
int main() {
    preflight_failures();
    successful_commands();
    staging_invalid_secondary();
    journal_and_radio_failures();
    input_guards();
    std::cout << "OTA command preflight fault injection passed\n";
}

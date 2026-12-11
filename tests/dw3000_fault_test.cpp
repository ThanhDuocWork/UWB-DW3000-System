#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <limits>
#include <map>
#include <set>
#include <vector>

// Include the implementation to exercise private bring-up helpers without
// adding test hooks to the production API.
#include "../components/drivers/dw3000/src/dw3000_driver.cpp"

namespace {
struct Event { bool write; uint32_t reg; size_t size; uint32_t value; };
std::vector<Event> events;
std::map<uint32_t, uint8_t> memory;
std::set<size_t> failures;
std::vector<uint32_t> delays;
bool apply_failed_writes = false;
bool calibration_done = true;
uint32_t calibration_result = 1U;
void check_at(bool condition, int line) {
    if (!condition) {
        std::cerr << "check failed at line " << line << '\n';
        std::exit(EXIT_FAILURE);
    }
}
#define check(condition) check_at((condition), __LINE__)
uint32_t address(const uint8_t *tx) {
    return (static_cast<uint32_t>((tx[0] >> 1U) & 0x1FU) << 16U) |
           ((tx[0] & 0x40U) ? (((tx[0] & 1U) << 6U) | (tx[1] >> 2U)) : 0U);
}
void reset() {
    events.clear();
    memory.clear();
    failures.clear();
    delays.clear();
    apply_failed_writes = false;
    calibration_done = true;
    calibration_result = 1U;
}
bool transfer(const uint8_t *tx, uint8_t *rx, size_t size) {
    const bool write = (tx[0] & 0x80U) != 0U;
    const size_t header = (tx[0] & 0x40U) ? 2U : 1U;
    const uint32_t reg = address(tx);
    uint32_t value = 0U;
    for (size_t i = header; i < size && i < header + 4; ++i)
        value |= static_cast<uint32_t>(tx[i]) << ((i - header) * 8);
    events.push_back({write, reg, size, value});
    const bool failed = failures.count(events.size()) != 0;
    if (failed && !(write && apply_failed_writes)) return false;
    if (write) {
        for (size_t i = header; i < size; ++i) memory[reg + i - header] = tx[i];
    } else {
        std::memset(rx, 0, size);
        uint32_t special = 0;
        using namespace dw3000::registers;
        if (reg == DEV_ID) special = 0xDECA0302;
        if (reg == SYS_STATUS) special = SYS_STATUS_RCINIT_BIT_MASK | SYS_STATUS_SPIRDY_BIT_MASK | SYS_STATUS_CPLOCK_BIT_MASK;
        if (reg == RX_CAL_STS) {
            rx[header] = calibration_done ? RX_CAL_STS_DONE_BIT_MASK : 0U;
            return true;
        }
        if (reg == RX_CAL_RESI || reg == RX_CAL_RESQ) special = calibration_result;
        for (size_t i = header; i < size; ++i)
            rx[i] = special && i < header + 4 ? static_cast<uint8_t>(special >> ((i - header) * 8)) : memory[reg + i - header];
    }
    return !failed;
}
}
extern "C" void uwb_log_write(uwb_log_level_t, uint32_t, const char *, const char *, int, const char *, ...) {}
namespace dw3000 { bool port_init() { return true; } }
namespace dw3000_hal {
bool reset_chip() { return true; }
void delay_ms(uint32_t ms) { delays.push_back(ms); }
bool spi_read(const uint8_t *tx, uint8_t *rx, size_t size) { return transfer(tx, rx, size); }
bool spi_write(const uint8_t *tx, size_t size) { return transfer(tx, nullptr, size); }
}

int main() {
    using namespace dw3000;
    using namespace dw3000::registers;
    reset();
    check(init(Config{}));
    check(get_device_info().state == State::Ready);
    const auto baseline = events;
    check(delays == std::vector<uint32_t>({1, 1}));
    size_t first = 0, last = 0, pll_clear = 0;
    for (size_t i = 0; i < baseline.size(); ++i) {
        if (baseline[i].reg == LDO_CTRL) {
            if (!first) first = i + 1;
            last = i + 1;
        }
        if (baseline[i].write && baseline[i].reg == SYS_STATUS) pll_clear = i + 1;
    }
    check(first && last > first && pll_clear);
    // Every calibration transaction, including cleanup, must fail init closed.
    for (bool applied : {false, true}) {
        for (size_t fault = first; fault <= last; ++fault) {
            reset();
            apply_failed_writes = applied;
            failures.insert(fault);
            check(!init(Config{}));
            check(get_device_info().state == State::Error);
            if (fault != first) {
                check(events.back().write && events.back().reg == LDO_CTRL);
            }
        }
    }
    reset();
    failures.insert(pll_clear);
    check(!init(Config{}));
    check(get_device_info().state == State::Error);
    check(events.size() == pll_clear);

    // A failed status read followed by failures in all cleanup writes must
    // still attempt normal mode, status clear, and LDO restoration in order.
    reset();
    failures = {8, 9, 10, 11};
    check(!run_rx_calibration());
    check(events.size() == 11);
    check(events[8].write && events[8].reg == RX_CAL_CFG);
    check(events[9].write && events[9].reg == RX_CAL_STS);
    check(events[10].write && events[10].reg == LDO_CTRL);

    // Successful calibration must retain the exact register operation order.
    reset();
    memory[LDO_CTRL] = 0x34;
    memory[LDO_CTRL + 1] = 0x12;
    check(run_rx_calibration());
    const std::vector<uint32_t> calibration_regs = {
        LDO_CTRL, LDO_CTRL, RX_CAL_CFG + RX_CAL_CFG_COMP_DLY_OFFSET,
        RX_CAL_CFG, RX_CAL_CFG, RX_CAL_STS, RX_CAL_CFG, RX_CAL_STS,
        RX_CAL_CFG, RX_CAL_STS, RX_CAL_CFG + RX_CAL_CFG_COMP_DLY_OFFSET,
        RX_CAL_CFG + RX_CAL_CFG_COMP_DLY_OFFSET, RX_CAL_RESI, RX_CAL_RESQ,
        RX_CAL_CFG + RX_CAL_CFG_COMP_DLY_OFFSET, LDO_CTRL};
    const std::vector<bool> calibration_writes = {
        false, true, true, false, true, true, true, false,
        true, true, false, true, false, false, true, true};
    check(events.size() == calibration_regs.size());
    for (size_t i = 0; i < events.size(); ++i) {
        check(events[i].reg == calibration_regs[i]);
        check(events[i].write == calibration_writes[i]);
    }
    check(events.back().value == 0x1234);
    check(delays == std::vector<uint32_t>({1}));

    // Failed normal-mode/status writes remain armed for best-effort cleanup.
    for (size_t fault : {9U, 10U}) {
        reset();
        failures.insert(fault);
        check(!run_rx_calibration());
        check(events[fault].reg == events[fault - 1].reg);
        check(events[fault].write);
        check(events.back().reg == LDO_CTRL && events.back().write);
    }

    // Failure closing the result gate must not skip LDO restoration.
    reset();
    failures = {13, 14, 15};
    check(!run_rx_calibration());
    check(events.size() == 15);
    check(events[13].write && events[13].reg == RX_CAL_CFG + RX_CAL_CFG_COMP_DLY_OFFSET);
    check(events[14].write && events[14].reg == LDO_CTRL);

    reset();
    calibration_done = false;
    check(!run_rx_calibration());
    check(events.size() == 11);
    check(events[8].write && events[8].reg == RX_CAL_CFG);
    check(events[9].write && events[9].reg == RX_CAL_STS);
    check(events[10].write && events[10].reg == LDO_CTRL);
    reset();
    calibration_result = RX_CAL_RESULT_FAIL;
    check(!run_rx_calibration());
    check(events.size() == 16);
    check(events[14].write && events[14].reg == RX_CAL_CFG + RX_CAL_CFG_COMP_DLY_OFFSET);
    check(events[15].write && events[15].reg == LDO_CTRL);

    for (uint16_t offset : {0, 1, 64, 127}) {
        const size_t max_payload = 1024U - (offset ? 2U : 1U);
        std::vector<uint8_t> buffer(1024, 0);
        reset();
        check(read_reg(DEV_ID, offset, buffer.data(), max_payload));
        check(events.back().size == 1024);
        check(write_reg(DEV_ID, offset, buffer.data(), max_payload));
        check(events.back().size == 1024);
        for (size_t size : {max_payload + 1, std::numeric_limits<size_t>::max()}) {
            const size_t count = events.size();
            check(!read_reg(DEV_ID, offset, buffer.data(), size));
            check(!write_reg(DEV_ID, offset, buffer.data(), size));
            check(events.size() == count);
        }
    }
    reset();
    uint8_t unchanged = 0xA5;
    failures.insert(1);
    check(!read_reg(DEV_ID, 0, &unchanged, 1));
    check(unchanged == 0xA5);
    reset();
    check(!read_reg(DEV_ID, 0, nullptr, 1));
    check(!write_reg(DEV_ID, 0, nullptr, 1));
    check(events.empty());
    check(issue_command(CMD_TXRXOFF));
    check(events.size() == 1 && events[0].size == 1);
    std::cout << "DW3000 fault and transfer-bound tests passed\n";
}

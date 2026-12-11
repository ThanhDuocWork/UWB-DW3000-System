// Host command tests inject only platform I/O; command bodies stay identical.
#ifndef OTA_COMMAND_HOST_TEST
#include <cstring>
#include <inttypes.h>
#include <memory>
#include <new>

#include "boot_flash_adapter.h"
#include "firmware_update_config.h"
#ifdef ENABLE_PI_STATUS
#include "pi_status_uart.h"
#endif
#ifdef ENABLE_ANCHOR_RADIO
#include "anchor_radio.h"
#endif
#include "esp_app_desc.h"
#include "esp_app_format.h"
#include "esp_console.h"
#include "esp_flash.h"
#include "esp_flash_encrypt.h"
#include "esp_flash_partitions.h"
#include "esp_image_format.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "esp_system.h"
#endif

namespace {
#ifndef OTA_COMMAND_HOST_TEST
constexpr char TAG[] = "firmware_update";
constexpr uint32_t PRIMARY_ADDRESS = boot_swap::kLayout[2].offset;
constexpr uint32_t SECONDARY_ADDRESS = boot_swap::kLayout[4].offset;
constexpr uint32_t SLOT_SIZE = boot_swap::kLayout[2].size;
constexpr uint32_t APP_DESC_OFFSET = sizeof(esp_image_header_t) +
                                     sizeof(esp_image_segment_header_t);
constexpr char PROJECT_NAME[] = "uwb_swap_" SWAP_BOARD_ROLE;

bool checked_layout(boot_swap::Partition *parts, char (*labels)[17])
{
    // Boot calls this on the small ESP-IDF main task stack.
    static_assert(ESP_PARTITION_TABLE_MAX_LEN % sizeof(esp_partition_info_t) == 0);
    std::unique_ptr<esp_partition_info_t[]> entries(new (std::nothrow)
        esp_partition_info_t[ESP_PARTITION_TABLE_MAX_LEN / sizeof(esp_partition_info_t)]);
    if (!entries) {
        ESP_LOGE(TAG, "No heap for partition table verification");
        return false;
    }
    auto *table = entries.get();
    uint32_t flash_size = 0;
    if (esp_flash_get_size(nullptr, &flash_size) != ESP_OK ||
        esp_flash_read(nullptr, table, ESP_PARTITION_TABLE_OFFSET, ESP_PARTITION_TABLE_MAX_LEN) != ESP_OK)
        return false;
    int count = 0;
    if (esp_partition_table_verify(table, true, &count) != ESP_OK ||
        count != static_cast<int>(boot_swap::kPartitionCount)) return false;
    for (int i = 0; i < count; ++i) {
        std::memcpy(labels[i], table[i].label, 16);
        parts[i] = {labels[i], table[i].type, table[i].subtype,
                    table[i].pos.offset, table[i].pos.size, table[i].flags};
    }
    return boot_swap::layout_valid(parts, static_cast<unsigned>(count),
                                   flash_size, esp_flash_encryption_enabled());
}

bool valid_image(uint32_t address, const char *version, size_t file_size = 0)
{
    const esp_partition_pos_t position{address, SLOT_SIZE};
    esp_image_metadata_t metadata{};
    const esp_err_t verify_err = esp_image_verify(ESP_IMAGE_VERIFY_SILENT, &position, &metadata);
    const bool metadata_ok = metadata.image_len != 0 && metadata.image_len <= SLOT_SIZE &&
                             metadata.image.chip_id == ESP_CHIP_ID_ESP32;
    ESP_LOGI(TAG, "Image verify address=0x%08" PRIx32 " exit err=%s(0x%x) len=%" PRIu32
             " chip_id=%u metadata_ok=%s", address, esp_err_to_name(verify_err),
             static_cast<unsigned>(verify_err), metadata.image_len, metadata.image.chip_id,
             metadata_ok ? "yes" : "no");
    if (verify_err != ESP_OK || !metadata_ok || (file_size && metadata.image_len != file_size)) return false;
    esp_app_desc_t desc{};
    const esp_err_t desc_err = esp_flash_read(nullptr, &desc, address + APP_DESC_OFFSET, sizeof(desc));
    const bool magic_ok = desc_err == ESP_OK && desc.magic_word == ESP_APP_DESC_MAGIC_WORD;
    const bool project_ok = magic_ok && std::strncmp(desc.project_name, PROJECT_NAME,
                                                       sizeof(desc.project_name)) == 0;
    const bool version_ok = magic_ok && std::strncmp(desc.version, version,
                                                       sizeof(desc.version)) == 0;
    ESP_LOGI(TAG, "Image descriptor address=0x%08" PRIx32 " err=%s(0x%x) magic=%s "
             "project=%.32s project_ok=%s version=%.32s expected=%.32s version_ok=%s",
             address + APP_DESC_OFFSET, esp_err_to_name(desc_err), static_cast<unsigned>(desc_err),
             magic_ok ? "ok" : "bad", desc.project_name, project_ok ? "yes" : "no",
             desc.version, version, version_ok ? "yes" : "no");
    return desc_err == ESP_OK && magic_ok && project_ok && version_ok;
}

bool actual_layout_valid()
{
    boot_swap::Partition parts[boot_swap::kPartitionCount]{};
    char labels[boot_swap::kPartitionCount][17]{};
    return checked_layout(parts, labels);
}

bool running_is(const char *version)
{
    const auto *desc = esp_app_get_description();
    return desc && desc->magic_word == ESP_APP_DESC_MAGIC_WORD &&
           std::strncmp(desc->project_name, PROJECT_NAME, sizeof(desc->project_name)) == 0 &&
           std::strncmp(desc->version, version, sizeof(desc->version)) == 0;
}

#endif

bool verify_running_primary(const char *version)
{
    return actual_layout_valid() && running_is(version) && valid_image(PRIMARY_ADDRESS, version);
}

bool verify_update_pair()
{
    return verify_running_primary("A.1") && valid_image(SECONDARY_ADDRESS, "B.1");
}

#ifndef OTA_COMMAND_HOST_TEST
bool journal_address(uint32_t address, unsigned size)
{
    constexpr uint32_t begin = boot_swap::kLayout[6].offset;
    constexpr uint32_t end = boot_swap::kLayout[7].offset +
                             boot_swap::kLayout[7].size;
    return address >= begin && address <= end && size <= end - address;
}

bool app_read(uint32_t address, void *data, unsigned size)
{
    const esp_err_t err = esp_flash_read(nullptr, data, address, size);
    if (err != ESP_OK) ESP_LOGE(TAG, "Flash read at 0x%08" PRIx32 ": %s", address, esp_err_to_name(err));
    return err == ESP_OK;
}

bool app_write(uint32_t address, const void *data, unsigned size)
{
    const bool in_journal = journal_address(address, size);
    const esp_err_t err = in_journal ? esp_flash_write(nullptr, data, address, size) : ESP_ERR_INVALID_ARG;
    return in_journal && err == ESP_OK;
}

bool app_erase(uint32_t sector)
{
    const uint32_t address = sector * boot_swap::kSectorSize;
    const bool in_journal = journal_address(address, boot_swap::kSectorSize);
    const esp_err_t err = in_journal ? esp_flash_erase_region(nullptr, address, boot_swap::kSectorSize)
                                     : ESP_ERR_INVALID_ARG;
    return in_journal && err == ESP_OK;
}

boot_swap::BootCore &app_core()
{
    // Commands are serialized by the console; all mutations recheck real layout.
    static boot_swap::BootFlashAdapter flash(
        boot_swap::kLayout, boot_swap::kPartitionCount,
        boot_swap::kFlashSize, false, {app_read, app_write, app_erase});
    static boot_swap::BootCore core(flash);
    return core;
}

#endif

int swap_command(int, char **)
{
    if (std::strcmp(SWAP_VARIANT, "A") != 0) {
        ESP_LOGE(TAG, "Swap is only requested from firmware A");
        return 1;
    }
    auto &core = app_core();
    if (!verify_update_pair() ||
        !core.load() ||
        core.mode() != boot_swap::BootCore::Mode::Idle ||
        !core.request_update()) {
        ESP_LOGE(TAG, "Swap request FAIL");
        return 1;
    }
    ESP_LOGW(TAG, "Swap request committed; resetting into bootloader");
#ifdef ENABLE_PI_STATUS
    pi_status::publish(pi_status::State::SwapRequested);
#endif
    esp_restart();
    return 0;
}

int confirm_command(int, char **)
{
    if (std::strcmp(SWAP_VARIANT, "B") != 0) {
        ESP_LOGE(TAG, "Confirm is only available from firmware B");
        return 1;
    }
    auto &core = app_core();
    if (!verify_running_primary("B.1")) {
        ESP_LOGE(TAG, "Confirm FAIL: layout, running descriptor, or image preflight failed");
        return 1;
    }
    const bool loaded = core.load_status() == boot_swap::BootCore::JournalStatus::Valid;
    const auto mode = core.mode();
    if (!loaded || mode != boot_swap::BootCore::Mode::Trial) {
        ESP_LOGE(TAG, "Confirm FAIL: firmware is not in Trial");
        return 1;
    }
#ifdef ENABLE_ANCHOR_RADIO
    if (!anchor_radio::received_from_tag()) {
        ESP_LOGE(TAG, "Confirm refused: no verified UWB frame from Tag this boot; still Trial");
        return 1;
    }
#endif
    if (!core.confirm()) {
        ESP_LOGE(TAG, "Failed to commit Trial confirmation");
        return 1;
    }
    ESP_LOGI(TAG, "Firmware B confirmed; swap is now Idle");
#ifdef ENABLE_PI_STATUS
    pi_status::publish(pi_status::State::Confirmed);
#endif
    return 0;
}

#ifndef OTA_COMMAND_HOST_TEST
void log_slot(const char *label, uint32_t address)
{
    esp_app_desc_t desc{};
    if (!app_read(address + APP_DESC_OFFSET, &desc, sizeof(desc)) ||
        desc.magic_word != ESP_APP_DESC_MAGIC_WORD) {
        ESP_LOGI(TAG, "%s descriptor unavailable (slot may be unstaged)", label);
        return;
    }
    ESP_LOGI(TAG, "%s descriptor project=%.32s version=%.32s (not image verification)",
             label, desc.project_name, desc.version);
}

#endif

int provision_command(int argc, char **argv)
{
    if (argc != 2 || std::strcmp(argv[1], "ERASE") != 0) {
        ESP_LOGE(TAG, "Usage: provision ERASE (only on pristine journals)");
        return 1;
    }
    if (std::strcmp(SWAP_VARIANT, "A") != 0) {
        ESP_LOGE(TAG, "Provision only from image A");
        return 1;
    }
    if (!verify_update_pair()) {
        ESP_LOGE(TAG, "Provision refused: layout or image A/B preflight FAIL");
        return 1;
    }
    auto &core = app_core();
    if (!core.provision() || !core.load() ||
        core.mode() != boot_swap::BootCore::Mode::Idle) {
        ESP_LOGE(TAG, "Provision FAIL: journals must be blank; no automatic repair");
        return 1;
    }
    ESP_LOGI(TAG, "Journal provision PASS: Idle; swap command available");
#ifdef ENABLE_PI_STATUS
    pi_status::publish(pi_status::State::Idle);
#endif
    return 0;
}
}  // namespace

#ifdef ENABLE_OTA_PROBE
#ifndef OTA_COMMAND_HOST_TEST
#include "ota_fetch.h"
#endif
bool ota_staging_allowed()
{
    auto &core = app_core();
    return verify_running_primary("A.1") && core.load() &&
           core.mode() == boot_swap::BootCore::Mode::Idle;
}

bool ota_verify_candidate(size_t file_size)
{
    return valid_image(SECONDARY_ADDRESS, "B.1", file_size);
}

void register_ota_probe();
#endif

#ifndef OTA_COMMAND_HOST_TEST
extern "C" void app_main()
{
    const esp_app_desc_t *running = esp_app_get_description();
    ESP_LOGI(TAG, "BOOT role=%s variant=%s project=%s version=%s reset_reason=%d",
             SWAP_BOARD_ROLE, SWAP_VARIANT, running->project_name, running->version,
             static_cast<int>(esp_reset_reason()));
    log_slot("Primary", PRIMARY_ADDRESS);
    log_slot("Secondary", SECONDARY_ADDRESS);
#ifdef ENABLE_PI_STATUS
    auto initial = pi_status::State::Error;
    if (actual_layout_valid() && app_core().load()) {
        using Mode = boot_swap::BootCore::Mode;
        if (app_core().mode() == Mode::Trial) initial = pi_status::State::Trial;
        if (app_core().mode() == Mode::Idle)
            initial = running_is("B.1") ? pi_status::State::Confirmed : pi_status::State::Idle;
    }
    pi_status::start(initial);
#endif
#ifdef ENABLE_ANCHOR_RADIO
    anchor_radio::start();
#endif
    ESP_LOGI(TAG, "Boot swap enabled; image/layout preflight runs at each command");
    esp_console_cmd_t cmd{};
    cmd.command = "provision";
    cmd.help = "Explicitly provision blank swap journal after A/B preflight: provision ERASE";
    cmd.func = provision_command;
    ESP_ERROR_CHECK(esp_console_cmd_register(&cmd));
    cmd = {};
    if (std::strcmp(SWAP_VARIANT, "A") == 0) {
        cmd.command = "swap";
        cmd.help = "Request A/B swap and reset into bootloader";
        cmd.func = swap_command;
    } else {
        cmd.command = "confirm";
        cmd.help = "Confirm Trial firmware B";
        cmd.func = confirm_command;
    }
    ESP_ERROR_CHECK(esp_console_cmd_register(&cmd));
#ifdef ENABLE_OTA_PROBE
    register_ota_probe();
    register_ota_fetch();
#endif
    esp_console_repl_config_t repl_config = ESP_CONSOLE_REPL_CONFIG_DEFAULT();
    repl_config.prompt = "firmware-update>";
    repl_config.task_stack_size = 16384;
    esp_console_dev_uart_config_t uart_config = ESP_CONSOLE_DEV_UART_CONFIG_DEFAULT();
    esp_console_repl_t *repl = nullptr;
    ESP_ERROR_CHECK(esp_console_new_repl_uart(&uart_config, &repl_config, &repl));
    ESP_ERROR_CHECK(esp_console_start_repl(repl));
}
#endif

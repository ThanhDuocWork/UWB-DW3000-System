#include "ota_fetch.h"
#include "ota_http.h"
#include "ota_transport_internal.h"
#include "boot_flash_adapter.h"
#include "esp_partition.h"
#include "manifest.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mbedtls/sha256.h"
#include "pi_status_uart.h"
#include "task_log.h"
#include <algorithm>
#include <cstring>

namespace ota_transport {
namespace {
constexpr char tag[] = "ota_download";
constexpr auto slot = boot_swap::kLayout[4];
constexpr size_t sector = boot_swap::kSectorSize;

struct Session {
    const esp_partition_t *part;
    OtaManifest manifest{};
    size_t received = 0;
    bool touched = false;
    uint8_t percent = 0;
};

// The single worker reuses this storage for manifest and flash readback.
char buffer[4096];

uint8_t collect_manifest(void *context, const char *data, size_t count)
{
    auto &length = *static_cast<size_t *>(context);
    if (count > sizeof(buffer) - length) return bad_manifest;
    std::memcpy(buffer + length, data, count);
    length += count;
    return ok;
}

bool storage_ok(esp_err_t err, const char *operation, size_t offset)
{
    if (err == ESP_OK) return true;
    TASK_LOGE(tag, "Secondary %s at %u: %s", operation, unsigned(offset), esp_err_to_name(err));
    return false;
}

uint8_t write_image(void *context, const char *data, size_t count)
{
    auto &session = *static_cast<Session *>(context);
    auto &offset = session.received;
    const size_t size = session.manifest.size;
    if (count > size - offset) return wrong_size;
    while (count) {
        if (pi_status::cancelled()) return aborted;
        if (offset % sector == 0) {
            // Even a failed erase may have modified the first sector.
            session.touched = true;
            if (!storage_ok(esp_partition_erase_range(session.part, offset, sector),
                            "erase", offset)) return flash;
            if (pi_status::cancelled()) return aborted;
        }
        const size_t bytes = std::min(count, sector - offset % sector);
        if (!storage_ok(esp_partition_write(session.part, offset, data, bytes),
                        "write", offset)) return flash;
        offset += bytes;
        data += bytes;
        count -= bytes;
        const uint8_t percent = offset * 100 / size;
        if (percent > session.percent && percent < 100 && !pi_status::cancelled()) {
            session.percent = percent;
            pi_status::progress(percent);
        }
    }
    return ok;
}

uint8_t verify_hash(const Session &session)
{
    mbedtls_sha256_context sha;
    mbedtls_sha256_init(&sha);
    int result = mbedtls_sha256_starts(&sha, 0);
    uint8_t digest[32];
    auto *bytes = reinterpret_cast<unsigned char *>(buffer);
    for (size_t offset = 0; !result && offset < session.received;) {
        if (pi_status::cancelled()) {
            mbedtls_sha256_free(&sha);
            return aborted;
        }
        const size_t count = std::min(sizeof(buffer), session.received - offset);
        if (!storage_ok(esp_partition_read(session.part, offset, buffer, count), "read", offset)) {
            mbedtls_sha256_free(&sha);
            return flash;
        }
        result = mbedtls_sha256_update(&sha, bytes, count);
        offset += count;
    }
    if (!result) result = mbedtls_sha256_finish(&sha, digest);
    mbedtls_sha256_free(&sha);
    if (result) {
        TASK_LOGE(tag, "SHA-256 failed: %d", result);
        return flash;
    }
    return std::memcmp(digest, session.manifest.sha256, sizeof(digest)) ? sha_mismatch : ok;
}

uint8_t run_session(Session &session, const char *version, const char *url)
{
    if (!wait_for_station()) return wifi;
    size_t length = 0;
    uint8_t err = http_get(url, {0, collect_manifest, &length});
    if (err) return err;
    err = parse_manifest(buffer, length, version, session.manifest);
    if (err) return err;
    if (!session.manifest.size || session.manifest.size > slot.size) return wrong_size;
    if (pi_status::cancelled()) return aborted;
    pi_status::progress(0);
    err = http_get(session.manifest.image_url, {session.manifest.size, write_image, &session});
    err = image_result(err, session.received, session.manifest.size);
    if (err) return err;
    if (pi_status::cancelled()) return aborted;
    pi_status::verifying();
    err = verify_hash(session);
    if (err || pi_status::cancelled()) return err ? err : uint8_t(aborted);
    err = ota_verify_download(session.received, version);
    if (err) return err;
    TASK_LOGI(tag, "Verification PASS");
    TASK_LOGI(tag, "NO_SWAP: waiting for abort");
    while (!pi_status::cancelled()) vTaskDelay(pdMS_TO_TICKS(100));
    return aborted;
}
} // namespace
} // namespace ota_transport

uint8_t ota_download(const char *version, const char *url)
{
    using namespace ota_transport;
    const auto *part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
        static_cast<esp_partition_subtype_t>(slot.subtype), "secondary");
    if (!part || part->address != slot.offset || part->size != slot.size) return flash;
    Session session{part};
    const uint8_t err = run_session(session, version, url);
    if (session.touched && !storage_ok(esp_partition_erase_range(part, 0, sector),
                                       "invalidate", 0)) return flash;
    if (pi_status::cancelled()) return aborted;
    TASK_LOGE(tag, "Download failed: err=%u bytes=%u", unsigned(err), unsigned(session.received));
    return err;
}

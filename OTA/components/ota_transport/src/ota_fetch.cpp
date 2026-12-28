#include "ota_transport.h"
#include "ota_transport_internal.h"
#include <algorithm>
#include <cstring>
#include "boot_flash_adapter.h"
#include "ota_policy.h"
#include "esp_app_format.h"
#include "esp_console.h"
#include "esp_http_client.h"
#include "task_log.h"
#include "esp_partition.h"
#include "mbedtls/sha256.h"

namespace ota_transport {
namespace {
constexpr char tag[] = "ota_fetch";
constexpr char download_tag[] = "ota_download";
constexpr char storage_tag[] = "ota_storage";
constexpr char verify_tag[] = "ota_verify";
constexpr auto slot = boot_swap::kLayout[4];
constexpr size_t sector = boot_swap::kSectorSize;

constexpr size_t sha256_digest_bytes = 32;

int decode_hex_digit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

bool storage_ok(esp_err_t err, const char *operation, size_t offset, size_t bytes)
{
    if (err == ESP_OK) return true;
    TASK_LOGE(storage_tag, "Secondary %s failed: offset=0x%x bytes=%u err=%s",
             operation, unsigned(offset), unsigned(bytes), esp_err_to_name(err));
    return false;
}

bool stage(esp_http_client_handle_t client, const esp_partition_t *part,
           size_t length, const unsigned char expected[sha256_digest_bytes])
{
    uint8_t buf[1024];
    size_t offset = 0;
    unsigned next_progress = 10;
    const uint8_t magic = ESP_IMAGE_HEADER_MAGIC;
    while (offset < length) {
        const int n = esp_http_client_read(client, reinterpret_cast<char *>(buf),
                                          std::min(sizeof(buf), length - offset));
        if (n <= 0) {
            TASK_LOGE(download_tag, "Transfer interrupted at %u/%u bytes, read=%d",
                     unsigned(offset), unsigned(length), n);
            return false;
        }
        size_t skip = 0;
        if (!offset) {
            if (buf[0] != magic) {
                TASK_LOGE(tag, "Not an ESP image; secondary unchanged");
                return false;
            }
            const size_t erase_len = ((length + sector - 1) / sector) * sector;
            if (!storage_ok(esp_partition_erase_range(part, 0, erase_len), "erase", 0, erase_len))
                return false;
            TASK_LOGI(storage_tag, "Secondary erased: address=0x%x bytes=%u",
                     unsigned(part->address), unsigned(erase_len));
            skip = 1; // Leave header invalid until the stored bytes match the trusted digest.
        }
        if (size_t(n) > skip) {
            const size_t bytes = size_t(n) - skip;
            const auto err = esp_partition_write(part, offset + skip, buf + skip, bytes);
            if (!storage_ok(err, "write", offset + skip, bytes)) return false;
        }
        offset += size_t(n);
        const unsigned progress = unsigned(offset * 100 / length);
        if (progress >= next_progress) {
            TASK_LOGI(download_tag, "Received %u%% (%u/%u bytes)", progress, unsigned(offset), unsigned(length));
            next_progress = (progress / 10 + 1) * 10;
        }
    }
    if (!esp_http_client_is_complete_data_received(client)) {
        TASK_LOGE(download_tag, "HTTP response incomplete; header not committed");
        return false;
    }

    mbedtls_sha256_context sha;
    mbedtls_sha256_init(&sha);
    unsigned char digest[sha256_digest_bytes];
    bool ok = mbedtls_sha256_starts(&sha, 0) == 0;
    for (offset = 0; ok && offset < length;) {
        const size_t n = std::min(sizeof(buf), length - offset);
        ok = storage_ok(esp_partition_read(part, offset, buf, n), "read", offset, n);
        if (!offset) buf[0] = magic;
        ok = ok && mbedtls_sha256_update(&sha, buf, n) == 0;
        offset += n;
    }
    ok = ok && mbedtls_sha256_finish(&sha, digest) == 0;
    mbedtls_sha256_free(&sha);
    if (!ok) {
        TASK_LOGE(verify_tag, "Secondary readback/SHA-256 failed; header not committed");
        return false;
    }
    if (std::memcmp(expected, digest, sizeof(digest)) != 0) {
        TASK_LOGE(verify_tag, "SHA-256 mismatch; header not committed");
        return false;
    }
    TASK_LOGI(verify_tag, "Secondary SHA-256 PASS");
    if (!storage_ok(esp_partition_write(part, 0, &magic, 1), "commit header", 0, 1)) return false;
    if (!ota_verify_candidate(length)) {
        TASK_LOGE(verify_tag, "Image/role/version/length rejected; invalidating secondary");
        storage_ok(esp_partition_erase_range(part, 0, sector), "invalidate", 0, sector);
        return false;
    }
    return true;
}

int fetch(int argc, char **argv)
{
    if (argc != 3 || std::strncmp(argv[1], "http://", 7) ||
        std::strlen(argv[2]) != 2 * sha256_digest_bytes) {
        TASK_LOGE(tag, "Usage: ota_fetch http://host/file.bin SHA256");
        return 1;
    }
    unsigned char expected[sha256_digest_bytes];
    for (unsigned i = 0; i < sizeof(expected); ++i) {
        const int hi = decode_hex_digit(argv[2][2 * i]);
        const int lo = decode_hex_digit(argv[2][2 * i + 1]);
        if (hi < 0 || lo < 0) { TASK_LOGE(tag, "Invalid SHA-256"); return 1; }
        expected[i] = static_cast<unsigned char>(hi * 16 + lo);
    }
    const auto *part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
        static_cast<esp_partition_subtype_t>(slot.subtype), "secondary");
    if (!part || part->address != slot.offset || part->size != slot.size) {
        TASK_LOGE(storage_tag, "Secondary missing or mismatched: expected address=0x%x bytes=%u",
                 unsigned(slot.offset), unsigned(slot.size));
        return 1;
    }
    if (!ota_staging_allowed()) return 1;
    if (!station_ready()) return 1;
    esp_http_client_config_t cfg{};
    cfg.url = argv[1];
    cfg.method = HTTP_METHOD_GET;
    cfg.timeout_ms = 8000;
    cfg.disable_auto_redirect = true;
    auto client = esp_http_client_init(&cfg);
    if (!client) {
        TASK_LOGE(download_tag, "HTTP GET client initialization failed");
        return 1;
    }
    const auto err = esp_http_client_open(client, 0);
    const auto length = err == ESP_OK ? esp_http_client_fetch_headers(client) : -1;
    const int status = esp_http_client_get_status_code(client);
    const bool chunked = err == ESP_OK && esp_http_client_is_chunked_response(client);
    const bool headers_ok = status == 200 && length > 0 && length <= part->size && !chunked;
    TASK_LOGI(tag, "GET status=%d bytes=%lld open=%s", status,
             static_cast<long long>(length), esp_err_to_name(err));
    if (!headers_ok) {
        TASK_LOGE(download_tag, "GET rejected: status=%d length=%lld limit=%u chunked=%d; secondary unchanged",
                 status, static_cast<long long>(length), unsigned(part->size), int(chunked));
    }
    const bool ok = headers_ok && stage(client, part, size_t(length), expected);
    esp_http_client_cleanup(client);
    if (!ok) { TASK_LOGE(tag, "Fetch FAIL; no swap requested"); return 1; }
    TASK_LOGI(tag, "Fetch PASS: secondary SHA-256 and anchor B.1 verified; Idle, no swap");
    return 0;
}
}

void register_fetch()
{
    esp_console_cmd_t cmd{};
    cmd.command = "ota_fetch";
    cmd.help = "Stage firmware B from trusted LAN: ota_fetch URL SHA256";
    cmd.func = fetch;
    ESP_ERROR_CHECK(esp_console_cmd_register(&cmd));
}
}  // namespace ota_transport

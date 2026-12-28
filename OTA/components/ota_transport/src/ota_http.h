#pragma once
#include <stddef.h>
#include <stdint.h>

namespace ota_transport {
enum Error : uint8_t {
    ok = 0, wifi = 1, http_manifest = 2, bad_manifest = 3, wrong_size = 6,
    http_image = 7, sha_mismatch = 8, flash = 10, aborted = 12
};

// HTTP may report success at EOF even when a close-delimited body was cut short.
constexpr uint8_t image_result(uint8_t transport, size_t received, size_t expected)
{
    if (transport) return transport;
    if (received < expected) return http_image;
    return received == expected ? ok : wrong_size;
}

struct Transfer {
    size_t expected; // Zero selects the manifest deadline and error mapping.
    uint8_t (*consume)(void *, const char *, size_t);
    void *context;
};

uint8_t http_get(const char *url, Transfer transfer);
}

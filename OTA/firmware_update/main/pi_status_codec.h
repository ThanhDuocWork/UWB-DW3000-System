#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace pi_status {
inline uint16_t crc16(const uint8_t *p, size_t n)
{
    uint16_t crc = 0xffff;
    while (n--) {
        crc ^= uint16_t(*p++) << 8;
        for (int bit = 0; bit < 8; ++bit)
            crc = uint16_t((crc << 1) ^ ((crc & 0x8000) ? 0x1021 : 0));
    }
    return crc;
}

// Caller owns a buffer of at least 7 + payload length bytes.
inline size_t encode(uint8_t *out, uint8_t cmd, const uint8_t *payload, size_t n)
{
    out[0] = 0xaa; out[1] = 0x55; out[2] = cmd;
    out[3] = uint8_t(n); out[4] = uint8_t(n >> 8);
    std::memcpy(out + 5, payload, n);
    const auto crc = crc16(out + 2, n + 3);
    out[n + 5] = uint8_t(crc); out[n + 6] = uint8_t(crc >> 8);
    return n + 7;
}

inline size_t status_frame(uint8_t *out, uint8_t state, const char *version, size_t version_len)
{
    uint8_t payload[4 + 32 + 1 + 6]{};
    if (version_len > 32) return 0;
    payload[0] = state;
    payload[1] = (state == 3 || state == 4 || state == 5) ? 100 : 0;
    payload[2] = state == 0xff ? 11 : 0;
    payload[3] = uint8_t(version_len);
    std::memcpy(payload + 4, version, version_len);
    payload[4 + version_len] = 6;
    std::memcpy(payload + 5 + version_len, "anchor", 6);
    return encode(out, 0xb2, payload, 11 + version_len);
}

inline size_t reply_frame(uint8_t *out, uint8_t cmd, uint8_t reason, const uint8_t *payload,
                          uint8_t state, const char *version, size_t version_len)
{
    if (reason) {
        const uint8_t nack[] = {cmd, reason};
        return encode(out, 0xff, nack, sizeof(nack));
    }
    if (cmd == 0x31) {
        // Refusal-only milestone: never acknowledge an update we cannot start.
        const bool same = payload[0] == version_len &&
                          std::memcmp(payload + 1, version, version_len) == 0;
        const uint8_t result = same ? 2 : 3;
        return encode(out, 0xb1, &result, 1);
    }
    return status_frame(out, state, version, version_len);
}

class Decoder {
    uint8_t bytes[519]{};
    size_t used = 0;
public:
    void reset() { used = 0; }
    // Payload is valid only during the callback; nonzero reason means NACK.
    template<class F> void push(uint8_t b, F report)
    {
        if (!used && b != 0xaa) return;
        if (used == 1 && b != 0x55) { used = b == 0xaa ? 1 : 0; return; }
        bytes[used++] = b;
        if (used < 5) return;
        const size_t n = bytes[3] | (size_t(bytes[4]) << 8);
        if (n > 512) { reset(); return; }
        if (used != n + 7) return;
        const uint8_t cmd = bytes[2];
        const auto crc = crc16(bytes + 2, n + 3);
        reset();
        if (cmd == 0xff || (cmd >> 4) == 0xb || (cmd >> 4) == 7) return;
        if (bytes[n+5] != uint8_t(crc) || bytes[n+6] != uint8_t(crc >> 8))
            report(cmd, 3, bytes + 5);
        else if (cmd == 0x31) {
            const auto *p = bytes + 5;
            const bool valid = n >= 2 && p[0] != 0 && size_t(p[0]) + 2 <= n &&
                               size_t(p[0]) + 2 + p[1 + p[0]] == n;
            report(cmd, valid ? 0 : 1, p);
        } else if (cmd == 0x32) report(cmd, n ? 1 : 0, bytes + 5);
        else if ((cmd >> 4) != 5) report(cmd, 2, bytes + 5);
    }
};
}

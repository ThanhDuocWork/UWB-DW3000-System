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

class Decoder {
    uint8_t bytes[519]{};
    size_t used = 0;
public:
    void reset() { used = 0; }
    // Callback reason: zero for GET_STATUS, otherwise a protocol NACK reason.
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
            report(cmd, 3);
        else if (cmd == 0x32) report(cmd, n ? 1 : 0);
        else if ((cmd >> 4) != 5) report(cmd, 2);
    }
};
}

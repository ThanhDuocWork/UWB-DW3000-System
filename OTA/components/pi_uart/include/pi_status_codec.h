#pragma once
#include "pi_status_uart.h"
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace pi_status {
constexpr uint8_t trigger_command = 0x31;
constexpr uint8_t status_command = 0x32;
constexpr uint8_t nack_command = 0xff;
constexpr size_t max_payload_bytes = 512;
constexpr size_t header_bytes = 5;
constexpr size_t crc_bytes = 2;

inline bool has_valid_trigger_lengths(const uint8_t *payload, size_t payload_len)
{
    if (payload_len < 2 || payload[0] == 0) return false;
    const size_t url_length_offset = 1U + payload[0];
    if (url_length_offset >= payload_len) return false;
    return url_length_offset + 1 + payload[url_length_offset] == payload_len;
}

inline uint16_t crc16(const uint8_t *data, size_t length)
{
    uint16_t crc = 0xffff;
    for (size_t i = 0; i < length; ++i) {
        crc ^= uint16_t(data[i]) << 8;
        for (int bit = 0; bit < 8; ++bit)
            crc = uint16_t((crc << 1) ^ ((crc & 0x8000) ? 0x1021 : 0));
    }
    return crc;
}

// Caller owns a buffer of at least 7 + payload length bytes.
inline size_t encode(uint8_t *out, uint8_t cmd, const uint8_t *payload, size_t payload_len)
{
    out[0] = 0xaa; out[1] = 0x55; out[2] = cmd;
    out[3] = uint8_t(payload_len);
    out[4] = uint8_t(payload_len >> 8);
    std::memcpy(out + header_bytes, payload, payload_len);
    const size_t crc_offset = header_bytes + payload_len;
    const auto crc = crc16(out + 2, crc_offset - 2);
    out[crc_offset] = uint8_t(crc);
    out[crc_offset + 1] = uint8_t(crc >> 8);
    return crc_offset + crc_bytes;
}

enum class StatusKind : uint8_t { Response = 0xb2, Notification = 0x71 };

inline size_t status_frame(uint8_t *out, uint8_t state, const char *version, size_t version_len,
                           StatusKind kind = StatusKind::Response)
{
    uint8_t payload[4 + 32 + 1 + 6]{};
    if (version_len > 32) return 0;
    payload[0] = state;
    const auto mode = static_cast<State>(state);
    const bool transfer_complete =
        mode == State::SwapRequested || mode == State::Trial || mode == State::Confirmed;
    payload[1] = transfer_complete ? 100 : 0;
    constexpr uint8_t swap_error = 11;
    payload[2] = mode == State::Error ? swap_error : 0;
    payload[3] = uint8_t(version_len);
    std::memcpy(payload + 4, version, version_len);
    payload[4 + version_len] = 6;
    std::memcpy(payload + 5 + version_len, "anchor", 6);
    return encode(out, static_cast<uint8_t>(kind), payload, 11 + version_len);
}

inline size_t reply_frame(uint8_t *out, uint8_t cmd, uint8_t reason, const uint8_t *payload,
                          uint8_t state, const char *version, size_t version_len)
{
    if (reason) {
        const uint8_t nack[] = {cmd, reason};
        return encode(out, nack_command, nack, sizeof(nack));
    }
    if (cmd == trigger_command) {
        // Refusal-only milestone: never acknowledge an update we cannot start.
        const bool same = payload[0] == version_len &&
                          std::memcmp(payload + 1, version, version_len) == 0;
        constexpr uint8_t same_version = 2;
        constexpr uint8_t bad_parameter = 3;
        const uint8_t result = same ? same_version : bad_parameter;
        return encode(out, 0xb1, &result, 1);
    }
    return status_frame(out, state, version, version_len);
}

class Decoder {
    uint8_t bytes[header_bytes + max_payload_bytes + crc_bytes]{};
    size_t used = 0;
public:
    void reset() { used = 0; }
    // Payload is valid only during the callback; nonzero reason means NACK.
    template<class F> void push(uint8_t b, F report)
    {
        if (!used && b != 0xaa) return;
        if (used == 1 && b != 0x55) { used = b == 0xaa ? 1 : 0; return; }
        bytes[used++] = b;
        if (used < header_bytes) return;
        const size_t payload_len = bytes[3] | (size_t(bytes[4]) << 8);
        if (payload_len > max_payload_bytes) { reset(); return; }
        const size_t crc_offset = header_bytes + payload_len;
        if (used != crc_offset + crc_bytes) return;
        const uint8_t cmd = bytes[2];
        const auto crc = crc16(bytes + 2, payload_len + 3);
        const auto *payload = bytes + header_bytes;
        reset();
        const auto command_class = cmd >> 4;
        if (cmd == nack_command) return; // Never NACK a NACK.
        if (bytes[crc_offset] != uint8_t(crc) || bytes[crc_offset + 1] != uint8_t(crc >> 8)) {
            report(cmd, 3, payload);
        } else if (command_class == 0xb || command_class == 7) {
            return;
        } else if (cmd == trigger_command) {
            report(cmd, has_valid_trigger_lengths(payload, payload_len) ? 0 : 1, payload);
        } else if (cmd == status_command) {
            report(cmd, payload_len ? 1 : 0, payload);
        } else if (command_class != 5) {
            report(cmd, 2, payload);
        }
    }
};
}

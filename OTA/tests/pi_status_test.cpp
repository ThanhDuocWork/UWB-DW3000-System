#include "pi_status_codec.h"
#include <cstdlib>

int main()
{
    pi_status::Decoder parser;
    int count = 0;
    unsigned last = 0;
    uint8_t reply[64]{};
    size_t reply_len = 0;
    auto feed = [&](const uint8_t *bytes, size_t n) {
        while (n--) parser.push(*bytes++, [&](uint8_t cmd, uint8_t reason, const uint8_t *payload) {
            ++count; last = (unsigned(cmd) << 8) | reason;
            reply_len = pi_status::reply_frame(reply, cmd, reason, payload, 0, "A.1", 3);
        });
    };
    const uint8_t noise[] = {0, 0xaa, 0xaa, 0x55, 0x32, 1, 2};
    uint8_t request[] = {0xaa,0x55,0x32,0,0,0x59,0x67};
    feed(noise, sizeof(noise));
    feed(request, 3); feed(request + 3, 4);
    feed(request, 7);
    if (count != 2 || last != 0x3200) return EXIT_FAILURE;
    request[5] ^= 1;
    feed(request, 7);
    if (count != 3 || last != 0x3203) return EXIT_FAILURE;
    uint8_t out[64], payload[] = {1};
    feed(out, pi_status::encode(out, 0x32, payload, 1));
    if (last != 0x3201) return EXIT_FAILURE;
    const uint8_t expected[] = {0xaa,0x55,0xb2,14,0,0,0,0,3,65,46,49,6,97,110,99,104,111,114,0xd0,0x8d};
    if (pi_status::status_frame(out, 0, "A.1", 3) != sizeof(expected) ||
        std::memcmp(out, expected, sizeof(expected))) return EXIT_FAILURE;
    const uint8_t trial[] = {0xaa,0x55,0xb2,14,0,4,100,0,3,65,46,50,6,97,110,99,104,111,114,0x15,0xca};
    if (pi_status::status_frame(out, 4, "A.2", 3) != sizeof(trial) ||
        std::memcmp(out, trial, sizeof(trial))) return EXIT_FAILURE;
    struct TriggerCase {
        uint8_t payload[5];
        bool same_version;
    };
    const TriggerCase triggers[] = {
        {{3,'A','.','1',0}, true},
        {{8,'A','.','1',0}, false}, // Truncated version.
        {{3,'A','.','1',1}, false}, // Truncated URL.
    };
    const uint8_t same[] = {0xaa,0x55,0xb1,1,0,2,0xd7,0x14};
    request[5] ^= 1; // Restore valid GET_STATUS.
    for (const auto &test : triggers) {
        feed(out, pi_status::encode(out, 0x31, test.payload, sizeof(test.payload)));
        if (test.same_version) {
            if (reply_len != sizeof(same) || std::memcmp(reply, same, sizeof(same))) return EXIT_FAILURE;
        } else if (reply_len != 9 || reply[2] != 0xff || reply[5] != 0x31 || reply[6] != 1) {
            return EXIT_FAILURE;
        }
        feed(request, sizeof(request));
        if (reply_len != sizeof(expected) || std::memcmp(reply, expected, sizeof(expected))) return EXIT_FAILURE;
    }
    const uint8_t other_version[] = {3,'A','.','2',0};
    const uint8_t bad_param[] = {0xaa,0x55,0xb1,1,0,3,0xf6,0x04};
    feed(out, pi_status::encode(out, 0x31, other_version, sizeof(other_version)));
    if (reply_len != sizeof(bad_param) || std::memcmp(reply, bad_param, sizeof(bad_param))) return EXIT_FAILURE;
    // Independent UART vectors. Check response count as well as bytes to detect stale replies.
    const uint8_t empty_version[] = {0xaa,0x55,0x31,2,0,0,0,0xdb,0x5a};
    const uint8_t missing_url_length[] = {0xaa,0x55,0x31,4,0,3,'A','.','1',0x59,0xa4};
    const uint8_t malformed[] = {0xaa,0x55,0xff,2,0,0x31,1,0x4e,0x80};
    const uint8_t unknown[] = {0xaa,0x55,0x44,0,0,0xf1,0x0d};
    const uint8_t unsupported[] = {0xaa,0x55,0xff,2,0,0x44,2,0x81,0x47};
    const uint8_t corrupt_trigger[] = {0xaa,0x55,0x31,5,0,3,'A','.','1',0,0x0e,0x14};
    const uint8_t crc_error[] = {0xaa,0x55,0xff,2,0,0x31,3,0x0c,0xa0};
    auto check_exchange = [&](const auto &input, const auto &response) {
        const int before = count;
        feed(input, sizeof(input));
        if (count != before + 1 || reply_len != sizeof(response) ||
            std::memcmp(reply, response, sizeof(response))) return false;
        feed(request, sizeof(request));
        return count == before + 2 && reply_len == sizeof(expected) &&
               !std::memcmp(reply, expected, sizeof(expected));
    };
    if (!check_exchange(empty_version, malformed) ||
        !check_exchange(missing_url_length, malformed) ||
        !check_exchange(unknown, unsupported) ||
        !check_exchange(corrupt_trigger, crc_error)) return EXIT_FAILURE;

    auto check_crc_policy = [&](const auto &frame, bool expect_nack) {
        const int before = count;
        feed(frame, sizeof(frame));
        if (count != before) return false;
        std::memcpy(out, frame, sizeof(frame));
        out[sizeof(frame) - 1] ^= 1;
        feed(out, sizeof(frame));
        if (!expect_nack) return count == before;
        return count == before + 1 && reply_len == 9 && reply[2] == 0xff &&
               reply[5] == frame[2] && reply[6] == 3;
    };
    // Pi4 B0 golden vector, including the CRC for command 0x71.
    const uint8_t notification[] = {0xaa,0x55,0x71,14,0,0,0,0,3,'A','.','1',
                                    6,'a','n','c','h','o','r',0xfa,0x34};
    if (pi_status::status_frame(out, 0, "A.1", 3, pi_status::StatusKind::Notification) != sizeof(notification) ||
        std::memcmp(out, notification, sizeof(notification))) return EXIT_FAILURE;
    if (pi_status::status_frame(out, 4, "B.1", 3, pi_status::StatusKind::Notification) != sizeof(notification) ||
        out[2] != 0x71 || out[5] != 4 || out[6] != 100 || std::memcmp(out + 9, "B.1", 3)) return EXIT_FAILURE;
    if (!check_crc_policy(expected, true) || !check_crc_policy(notification, true) ||
        !check_crc_policy(malformed, false) || !check_exchange(request, expected)) return EXIT_FAILURE;
    return EXIT_SUCCESS;
}

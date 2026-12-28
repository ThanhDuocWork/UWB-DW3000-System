#include "pi_status_codec.h"
#include "pi_status_session.h"
#include <cstdlib>
#include <cstdio>

#define CHECK(condition) do { if (!(condition)) { \
    std::fprintf(stderr, "line %d: %s\n", __LINE__, #condition); return false; \
} } while (false)

static bool test_session()
{
    using namespace pi_status;
    Session session;
    Decoder decoder(true);
    uint8_t target[] = {3,'A','.','2',8,'h','t','t','p',':','/','/','a'};
    uint8_t frame[519]{};
    uint8_t response[64]{};
    int starts = 0;
    bool ready = false;
    bool sent = true;
    size_t response_len = 0;
    auto receive = [&](const uint8_t *bytes, size_t size) {
        response_len = 0;
        while (size--) decoder.push(*bytes++, [&](uint8_t cmd, uint8_t reason, const uint8_t *payload) {
            if (reason) {
                response_len = reply_frame(response, cmd, reason, payload, 0, "A.1", 3);
            } else if (cmd == trigger_command) {
                if (session.trigger(payload, "A.1", 3, ready, [&](Result result) {
                    const uint8_t value = uint8_t(result);
                    response_len = encode(response, 0xb1, &value, 1);
                    return sent;
                })) ++starts;
            } else if (cmd == abort_command && session.abort()) {
                response_len = status_frame(response, session.status(), "A.1", 3, StatusKind::Notification);
            }
        });
    };
    auto trigger = [&](uint8_t result) {
        receive(frame, encode(frame, 0x31, target, sizeof(target)));
        return response_len == 8 && response[2] == 0xb1 && response[5] == result;
    };
    auto matches = [&](const auto &golden, StatusKind kind) {
        return status_frame(response, session.status(), "A.1", 3, kind) == sizeof(golden) &&
               !std::memcmp(response, golden, sizeof(golden));
    };
    CHECK(trigger(1) && !starts && session.status().error == 11);
    session.publish(State::Idle);
    ready = true;
    sent = false;
    CHECK(trigger(0) && !starts && !session.active());
    sent = true;
    target[12] = 0;
    CHECK(trigger(3) && !starts);
    target[12] = 'a';
    CHECK(trigger(0) && starts == 1);
    const uint8_t preparation[] = {0xaa,0x55,0xb2,14,0,1,0,0,3,65,46,49,6,97,110,99,104,111,114,0xb1,0xf6};
    CHECK(matches(preparation, StatusKind::Response));
    CHECK(!session.progress(10, 0) && !session.verifying() && !session.periodic(20000, 1000));
    CHECK(trigger(0) && starts == 1);
    target[12] = 'b';
    CHECK(trigger(1) && !std::strcmp(session.url(), "http://a"));
    target[12] = 'a';
    target[3] = '1';
    CHECK(trigger(1) && !std::strcmp(session.version(), "A.2"));
    session.finish(5);
    CHECK(trigger(2) && starts == 1);
    const uint8_t abort_frame[] = {0xaa,0x55,0x51,0,0,0x62,0xa5};
    receive(abort_frame, sizeof(abort_frame));
    CHECK(response_len == 21 && response[2] == 0x71 && response[5] == 255 && response[7] == 5);
    target[3] = '2';
    CHECK(trigger(0) && starts == 2 && session.status().error == 0);
    CHECK(session.progress(0, 100));
    const uint8_t zero[] = {0xaa,0x55,0x71,14,0,1,0,0,3,65,46,49,6,97,110,99,104,111,114,0x9b,0x4f};
    CHECK(matches(zero, StatusKind::Notification));
    CHECK(!session.progress(10, 200) && !session.progress(40, 900));
    CHECK(!session.periodic(1099, 1000) && session.periodic(1100, 1000));
    const uint8_t forty[] = {0xaa,0x55,0x71,14,0,1,40,0,3,65,46,49,6,97,110,99,104,111,114,0xa9,0x69};
    CHECK(matches(forty, StatusKind::Notification) && !session.periodic(2200, 1000));
    CHECK(session.verifying() && session.status().percent == 100);
    CHECK(trigger(0) && starts == 2 && session.status().state == State::Verifying);
    receive(frame, encode(frame, 0x51, target, 1));
    CHECK(!response_len && !session.cancelled());
    receive(abort_frame, sizeof(abort_frame));
    CHECK(!response_len && session.cancelled() && session.active());
    CHECK(trigger(0) && starts == 2 && session.cancelled());
    session.finish(12);
    CHECK(trigger(0) && starts == 3 && !session.cancelled());
    receive(abort_frame, sizeof(abort_frame));
    CHECK(session.cancelled() && !session.progress(0, 0));
    session.finish(10);
    CHECK(session.status().state == State::Error && session.status().error == 10);
    CHECK(trigger(0));
    receive(abort_frame, sizeof(abort_frame));
    session.finish(7); // HTTP failed just before UART accepted the abort.
    CHECK(session.status().state == State::Idle && session.status().error == 12);
    const uint8_t errors[] = {1,2,3,4,5,6,7,8,13};
    for (uint8_t error : errors) {
        CHECK(trigger(0) && !session.cancelled());
        session.finish(error);
        CHECK(session.status().state == State::Error && session.status().error == error);
    }
    uint8_t maximum[512];
    std::memset(maximum, 'x', sizeof(maximum));
    maximum[0] = maximum[256] = 255;
    std::memcpy(maximum + 257, "http://", 7);
    receive(frame, encode(frame, 0x31, maximum, sizeof(maximum)));
    CHECK(session.active() && std::strlen(session.version()) == 255 && std::strlen(session.url()) == 255);
    CHECK(session.progress(0, 0));
    receive(abort_frame, sizeof(abort_frame));
    CHECK(session.cancelled() && !response_len);
    session.finish(12);
    target[3] = '1';
    CHECK(trigger(2));
    const uint8_t aborted[] = {0xaa,0x55,0x71,14,0,0,0,12,3,65,46,49,6,97,110,99,104,111,114,0x86,0x22};
    CHECK(matches(aborted, StatusKind::Notification));
    return true;
}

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
    return test_session() ? EXIT_SUCCESS : EXIT_FAILURE;
}

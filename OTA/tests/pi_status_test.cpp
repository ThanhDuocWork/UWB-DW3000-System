#include "pi_status_codec.h"
#include <cstdlib>

int main()
{
    pi_status::Decoder parser;
    int count = 0;
    unsigned last = 0;
    auto feed = [&](const uint8_t *bytes, size_t n) {
        while (n--) parser.push(*bytes++, [&](uint8_t cmd, uint8_t reason) {
            ++count; last = (unsigned(cmd) << 8) | reason;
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
    return EXIT_SUCCESS;
}

#include "uwb_frame_codec.h"

namespace uwb {

// One frame-type byte followed by two little-endian 16-bit addresses.
static constexpr size_t kHeaderSize = 5U;

size_t encode_frame(const Frame &frame, uint8_t *buffer, size_t buffer_size)
{
    if (buffer == nullptr || buffer_size < kHeaderSize + frame.payload_size ||
        frame.payload_size > frame.payload.size()) {
        return 0;
    }

    buffer[0] = static_cast<uint8_t>(frame.type);
    buffer[1] = static_cast<uint8_t>(frame.src & 0xffU);
    buffer[2] = static_cast<uint8_t>((frame.src >> 8) & 0xffU);
    buffer[3] = static_cast<uint8_t>(frame.dst & 0xffU);
    buffer[4] = static_cast<uint8_t>((frame.dst >> 8) & 0xffU);

    for (size_t i = 0; i < frame.payload_size; ++i) {
        buffer[kHeaderSize + i] = frame.payload[i];
    }

    return kHeaderSize + frame.payload_size;
}

bool decode_frame(const uint8_t *buffer, size_t size, Frame &frame)
{
    if (buffer == nullptr || size < kHeaderSize || size > kHeaderSize + frame.payload.size() ||
        buffer[0] > static_cast<uint8_t>(FrameType::Final)) {
        return false;
    }

    frame.type = static_cast<FrameType>(buffer[0]);
    frame.src = static_cast<Address>(buffer[1] | (buffer[2] << 8));
    frame.dst = static_cast<Address>(buffer[3] | (buffer[4] << 8));
    frame.payload_size = static_cast<uint8_t>(size - kHeaderSize);
    for (size_t i = 0; i < frame.payload_size; ++i) {
        frame.payload[i] = buffer[kHeaderSize + i];
    }

    return true;
}

}  // namespace uwb

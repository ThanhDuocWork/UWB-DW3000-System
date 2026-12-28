#pragma once
#include <cstdint>

namespace firmware_update {
using Download = uint8_t (*)(const char *version, const char *url);
void start(Download download = nullptr);
}

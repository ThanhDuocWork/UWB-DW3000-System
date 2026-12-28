#pragma once
#include <cstdint>

namespace pi_status {
enum class State : uint8_t { Idle = 0, Downloading = 1, Verifying = 2, SwapRequested = 3,
                             Trial = 4, Confirmed = 5, RolledBack = 6, Error = 0xff };
// Register before start only with a ready journal. Return the error after cleanup.
using Download = uint8_t (*)(const char *version, const char *url);
void set_download(Download download);
bool cancelled();
void progress(uint8_t percent);
void verifying();
void publish(State state);
void start(State initial);
}

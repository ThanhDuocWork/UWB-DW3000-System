#pragma once
#include <cstdint>

namespace pi_status {
enum class State : uint8_t { Idle = 0, SwapRequested = 3, Trial = 4, Confirmed = 5, Error = 0xff };
void publish(State state);
void start(State initial);
}

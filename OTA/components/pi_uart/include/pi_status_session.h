#pragma once
#include "pi_status_codec.h"
#include <atomic>

namespace pi_status {
enum class Result : uint8_t { Accepted, Busy, SameVersion, BadParam };

// UART and download task serialize all operations except cancellation polling.
class Session {
    Status current = published_status(State::Error);
    char target[256]{};
    char manifest[256]{};
    std::atomic<bool> stopping{false};
    bool validated = false;
    uint8_t last_step = 0;
    uint32_t last_tick = 0;

    Result classify(const uint8_t *payload, const char *running, size_t length, bool ready) const
    {
        const size_t n = payload[0];
        const size_t m = payload[n + 1];
        const auto *url = payload + n + 2;
        if (active()) {
            const bool retry = n == std::strlen(target) && m == std::strlen(manifest) &&
                !std::memcmp(payload + 1, target, n) && !std::memcmp(url, manifest, m);
            return retry ? Result::Accepted : Result::Busy;
        }
        if (n == length && !std::memcmp(payload + 1, running, n)) return Result::SameVersion;
        if (!ready || current.state == State::Trial || current.state == State::SwapRequested)
            return Result::Busy;
        if (m <= 7 || std::memcmp(url, "http://", 7) || std::memchr(url, 0, m) ||
            std::memchr(payload + 1, 0, n)) return Result::BadParam;
        return Result::Accepted;
    }

public:
    bool active() const { return current.state == State::Downloading || current.state == State::Verifying; }
    Status status() const { return current; }
    void publish(State state) { if (!active()) current = published_status(state); }
    bool cancelled() const { return stopping.load(); }
    const char *version() const { return target; }
    const char *url() const { return manifest; }

    // Decoder has checked both string lengths. Only a newly sent acceptance wakes the worker.
    template<class Send>
    bool trigger(const uint8_t *payload, const char *running, size_t length, bool ready, Send send)
    {
        const Result result = classify(payload, running, length, ready);
        if (!send(result) || result != Result::Accepted || active()) return false;
        const size_t n = payload[0];
        const size_t m = payload[n + 1];
        std::memcpy(target, payload + 1, n);
        target[n] = 0;
        std::memcpy(manifest, payload + n + 2, m);
        manifest[m] = 0;
        stopping.store(false);
        validated = false;
        last_step = 0;
        current = {State::Downloading, 0, 0};
        return true;
    }

    // True means send the current notification immediately.
    bool abort()
    {
        if (!active()) return true;
        stopping.store(true);
        return false;
    }

    bool progress(uint8_t percent, uint32_t tick)
    {
        if (current.state != State::Downloading || cancelled() || percent > 100) return false;
        if (validated) {
            if (percent > current.percent) current.percent = percent;
            return false;
        }
        if (percent != 0) return false;
        validated = true;
        last_tick = tick;
        return true;
    }

    bool periodic(uint32_t tick, uint32_t interval)
    {
        const uint8_t step = current.percent / 10;
        if (current.state != State::Downloading || cancelled() || step <= last_step ||
            tick - last_tick < interval) return false;
        last_step = step;
        last_tick = tick;
        return true;
    }

    bool verifying()
    {
        if (!validated || current.state != State::Downloading || cancelled()) return false;
        current = {State::Verifying, 100, 0};
        return true;
    }

    void finish(uint8_t error)
    {
        constexpr uint8_t aborted = 12;
        constexpr uint8_t flash_error = 10;
        // A 51 can arrive after cleanup but before the worker acquires the session lock.
        if (cancelled() && error != flash_error) error = aborted;
        current = {error == aborted ? State::Idle : State::Error, 0, error};
    }
};
}

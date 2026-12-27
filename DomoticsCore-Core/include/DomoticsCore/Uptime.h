#ifndef DOMOTICS_CORE_UPTIME_H
#define DOMOTICS_CORE_UPTIME_H

/**
 * @file Uptime.h
 * @brief The device's uptime, past the wrap of a board's 32-bit millis().
 *
 * On a board `millis()` is 32 bits and wraps after 49 days 17 h, so a bare
 * `millis() / 1000` starts again from zero. Uptime keeps the last 32-bit
 * reading and counts the wraps: each time the clock reads less than the time
 * before, one more wrap has passed. Core::loop() notes the clock at each
 * pass, and reading the uptime notes it too, so a wrap is seen as long as the
 * clock is noted at least once every 49.7 days.
 *
 * The host's clock is 64 bits wide; the reading is narrowed to 32 bits before
 * it is compared, so the host behaves as a board.
 *
 * Limit: a device whose loop is not called, nor its uptime read, for 49.7
 * days misses a wrap.
 */

#include <stdint.h>
#include <DomoticsCore/Platform_HAL.h>

namespace DomoticsCore {

class Uptime {
public:
    /** @brief Notes the clock now and returns the uptime in milliseconds. */
    static uint64_t note() { return noteMillis(static_cast<uint32_t>(HAL::Platform::getMillis())); }

    /** @brief Notes a 32-bit clock reading; returns the uptime in milliseconds. */
    static uint64_t noteMillis(uint32_t nowMs) {
        State& s = state();
        if (nowMs < s.lastMs) ++s.wraps;
        s.lastMs = nowMs;
        return (static_cast<uint64_t>(s.wraps) << 32) | nowMs;
    }

    /** @brief The uptime in milliseconds; notes the clock. */
    static uint64_t ms() { return note(); }

    /** @brief The uptime in whole seconds; notes the clock. 32 bits hold 136 years. */
    static uint32_t seconds() { return static_cast<uint32_t>(note() / 1000ULL); }

    /** @brief Forgets the readings and the wraps: for tests that restart the clock. */
    static void resetForTest() { state() = State(); }

private:
    struct State {
        uint32_t lastMs = 0;
        uint32_t wraps = 0;
    };
    // One state for the whole program: a function-local static of an inline
    // function is shared by every translation unit.
    static State& state() {
        static State s;
        return s;
    }
};

} // namespace DomoticsCore

#endif // DOMOTICS_CORE_UPTIME_H

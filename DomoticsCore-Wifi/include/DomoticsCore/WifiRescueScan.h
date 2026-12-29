#pragma once

#include <stdint.h>

namespace DomoticsCore {
namespace HAL {
namespace WiFiHAL {

// How long a search beside the rescue AP returns to the AP's channel between
// two channels it searches: 150 ms, the most ESP-IDF allows (30 ms by
// default). Measured on real boards (espressif32 8.0.0, #555, joins from
// another ESP32), a join started during a search worked at the first try more
// often (ESP32-C3: 14 of 20 against 3 of 20; ESP32: 25 of 26 against 2 of
// 10), but can still be refused: the client tries again. Such a search takes
// about 4.5 s instead of 2.9 s; the page's network list, up to about 7.9 s
// instead of 5.1 s.
constexpr uint8_t RESCUE_HOME_CHANNEL_DWELL_MS = 150; // the IDF field is a uint8_t

/**
 * The station's scan parameters while an AP is open beside it.
 *
 * Params is the platform's scan parameter struct, with a
 * `home_chan_dwell_time` field (ESP-IDF: wifi_scan_default_params_t). get and
 * set read and write the station's current ones, returning true on success.
 * Turned on, the current parameters are kept, and set again with only the
 * dwell time changed; turned off, the kept ones come back. Parameters the
 * application set before turning on thus come back as it set them; ones it
 * sets while on are overwritten by the kept ones when turned off. A set that
 * fails (the radio busy with a scan) leaves the state as it was: the next
 * call with the same value tries again.
 */
template <typename Params>
class RescueScanDwell {
public:
    template <typename Get, typename Set>
    void apply(bool on, Get get, Set set) {
        if (on == on_) return;
        if (on) {
            Params current = {};
            if (!get(&current)) return;
            Params changed = current;
            changed.home_chan_dwell_time = RESCUE_HOME_CHANNEL_DWELL_MS;
            if (!set(&changed)) return;
            saved_ = current;
            on_ = true;
        } else {
            if (!set(&saved_)) return;
            on_ = false;
        }
    }
    bool on() const { return on_; }

private:
    bool on_ = false;
    Params saved_ = {};
};

} // namespace WiFiHAL
} // namespace HAL
} // namespace DomoticsCore

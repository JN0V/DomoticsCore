#pragma once

// Fake of ESP-IDF's lwIP dns.h, for esp32_fakes.h's suites: dns_clear_cache()
// writes down whether lwIP's core lock was held, as lwIP's thread-safety check
// asserts on a board when it is not (issue #577).

#include <string>
#include "../esp32_fakes.h"

inline void dns_clear_cache() {
    auto& c = esp32_fakes::calls;
    if (c.coreLocked) {
        ++c.lockedCacheClears;
        c.trace += "dns_clear_cache(locked) ";
    } else {
        ++c.unlockedCacheClears;
        c.trace += "dns_clear_cache(unlocked) ";
    }
}

#pragma once

// Fake of the Arduino core's Network.h (cores 3 and later), for esp32_fakes.h's
// suites. NetworkManager::hostByName() runs in the core's order (3.0.7 to
// 4.0.0): a literal returns at once; otherwise, if any interface's IPv4 or
// global IPv6 state changed since the last name, lwIP's DNS cache is cleared,
// from the caller's task with no lock (what asserts on a board, issue #577);
// then the name is looked up.

#include <string>
#include "IPAddress.h"
#include "esp32_fakes.h"

class NetworkManager {
public:
    int hostByName(const char* aHostname, IPAddress& aResult) {
        if (aResult.fromString(aHostname)) return 1;
        auto& c = esp32_fakes::calls;
        if (c.coreSawIPv4 != c.hasIPv4 || c.coreSawGlobalIPv6 != c.hasGlobalIPv6) {
            c.coreSawIPv4 = c.hasIPv4;
            c.coreSawGlobalIPv6 = c.hasGlobalIPv6;
            ++c.unlockedCacheClears;
            c.trace += "dns_clear_cache(unlocked) ";
        }
        c.trace += std::string("hostByName(") + aHostname + ") ";
        if (c.dnsFails) return 0;
        aResult = IPAddress(esp32_fakes::kResolvedAddress);
        return 1;
    }
};

inline NetworkManager Network;

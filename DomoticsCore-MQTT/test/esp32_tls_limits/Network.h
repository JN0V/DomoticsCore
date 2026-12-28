#pragma once

// Fake of the Arduino core's Network.h (cores 3 and later), for esp32_fakes.h's
// suites: NetworkManager::hostByName() writes down the name and whether lwIP's
// core lock was held, the way the real one may call dns_clear_cache().

#include <string>
#include "esp32_fakes.h"

class IPAddress {
public:
    IPAddress() = default;
};

class NetworkManager {
public:
    int hostByName(const char* aHostname, IPAddress&, bool = false) {
        esp32_fakes::calls.trace += std::string("hostByName(") + aHostname +
                                    (esp32_fakes::calls.coreLockDepth > 0 ? ",locked) " : ",unlocked) ");
        return 1;
    }
};

inline NetworkManager Network;

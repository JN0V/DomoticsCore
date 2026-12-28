#pragma once

/**
 * @file esp32_fakes.h
 * @brief What the fake ESP32 clients were told, for the suites of this folder.
 *
 * The suites compile the real MQTT_ESP32.h on the host: the fake
 * WiFiClientSecure.h and PubSubClient.h beside this file stand for the
 * Arduino core's and the library's, and write here each limit they are given,
 * as the value and the unit the real call takes. A value of -1 is a call
 * never made. The fake Network.h and lwip/tcpip.h write the order of the name
 * lookups and of lwIP's core lock around a connect (issue #577).
 */

#include <cstdint>
#include <string>

namespace esp32_fakes {

struct Calls {
    // Core 2.x: WiFiClientSecure::setTimeout(seconds), the TCP wait.
    long tcpTimeoutSeconds = -1;
    // Cores 3 and 4: NetworkClient::setConnectionTimeout(ms), the TCP wait.
    long connectionTimeoutMs = -1;
    // Cores 3 and 4: Stream::setTimeout(ms), the wait of a read, not of TCP.
    long streamTimeoutMs = -1;
    // Every core: WiFiClientSecure::setHandshakeTimeout(seconds).
    long handshakeTimeoutSeconds = -1;
    // PubSubClient::setSocketTimeout(seconds), the wait for CONNACK.
    long socketTimeoutSeconds = -1;
    const char* caCert = nullptr;
    // lwIP's core lock: how deep it is held now (fake lwip/tcpip.h).
    int coreLockDepth = 0;
    // In order: "lock ", "unlock ", "hostByName(<name>,locked|unlocked) "
    // (fake Network.h, cores 3 and 4) and "connect " (fake PubSubClient.h).
    std::string trace;
};

inline Calls calls;

inline void reset() { calls = Calls{}; }

} // namespace esp32_fakes

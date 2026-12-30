#pragma once

/**
 * @file esp32_fakes.h
 * @brief What the fake ESP32 clients were told, for the suites of this folder.
 *
 * The suites compile the real MQTT_ESP32.h on the host: the fake
 * WiFiClientSecure.h and PubSubClient.h beside this file stand for the
 * Arduino core's and the library's, and write here each limit they are given,
 * as the value and the unit the real call takes. A value of -1 is a call
 * never made. The fake clients, Network.h and the lwip/ fakes write the order
 * of the name lookups, of lwIP's DNS cache clears and of the connections
 * around a connect, and the fake core's view of the addresses (issue #577).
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
    // The interfaces' addresses now: any IPv4, any global IPv6 (a join, a
    // loss, a late address change them).
    bool hasIPv4 = false;
    bool hasGlobalIPv6 = false;
    // The same, as the core's hostByName() saw them at its last name.
    bool coreSawIPv4 = false;
    bool coreSawGlobalIPv6 = false;
    // dns_clear_cache() calls made from the caller's task, unlocked (the
    // core's, or lwip/dns.h's with no lock held).
    int unlockedCacheClears = 0;
    // lwip/dns.h's dns_clear_cache() calls made with lwIP's core lock held.
    int lockedCacheClears = 0;
    // lwIP's core lock, as lwip/tcpip.h's LOCK_TCPIP_CORE() and
    // UNLOCK_TCPIP_CORE() leave it; a lock taken twice or given unheld is a
    // misuse, and so is a getaddrinfo() under it (it waits on the TCP/IP
    // thread, which needs the lock: a deadlock on a board).
    bool coreLocked = false;
    int lockMisuses = 0;
    // Every lookup fails.
    bool dnsFails = false;
    // In order: "connect " (PubSubClient), "hostByName(<name>) " and
    // "dns_clear_cache(unlocked) " (the core's, cores 3 and 4, or lwIP's with
    // no lock), "lock ", "dns_clear_cache(locked) " and "unlock " (lwIP's),
    // "hostByName2(<name>) " (core 2's), "getaddrinfo(<name>) " (lwIP's),
    // "tcp(<ip>:<port>) " and "tls(<ip>:<port>,<name>,<ca>) " (the clients).
    std::string trace;
};

// What every successful lookup answers: 10.0.0.10, in network order.
constexpr uint32_t kResolvedAddress = 10u | (10u << 24);

inline Calls calls;

inline void reset() { calls = Calls{}; }

} // namespace esp32_fakes

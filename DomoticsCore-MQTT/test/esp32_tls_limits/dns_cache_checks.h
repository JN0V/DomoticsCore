#pragma once

/**
 * @file dns_cache_checks.h
 * @brief The broker's lookup and lwIP's DNS cache, read on the host (issue #577).
 *
 * On Arduino cores 3 and later, NetworkManager::hostByName() clears lwIP's DNS
 * cache with no lock the first time a name is asked after the interfaces' IPv4
 * or global IPv6 state changed; from loop(), while esp_sntp's own lookup is
 * under way, lwIP asserts and the board restarts. A literal returns before that
 * check. The fake Network.h runs the core's order; MQTT_ESP32.h resolves the
 * broker's name through lwIP's getaddrinfo() instead, so the core clears
 * nothing, at the first join or after the Wi-Fi came back. Core 2 has no such
 * clear and is left as it was: the client looks the name up itself.
 *
 * Each suite including this file holds its own esp_arduino_version.h.
 */

#include <unity.h>
#include <string>
#include <DomoticsCore/Platform_HAL.h>

// Platform_HAL.h above is the host's; MQTT_HAL.h below routes to the ESP32 HAL.
#define ARDUINO_ARCH_ESP32 1
#include <DomoticsCore/MQTT_HAL.h>

#include "esp32_fakes.h"

using DomoticsCore::HAL::MQTT::MQTTClientImpl;

void setUp() { esp32_fakes::reset(); }
void tearDown() {}

namespace {

const char kCa[] = "-----BEGIN CERTIFICATE-----\n";

/// What one connect to broker.local:<port> writes down, on this core.
std::string byName(const char* transport) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    return std::string("connect getaddrinfo(broker.local) ") + transport + " ";
#else
    return std::string("connect hostByName2(broker.local) ") + transport + " ";
#endif
}

} // namespace

// Given MQTT to a broker by name, When the board has just joined the Wi-Fi
// (the addresses changed) and the client connects, Then the core never clears
// lwIP's DNS cache, and the client connects to the address found.
void test_first_connect_after_the_join_clears_no_cache() {
    esp32_fakes::calls.hasIPv4 = true;
    MQTTClientImpl client(false, nullptr);
    client.setServer("broker.local", 1883);
    client.connect("id");
    TEST_ASSERT_EQUAL_STRING(byName("tcp(10.0.0.10:1883)").c_str(), esp32_fakes::calls.trace.c_str());
    TEST_ASSERT_EQUAL_INT(0, esp32_fakes::calls.unlockedCacheClears);
}

// Given the same board, When the Wi-Fi goes and comes back, and an IPv6
// address comes late, Then each reconnect clears nothing either.
void test_reconnects_after_the_wifi_came_back_clear_no_cache() {
    MQTTClientImpl client(false, nullptr);
    client.setServer("broker.local", 1883);
    esp32_fakes::calls.hasIPv4 = true;
    client.connect("id");
    esp32_fakes::calls.hasIPv4 = false;  // the Wi-Fi is lost
    client.connect("id");
    esp32_fakes::calls.hasIPv4 = true;   // and back
    client.connect("id");
    esp32_fakes::calls.hasGlobalIPv6 = true;  // a late IPv6 address
    client.connect("id");
    TEST_ASSERT_EQUAL_INT(0, esp32_fakes::calls.unlockedCacheClears);
}

// Given TLS, Then the broker's name still goes to the TLS client beside the
// address, with the CA: the certificate is checked against the name.
void test_tls_connect_keeps_the_broker_name_and_ca() {
    esp32_fakes::calls.hasIPv4 = true;
    MQTTClientImpl client(true, kCa);
    client.setServer("broker.local", 8883);
    client.connect("id");
    TEST_ASSERT_EQUAL_STRING(byName("tls(10.0.0.10:8883,broker.local,ca)").c_str(),
                             esp32_fakes::calls.trace.c_str());
    TEST_ASSERT_EQUAL_INT(0, esp32_fakes::calls.unlockedCacheClears);
}

// Every connect form goes the same way.
void test_every_connect_form_resolves_the_same_way() {
    esp32_fakes::calls.hasIPv4 = true;
    MQTTClientImpl client(false, nullptr);
    client.setServer("broker.local", 1883);
    client.connect("id", "user", "pass");
    client.connect("id", nullptr, nullptr, "will/topic", 1, true, "offline");
    const std::string once = byName("tcp(10.0.0.10:1883)");
    TEST_ASSERT_EQUAL_STRING((once + once).c_str(), esp32_fakes::calls.trace.c_str());
    TEST_ASSERT_EQUAL_INT(0, esp32_fakes::calls.unlockedCacheClears);
}

// A broker given as an address is not looked up.
void test_broker_by_address_is_not_looked_up() {
    esp32_fakes::calls.hasIPv4 = true;
    MQTTClientImpl client(false, nullptr);
    client.setServer("192.168.1.20", 1883);
    client.connect("id");
    TEST_ASSERT_EQUAL_STRING("connect tcp(192.168.1.20:1883) ", esp32_fakes::calls.trace.c_str());
}

// A name that is not found opens no connection.
void test_name_not_found_opens_no_connection() {
    esp32_fakes::calls.hasIPv4 = true;
    esp32_fakes::calls.dnsFails = true;
    MQTTClientImpl client(true, kCa);
    client.setServer("broker.local", 8883);
    TEST_ASSERT_FALSE(client.connect("id"));
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    TEST_ASSERT_EQUAL_STRING("connect getaddrinfo(broker.local) ", esp32_fakes::calls.trace.c_str());
#else
    TEST_ASSERT_EQUAL_STRING("connect hostByName2(broker.local) ", esp32_fakes::calls.trace.c_str());
#endif
}

// No name is asked outside a connect.
void test_no_lookup_outside_a_connect() {
    MQTTClientImpl client(false, nullptr);
    client.setServer("broker.local", 1883);
    client.loop();
    client.disconnect();
    TEST_ASSERT_EQUAL_STRING("", esp32_fakes::calls.trace.c_str());
}

#if ESP_ARDUINO_VERSION_MAJOR >= 3
// The fake core runs the real one's order, which is why the cure cannot ask it
// anything: a literal clears nothing, and the next name, once the addresses
// changed, clears with no lock.
void test_fake_core_clears_on_a_name_not_on_a_literal() {
    IPAddress ip;
    esp32_fakes::calls.hasIPv4 = true;
    Network.hostByName("127.0.0.1", ip);
    TEST_ASSERT_EQUAL_INT(0, esp32_fakes::calls.unlockedCacheClears);
    Network.hostByName("broker.local", ip);
    TEST_ASSERT_EQUAL_INT(1, esp32_fakes::calls.unlockedCacheClears);
    Network.hostByName("broker.local", ip);
    TEST_ASSERT_EQUAL_INT(1, esp32_fakes::calls.unlockedCacheClears);
    esp32_fakes::calls.hasIPv4 = false;
    Network.hostByName("127.1", ip);  // not a literal to the core
    TEST_ASSERT_EQUAL_INT(2, esp32_fakes::calls.unlockedCacheClears);
}
#endif

inline int runDnsCacheChecks() {
    UNITY_BEGIN();
    RUN_TEST(test_first_connect_after_the_join_clears_no_cache);
    RUN_TEST(test_reconnects_after_the_wifi_came_back_clear_no_cache);
    RUN_TEST(test_tls_connect_keeps_the_broker_name_and_ca);
    RUN_TEST(test_every_connect_form_resolves_the_same_way);
    RUN_TEST(test_broker_by_address_is_not_looked_up);
    RUN_TEST(test_name_not_found_opens_no_connection);
    RUN_TEST(test_no_lookup_outside_a_connect);
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    RUN_TEST(test_fake_core_clears_on_a_name_not_on_a_literal);
#endif
    return UNITY_END();
}

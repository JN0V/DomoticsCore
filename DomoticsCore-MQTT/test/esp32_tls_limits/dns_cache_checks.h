#pragma once

/**
 * @file dns_cache_checks.h
 * @brief The broker's lookup and lwIP's DNS cache, read on the host (issue #577).
 *
 * On Arduino cores 3 and later, NetworkManager::hostByName() clears lwIP's DNS
 * cache with no lock the first time a name is asked after the addresses
 * changed; done while esp_sntp's own lookup runs, lwIP asserts and the board
 * restarts. MQTT_ESP32.h asks a literal under lwIP's core lock right before
 * each connect, so that clear happens locked, and the broker's lookup inside
 * PubSubClient::connect() finds nothing left to clear. Core 2 has no such
 * clear and is left as it was.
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

#if ESP_ARDUINO_VERSION_MAJOR >= 3
static const char kLockedCheckThenConnect[] = "lock hostByName(127.0.0.1,locked) unlock connect ";
#endif

// Given a broker by name, When the client connects (the first time, or again
// after the Wi-Fi came back), Then on cores 3+ a literal is asked with lwIP's
// core lock held, the lock is given back, and only then PubSubClient connects.
void test_connect_checks_the_dns_cache_under_the_core_lock_first() {
    MQTTClientImpl client(false, nullptr);
    client.setServer("broker.local", 1883);
    client.connect("id");
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    TEST_ASSERT_EQUAL_STRING(kLockedCheckThenConnect, esp32_fakes::calls.trace.c_str());
#else
    TEST_ASSERT_EQUAL_STRING("connect ", esp32_fakes::calls.trace.c_str());
#endif
    TEST_ASSERT_EQUAL_INT(0, esp32_fakes::calls.coreLockDepth);
}

// Every connect does it, whichever of its forms, and over TLS too: each
// reconnect after the Wi-Fi was lost asks the broker's name again.
void test_every_connect_form_checks_under_the_lock() {
    MQTTClientImpl plain(false, nullptr);
    MQTTClientImpl secure(true, "-----BEGIN CERTIFICATE-----\n");
    plain.connect("id", "user", "pass");
    plain.connect("id", nullptr, nullptr, "will/topic", 1, true, "offline");
    secure.connect("id");
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    const std::string once = kLockedCheckThenConnect;
    TEST_ASSERT_EQUAL_STRING((once + once + once).c_str(), esp32_fakes::calls.trace.c_str());
#else
    TEST_ASSERT_EQUAL_STRING("connect connect connect ", esp32_fakes::calls.trace.c_str());
#endif
    TEST_ASSERT_EQUAL_INT(0, esp32_fakes::calls.coreLockDepth);
}

// No name is asked, and no lock taken, outside a connect.
void test_no_lookup_outside_a_connect() {
    MQTTClientImpl client(false, nullptr);
    client.setServer("broker.local", 1883);
    client.loop();
    client.disconnect();
    TEST_ASSERT_EQUAL_STRING("", esp32_fakes::calls.trace.c_str());
}

inline int runDnsCacheChecks() {
    UNITY_BEGIN();
    RUN_TEST(test_connect_checks_the_dns_cache_under_the_core_lock_first);
    RUN_TEST(test_every_connect_form_checks_under_the_lock);
    RUN_TEST(test_no_lookup_outside_a_connect);
    return UNITY_END();
}

#pragma once

/**
 * @file tls_limits_checks.h
 * @brief The limits MQTT_ESP32.h gives its clients, read on the host (issue #515).
 *
 * Each suite of this folder holds its own esp_arduino_version.h and includes
 * this file: the real MQTT_ESP32.h is compiled against the fakes beside it,
 * once per Arduino core, so the branch for cores 3 and 4, which CI's board
 * builds do not compile, is covered too.
 *
 * A connection attempt over TLS runs inside loop(): TCP, then the handshake,
 * then the broker's CONNACK must end before the loop watchdog, 30 s by default.
 */

#include <unity.h>
#include <DomoticsCore/Platform_HAL.h>

// Platform_HAL.h above is the host's; MQTT_HAL.h below routes to the ESP32 HAL.
#define ARDUINO_ARCH_ESP32 1
#include <DomoticsCore/MQTT_HAL.h>

#include "esp32_fakes.h"

using DomoticsCore::HAL::MQTT::MQTTClientImpl;

namespace {

constexpr long kLoopWatchdogDefaultSeconds = 30;
const char kCa[] = "-----BEGIN CERTIFICATE-----\n";

/// The TCP wait the client was given, in seconds, whichever core's call set it.
long tcpWaitSeconds() {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    return (esp32_fakes::calls.connectionTimeoutMs + 999) / 1000;
#else
    return esp32_fakes::calls.tcpTimeoutSeconds;
#endif
}

} // namespace

void setUp() { esp32_fakes::reset(); }
void tearDown() {}

// Given a TLS client, When the limits are set, Then TCP gets 5 s in the unit
// this core expects, through the call that reaches the connect.
void test_tls_client_gets_5_s_for_tcp_in_the_core_s_unit() {
    MQTTClientImpl client(true, kCa);
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    TEST_ASSERT_EQUAL_INT32_MESSAGE(5000, esp32_fakes::calls.connectionTimeoutMs,
                                    "core 3+: setConnectionTimeout() in ms");
    TEST_ASSERT_EQUAL_INT32_MESSAGE(-1, esp32_fakes::calls.streamTimeoutMs,
                                    "core 3+: Stream's setTimeout() does not reach TCP");
#else
    TEST_ASSERT_EQUAL_INT32_MESSAGE(5, esp32_fakes::calls.tcpTimeoutSeconds,
                                    "core 2: setTimeout() in seconds");
#endif
}

// Then the handshake gets 10 s, in seconds on every core.
void test_tls_client_gets_10_s_for_the_handshake() {
    MQTTClientImpl client(true, kCa);
    TEST_ASSERT_EQUAL_INT32(10, esp32_fakes::calls.handshakeTimeoutSeconds);
}

// Then PubSubClient waits 5 s for the broker's answer, not its own 15 s.
void test_tls_client_gets_5_s_for_the_broker_s_answer() {
    MQTTClientImpl client(true, kCa);
    TEST_ASSERT_EQUAL_INT32(5, esp32_fakes::calls.socketTimeoutSeconds);
}

// Then TCP, handshake and CONNACK together end before the default loop watchdog.
void test_tls_limits_sum_stays_under_the_loop_watchdog() {
    MQTTClientImpl client(true, kCa);
    const long sum = tcpWaitSeconds() + esp32_fakes::calls.handshakeTimeoutSeconds +
                     esp32_fakes::calls.socketTimeoutSeconds;
    TEST_ASSERT_GREATER_THAN_INT32(0, tcpWaitSeconds());
    TEST_ASSERT_LESS_THAN_INT32(kLoopWatchdogDefaultSeconds, sum);
}

// The CA is still handed over, the limits beside it.
void test_tls_client_keeps_its_ca() {
    MQTTClientImpl client(true, kCa);
    TEST_ASSERT_EQUAL_PTR(kCa, esp32_fakes::calls.caCert);
}

// Given a client with no TLS, Then its limits are untouched.
void test_plain_client_limits_are_untouched() {
    MQTTClientImpl client(false, nullptr);
    TEST_ASSERT_EQUAL_INT32(-1, esp32_fakes::calls.tcpTimeoutSeconds);
    TEST_ASSERT_EQUAL_INT32(-1, esp32_fakes::calls.connectionTimeoutMs);
    TEST_ASSERT_EQUAL_INT32(-1, esp32_fakes::calls.streamTimeoutMs);
    TEST_ASSERT_EQUAL_INT32(-1, esp32_fakes::calls.handshakeTimeoutSeconds);
    TEST_ASSERT_EQUAL_INT32(-1, esp32_fakes::calls.socketTimeoutSeconds);
    TEST_ASSERT_NULL(esp32_fakes::calls.caCert);
}

inline int runTlsLimitsChecks() {
    UNITY_BEGIN();
    RUN_TEST(test_tls_client_gets_5_s_for_tcp_in_the_core_s_unit);
    RUN_TEST(test_tls_client_gets_10_s_for_the_handshake);
    RUN_TEST(test_tls_client_gets_5_s_for_the_broker_s_answer);
    RUN_TEST(test_tls_limits_sum_stays_under_the_loop_watchdog);
    RUN_TEST(test_tls_client_keeps_its_ca);
    RUN_TEST(test_plain_client_limits_are_untouched);
    return UNITY_END();
}

/**
 * @file test_mqtt_attempt_per_turn.cpp
 * @brief MQTT component: whether a connection attempt already ran in this turn (#578).
 *
 * A connection attempt blocks the loop; on a slow TLS broker it lasts most
 * of the loop watchdog's timeout. attemptedThisTurn() tells a caller later in
 * the same turn (the System's "WiFi connected" listener) that one already ran.
 */

#include <unity.h>
#include <DomoticsCore/MQTT.h>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

namespace {

MQTTConfig tlsConfig() {
    static const char ca[] = "-----BEGIN CERTIFICATE-----\nMIItest\n-----END CERTIFICATE-----\n";
    MQTTConfig cfg;
    cfg.broker = "broker.test";
    cfg.port = 8883;
    cfg.enabled = true;
    cfg.autoReconnect = true;
    cfg.useTLS = true;
    cfg.caCert = ca;
    cfg.reconnectDelay = 1000;
    cfg.maxReconnectDelay = 30000;
    return cfg;
}

}  // namespace

void setUp() {
    HAL::Platform::setMillisForTest(1000);
    HAL::WiFiImpl::setConnectedForTest(true);
}

void tearDown() {
    HAL::WiFiImpl::resetWifiStateForTest();
    HAL::Platform::resetMillisForTest();
}

// The reconnection timer's failed attempt in loop() is seen by a caller after it.
void test_a_failed_reconnection_in_loop_is_an_attempt_this_turn() {
    MQTTComponent mqtt(tlsConfig());
    mqtt.getClientForTest()->failTlsForTest(1, "handshake timed out");
    mqtt.begin();  // its own attempt fails too

    HAL::Platform::advanceMillisForTest(31000);  // the timer is due
    mqtt.loop();

    TEST_ASSERT_FALSE(mqtt.isConnected());
    TEST_ASSERT_TRUE_MESSAGE(mqtt.attemptedThisTurn(),
                             "the timer's attempt in loop() is not seen as this turn's");
}

// The next loop() starts a new turn: the watchdog was fed since.
void test_the_next_loop_starts_a_turn_without_an_attempt() {
    MQTTComponent mqtt(tlsConfig());
    mqtt.getClientForTest()->failTlsForTest(1, "handshake timed out");
    mqtt.begin();  // its own attempt fails too
    HAL::Platform::advanceMillisForTest(31000);
    mqtt.loop();
    TEST_ASSERT_TRUE(mqtt.attemptedThisTurn());

    HAL::Platform::advanceMillisForTest(10);  // the timer is not due again
    mqtt.loop();
    TEST_ASSERT_FALSE_MESSAGE(mqtt.attemptedThisTurn(),
                              "an attempt of the previous turn still counts in this one");
}

// No attempt without WiFi: connect() returns before the broker is tried.
void test_connect_without_wifi_is_no_attempt() {
    HAL::WiFiImpl::setConnectedForTest(false);
    MQTTComponent mqtt(tlsConfig());
    mqtt.begin();
    HAL::Platform::advanceMillisForTest(31000);  // the timer is due
    mqtt.loop();
    TEST_ASSERT_FALSE_MESSAGE(mqtt.attemptedThisTurn(), "a reconnection refused for WiFi counted as an attempt");
    TEST_ASSERT_FALSE(mqtt.connect());
    TEST_ASSERT_FALSE_MESSAGE(mqtt.attemptedThisTurn(), "a connect() refused for WiFi counted as an attempt");
}

// A connect() called directly is an attempt too, and still connects as today.
void test_a_direct_connect_is_an_attempt_and_still_connects() {
    MQTTComponent mqtt(tlsConfig());
    mqtt.begin();
    mqtt.loop();
    if (mqtt.isConnected()) mqtt.disconnect();
    mqtt.loop();
    TEST_ASSERT_FALSE(mqtt.attemptedThisTurn());

    TEST_ASSERT_TRUE(mqtt.connect());
    TEST_ASSERT_TRUE(mqtt.attemptedThisTurn());
    TEST_ASSERT_TRUE(mqtt.isConnected());
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_a_failed_reconnection_in_loop_is_an_attempt_this_turn);
    RUN_TEST(test_the_next_loop_starts_a_turn_without_an_attempt);
    RUN_TEST(test_connect_without_wifi_is_no_attempt);
    RUN_TEST(test_a_direct_connect_is_an_attempt_and_still_connects);
    return UNITY_END();
}

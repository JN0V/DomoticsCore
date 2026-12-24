/**
 * @file test_mqtt_switch_off_message.cpp
 * @brief The message switchOff() hands the client before leaving the broker.
 *
 * A clean disconnection makes the broker drop the Last Will, so whatever must
 * be said on leaving is said by the device just before: setSwitchOffMessage()
 * names it, switchOff() sends it retained, straight to the client. Only the
 * switch-off sends it: disconnect(), a session reopened for a setting, and a
 * link the broker already dropped do not, and none is set by default.
 */

#include <unity.h>

#include <DomoticsCore/MQTT.h>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

namespace {

struct ClockAndNetwork {
    ClockAndNetwork() {
        HAL::Platform::setMillisForTest(1000);
        HAL::WiFiImpl::setConnectedForTest(true);
    }
};

MQTTConfig connectedConfig() {
    MQTTConfig cfg;
    cfg.broker = "test.broker.com";
    cfg.port = 1883;
    cfg.clientId = "panel";
    return cfg;
}

struct ConnectedDevice {
    ClockAndNetwork env;
    MQTTComponent mqtt;

    ConnectedDevice() : env(), mqtt(connectedConfig()) {
        mqtt.begin();
        TEST_ASSERT_TRUE_MESSAGE(mqtt.isConnected(), "the fixture never connected to the stub broker");
    }
    ~ConnectedDevice() { mqtt.shutdown(); }

    HAL::MQTT::MQTTClientImpl* client() { return mqtt.getClientForTest(); }
};

}  // namespace

void setUp() {}
void tearDown() {
    HAL::WiFiImpl::resetWifiStateForTest();
    HAL::Platform::resetMillisForTest();
}

void test_switch_off_sends_the_message_retained_then_disconnects() {
    ConnectedDevice d;
    d.mqtt.setSwitchOffMessage("panel/status", "offline");
    const uint32_t before = d.client()->getPublishCount();

    d.mqtt.switchOff();

    TEST_ASSERT_EQUAL_UINT32(before + 1, d.client()->getPublishCount());
    TEST_ASSERT_EQUAL_STRING("panel/status", d.client()->lastTopic.c_str());
    TEST_ASSERT_EQUAL_STRING("offline", d.client()->lastPayload.c_str());
    TEST_ASSERT_TRUE(d.client()->lastRetained);
    TEST_ASSERT_FALSE(d.mqtt.isConnected());
    TEST_ASSERT_FALSE(d.mqtt.getConfig().enabled);
    // Handed to the client, never left on the queue for the next switch-on.
    TEST_ASSERT_EQUAL_UINT32(0, d.mqtt.getQueuedMessageCount());
}

void test_switch_off_without_a_message_sends_nothing() {
    ConnectedDevice d;
    TEST_ASSERT_TRUE(d.mqtt.getSwitchOffTopic().isEmpty());
    const uint32_t before = d.client()->getPublishCount();

    d.mqtt.switchOff();

    TEST_ASSERT_EQUAL_UINT32(before, d.client()->getPublishCount());
    TEST_ASSERT_FALSE(d.mqtt.isConnected());
}

void test_disconnect_does_not_send_the_message() {
    ConnectedDevice d;
    d.mqtt.setSwitchOffMessage("panel/status", "offline");
    const uint32_t before = d.client()->getPublishCount();

    d.mqtt.disconnect();

    TEST_ASSERT_EQUAL_UINT32(before, d.client()->getPublishCount());
    TEST_ASSERT_TRUE(d.mqtt.getConfig().enabled);
}

void test_a_session_reopened_for_a_setting_does_not_send_the_message() {
    ConnectedDevice d;
    d.mqtt.setSwitchOffMessage("panel/status", "offline");
    const uint32_t before = d.client()->getPublishCount();

    MQTTConfig cfg = d.mqtt.getConfig();
    cfg.broker = "other.broker";
    d.mqtt.setConfig(cfg);
    HAL::Platform::advanceMillisForTest(1000);
    d.mqtt.loop();

    TEST_ASSERT_TRUE(d.mqtt.isConnected());
    TEST_ASSERT_EQUAL_UINT32(before, d.client()->getPublishCount());
}

void test_switch_off_after_the_broker_dropped_sends_nothing() {
    ConnectedDevice d;
    d.mqtt.setSwitchOffMessage("panel/status", "offline");
    d.client()->disconnect();
    const uint32_t before = d.client()->getPublishCount();

    d.mqtt.switchOff();

    TEST_ASSERT_EQUAL_UINT32(before, d.client()->getPublishCount());
    TEST_ASSERT_EQUAL_UINT32(0, d.mqtt.getQueuedMessageCount());
    TEST_ASSERT_FALSE(d.mqtt.isConnected());
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_switch_off_sends_the_message_retained_then_disconnects);
    RUN_TEST(test_switch_off_without_a_message_sends_nothing);
    RUN_TEST(test_disconnect_does_not_send_the_message);
    RUN_TEST(test_a_session_reopened_for_a_setting_does_not_send_the_message);
    RUN_TEST(test_switch_off_after_the_broker_dropped_sends_nothing);
    return UNITY_END();
}

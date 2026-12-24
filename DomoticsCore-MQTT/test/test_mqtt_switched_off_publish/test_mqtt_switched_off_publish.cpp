/**
 * @file test_mqtt_switched_off_publish.cpp
 * @brief What publish() answers while MQTT is off, and what off leaves alone.
 *
 * Off with no session, publish() queues nothing and says so with false. A
 * configuration reloaded off on a live session keeps enabled=true, and so
 * keeps its queue: what the rate limit held back still leaves.
 */

#include <unity.h>

#include <DomoticsCore/MQTT.h>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

namespace {

MQTTConfig deviceConfig(bool enabled) {
    MQTTConfig cfg;
    cfg.broker = "test.broker.com";
    cfg.port = 1883;
    cfg.clientId = "panel";
    cfg.enabled = enabled;
    cfg.autoReconnect = true;
    cfg.reconnectDelay = 1000;
    cfg.publishRateLimit = 1;
    return cfg;
}

}  // namespace

void setUp() {
    HAL::Platform::setMillisForTest(1000);
    HAL::WiFiImpl::setConnectedForTest(true);
}
void tearDown() {
    HAL::WiFiImpl::setConnectedForTest(false);
    HAL::Platform::resetMillisForTest();
}

void test_publish_while_off_returns_false_and_queues_nothing() {
    MQTTComponent mqtt(deviceConfig(false));
    mqtt.begin();
    TEST_ASSERT_FALSE(mqtt.isConnected());

    TEST_ASSERT_FALSE_MESSAGE(mqtt.publish("panel/a", "one"), "publish() while off said it was queued");
    TEST_ASSERT_EQUAL_UINT32(0, mqtt.getQueuedMessageCount());
    TEST_ASSERT_EQUAL_UINT32(0, mqtt.getQueuedBytes());
    mqtt.shutdown();
}

void test_switch_off_empties_the_queue_bytes_too() {
    MQTTComponent mqtt(deviceConfig(true));
    mqtt.begin();
    TEST_ASSERT_TRUE(mqtt.isConnected());
    HAL::Platform::advanceMillisForTest(1000);
    TEST_ASSERT_TRUE(mqtt.publish("panel/first", "zero"));
    TEST_ASSERT_TRUE(mqtt.publish("panel/a", "one"));  // held by the rate limit
    TEST_ASSERT_EQUAL_UINT32(1, mqtt.getQueuedMessageCount());

    mqtt.switchOff();

    TEST_ASSERT_EQUAL_UINT32(0, mqtt.getQueuedMessageCount());
    TEST_ASSERT_EQUAL_UINT32(0, mqtt.getQueuedBytes());
    TEST_ASSERT_FALSE(mqtt.publish("panel/b", "two"));
    TEST_ASSERT_EQUAL_UINT32(0, mqtt.getQueuedMessageCount());
    mqtt.shutdown();
}

// A configuration reloaded from flash with enabled=false while connected keeps
// the session (setConfig() preserves enabled): its queue is kept and drains.
void test_a_reload_off_on_a_live_session_keeps_the_queue() {
    MQTTComponent mqtt(deviceConfig(true));
    mqtt.begin();
    TEST_ASSERT_TRUE(mqtt.isConnected());
    HAL::Platform::advanceMillisForTest(1000);
    TEST_ASSERT_TRUE(mqtt.publish("panel/first", "zero"));
    TEST_ASSERT_TRUE(mqtt.publish("panel/a", "one"));
    TEST_ASSERT_EQUAL_UINT32(1, mqtt.getQueuedMessageCount());

    MQTTConfig reload = mqtt.getConfig();
    reload.enabled = false;
    mqtt.setConfig(reload);
    TEST_ASSERT_TRUE(mqtt.getConfig().enabled);
    TEST_ASSERT_EQUAL_UINT32(1, mqtt.getQueuedMessageCount());

    HAL::Platform::advanceMillisForTest(1000);
    mqtt.loop();
    TEST_ASSERT_EQUAL_UINT32(0, mqtt.getQueuedMessageCount());
    TEST_ASSERT_EQUAL_STRING("panel/a", mqtt.getClientForTest()->lastTopic.c_str());
    mqtt.shutdown();
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_publish_while_off_returns_false_and_queues_nothing);
    RUN_TEST(test_switch_off_empties_the_queue_bytes_too);
    RUN_TEST(test_a_reload_off_on_a_live_session_keeps_the_queue);
    return UNITY_END();
}

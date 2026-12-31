/**
 * @file test_mqtt_will_topic_stored.cpp
 * @brief A will topic saved before the cleaning of the default (#535).
 *
 * Before #535 the default will topic of the client id `Tank #2` was
 * `Tank #2/status`. A device that saved its MQTT page then holds that topic in
 * flash; at boot the System hands it back through setConfig(). It is the old
 * default, not a topic the application chose: it must become the cleaned
 * default, or the broker keeps refusing the connection.
 */

#include <unity.h>
#include <DomoticsCore/Core.h>
#include <DomoticsCore/MQTT.h>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

namespace {

HAL::MQTT::MQTTClientImpl* stubOf(MQTTComponent& mqtt) {
    return static_cast<HAL::MQTT::MQTTClientImpl*>(mqtt.getClientForTest());
}

void connectNow(MQTTComponent& mqtt) {
    HAL::WiFiImpl::setConnectedForTest(true);
    TEST_ASSERT_TRUE(mqtt.connect());
    mqtt.loop();
    TEST_ASSERT_TRUE(mqtt.isConnected());
}

}  // namespace

void setUp() {}
void tearDown() { HAL::WiFiImpl::setConnectedForTest(false); }

// The boot as SystemPersistence does it: the component built with the id,
// then the stored id and the stored old default handed to setConfig().
void test_a_stored_uncleaned_default_becomes_the_cleaned_default_at_boot() {
    MQTTConfig cfg;
    cfg.broker = "test.local";
    cfg.clientId = "Tank #2";
    MQTTComponent mqtt(cfg);
    mqtt.begin();

    MQTTConfig loaded = mqtt.getConfig();
    loaded.clientId = "Tank #2";
    loaded.lwtTopic = "Tank #2/status";
    mqtt.setConfig(loaded);
    TEST_ASSERT_EQUAL_STRING("Tank _2/status", mqtt.getConfig().lwtTopic.c_str());

    connectNow(mqtt);
    TEST_ASSERT_EQUAL_STRING("Tank _2/status", stubOf(mqtt)->getLWTTopic().c_str());
    mqtt.shutdown();
}

// The stored client id differs from the one the component was built with
// (set on the page): its old default is a default too.
void test_a_stored_uncleaned_default_of_a_stored_id_is_cleaned() {
    MQTTConfig cfg;
    cfg.broker = "test.local";
    cfg.clientId = "FullStackDevice";
    MQTTComponent mqtt(cfg);
    mqtt.begin();

    MQTTConfig loaded = mqtt.getConfig();
    loaded.clientId = "Level +";
    loaded.lwtTopic = "Level +/status";
    mqtt.setConfig(loaded);
    TEST_ASSERT_EQUAL_STRING("Level _/status", mqtt.getConfig().lwtTopic.c_str());
    mqtt.shutdown();
}

// Built straight from a config holding the old default.
void test_an_uncleaned_default_given_at_construction_is_cleaned() {
    MQTTConfig cfg;
    cfg.broker = "test.local";
    cfg.clientId = "Tank #2";
    cfg.lwtTopic = "Tank #2/status";
    MQTTComponent mqtt(cfg);
    TEST_ASSERT_EQUAL_STRING("Tank _2/status", mqtt.getConfig().lwtTopic.c_str());
}

// The old default of the previous id follows a rename.
void test_a_stored_uncleaned_default_follows_a_rename() {
    MQTTConfig cfg;
    cfg.broker = "test.local";
    cfg.clientId = "Tank #2";
    MQTTComponent mqtt(cfg);
    mqtt.begin();

    MQTTConfig loaded = mqtt.getConfig();
    loaded.clientId = "Tank #3";
    loaded.lwtTopic = "Tank #2/status";
    mqtt.setConfig(loaded);
    TEST_ASSERT_EQUAL_STRING("Tank _3/status", mqtt.getConfig().lwtTopic.c_str());
    mqtt.shutdown();
}

// A topic the application chose, stored, is still kept.
void test_a_stored_topic_of_the_application_is_kept() {
    MQTTConfig cfg;
    cfg.broker = "test.local";
    cfg.clientId = "Tank #2";
    MQTTComponent mqtt(cfg);
    mqtt.begin();

    MQTTConfig loaded = mqtt.getConfig();
    loaded.lwtTopic = "home/tank/status";
    mqtt.setConfig(loaded);
    TEST_ASSERT_EQUAL_STRING("home/tank/status", mqtt.getConfig().lwtTopic.c_str());
    mqtt.shutdown();
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_a_stored_uncleaned_default_becomes_the_cleaned_default_at_boot);
    RUN_TEST(test_a_stored_uncleaned_default_of_a_stored_id_is_cleaned);
    RUN_TEST(test_an_uncleaned_default_given_at_construction_is_cleaned);
    RUN_TEST(test_a_stored_uncleaned_default_follows_a_rename);
    RUN_TEST(test_a_stored_topic_of_the_application_is_kept);
    return UNITY_END();
}

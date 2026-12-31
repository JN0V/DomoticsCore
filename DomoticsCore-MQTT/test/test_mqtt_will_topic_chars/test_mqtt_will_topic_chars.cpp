/**
 * @file test_mqtt_will_topic_chars.cpp
 * @brief The default will topic built from a client id holding `#` or `+`.
 *
 * MQTT forbids `#` and `+` in a topic a client publishes to, and a broker
 * refuses a connection whose will topic holds one. A device named "Tank #2"
 * used as its client id must still connect: the default will topic replaces
 * each `#` and `+` by `_`, while the client id is sent as typed and a will
 * topic the application sets is left alone.
 *
 * Home Assistant adopts that will topic as the availability topic of every
 * entity, so the scenarios where the entities show up also read what the
 * HomeAssistant component advertises and publishes; its header is reached
 * by its path, as test_mqtt_webui_ha_will does.
 */

#include <unity.h>
#include <DomoticsCore/Core.h>
#include <DomoticsCore/MQTT.h>
#include <DomoticsCore/MQTTEvents.h>
#include "../../../DomoticsCore-HomeAssistant/include/DomoticsCore/HomeAssistant.h"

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

// What Home Assistant is told on a connection: the newest discovery document
// of the sensor "s1", and the topic "online" is published to. The
// subscription outlives this frame, so the lambda captures nothing.
String g_lastDiscovery;
String g_onlineTopic;

void homeAssistantAfterConnect(Core& core) {
    g_lastDiscovery = "";
    g_onlineTopic = "";
    uint32_t sub = core.on<MQTTPublishEvent>(DomoticsCore::MQTTEvents::EVENT_PUBLISH,
        [](const MQTTPublishEvent& ev) {
            String topic(ev.topic);
            if (topic.indexOf("/s1/config") >= 0) g_lastDiscovery = ev.payload;
            if (String(ev.payload) == HomeAssistant::HAPayload::AVAILABLE) g_onlineTopic = topic;
        });
    core.emit<bool>(DomoticsCore::MQTTEvents::EVENT_CONNECTED, true);
    for (int i = 0; i < 10; i++) core.loop();
    core.getEventBus().unsubscribe(sub);
}

// A device as the FullStack example builds it: its name as the MQTT client
// id, no will topic set, and Home Assistant with no availability topic set,
// so it adopts the will topic. Then the checks of where its entities show.
void checkDeviceShowsUp(const char* clientId, const char* expectedTopic) {
    HAL::WiFiImpl::setConnectedForTest(true);
    Core core;

    MQTTConfig mcfg;
    mcfg.broker = "test.local";
    mcfg.clientId = clientId;
    core.addComponent(std::make_unique<MQTTComponent>(mcfg));

    HomeAssistant::HAConfig hcfg;
    HomeAssistant::HA::setField(hcfg.nodeId, "test_node", sizeof(hcfg.nodeId));
    auto ha = std::make_unique<HomeAssistant::HomeAssistantComponent>(hcfg);
    ha->addSensor("s1", "Sensor 1");
    core.addComponent(std::move(ha));
    core.begin();
    for (int i = 0; i < 10; i++) core.loop();

    auto* mqtt = core.getComponent<MQTTComponent>("MQTT");
    TEST_ASSERT_NOT_NULL(mqtt);
    TEST_ASSERT_TRUE_MESSAGE(mqtt->isConnected(), "the fixture never connected: this test proves nothing");

    homeAssistantAfterConnect(core);

    TEST_ASSERT_EQUAL_STRING_MESSAGE(expectedTopic, stubOf(*mqtt)->getLWTTopic().c_str(),
        "the will topic sent to the broker holds a wildcard");
    TEST_ASSERT_EQUAL_STRING_MESSAGE(clientId, stubOf(*mqtt)->getClientId().c_str(),
        "the client id was not sent as typed");
    TEST_ASSERT_EQUAL_STRING_MESSAGE(expectedTopic, mqtt->getConfig().lwtTopic.c_str(),
        "the stored will topic holds a wildcard");

    TEST_ASSERT_FALSE_MESSAGE(g_lastDiscovery.isEmpty(), "no discovery document was published");
    JsonDocument doc;
    TEST_ASSERT_EQUAL_MESSAGE(DeserializationError::Ok, deserializeJson(doc, g_lastDiscovery.c_str()).code(),
                              "the discovery document is not valid JSON");
    const char* avty = doc["avty_t"];
    TEST_ASSERT_NOT_NULL_MESSAGE(avty, "the discovery document advertises no availability topic");
    TEST_ASSERT_EQUAL_STRING_MESSAGE(expectedTopic, avty,
        "Home Assistant is told an availability topic holding a wildcard");
    TEST_ASSERT_EQUAL_STRING_MESSAGE(expectedTopic, g_onlineTopic.c_str(),
        "\"online\" is published to a topic holding a wildcard");

    core.shutdown();
}

}  // namespace

void setUp() {}
void tearDown() { HAL::WiFiImpl::setConnectedForTest(false); }

// Scenario: Hash in the name (and Default status topic)
// Given the FullStack example with the device name `Tank #2`, used as its
//       client id, no will topic set by the application,
// When it starts with a broker and Home Assistant,
// Then it connects and its entities show up: the will topic is
//      `Tank _2/status`, which a broker accepts.
// Clauses and what fails when each is wrong:
// - the device name as client id, no will topic: mcfg.clientId set,
//   lwtTopic left at its default, the will enabled (setup).
// - Home Assistant with no availability topic: it adopts the will topic
//   (setup).
// - `#` replaced by one `_`, space and case kept, `/status` appended: the
//   will topic handed to the client at connect, compared whole.
// - the client id sent as typed: the stub's client id is `Tank #2`.
// - the stored will topic is cleaned too: getConfig().lwtTopic is
//   `Tank _2/status` (cleaning only the copy handed to the client fails).
// - its entities show up: the discovery document's avty_t and the topic
//   "online" is published to are `Tank _2/status`.
// - connecting to a real broker: outside the runner (the stub accepts all).
// Cheapest wrong change: cleaning only at connect(); the stored will topic,
// avty_t and the "online" topic keep `Tank #2/status` and fail.
void test_a_hash_in_the_client_id_becomes_an_underscore_in_the_default_will_topic() {
    checkDeviceShowsUp("Tank #2", "Tank _2/status");
}

// Scenario: Plus in the name
// Given the device name `Level +` used as the client id,
// When it starts with a broker,
// Then it connects and its entities show up: its will topic, and the
//      availability topic Home Assistant adopts, are `Level _/status`.
// Clauses and what fails when each is wrong:
// - `+` replaced by one `_`: the will topic at connect is `Level _/status`
//   whole (`Level +/status` today fails).
// - the client id sent as typed: `Level +`.
// - the stored will topic, avty_t and the "online" topic: `Level _/status`.
// Cheapest wrong change: replacing `#` alone; `Level +/status` fails.
void test_a_plus_in_the_client_id_becomes_an_underscore_in_the_default_will_topic() {
    checkDeviceShowsUp("Level +", "Level _/status");
}

// Scenario: An id with neither character is not touched
// Given the client id `FullStackDevice` and no will topic set,
// When MQTT connects,
// Then the will topic is `FullStackDevice/status`, as today.
// Clauses and what fails when each is wrong:
// - unchanged: compared whole, its case kept (lowercasing or cleaning
//   other characters fails).
// Kept as today: passes on the base and must keep passing.
void test_a_client_id_without_wildcards_keeps_its_default_will_topic() {
    MQTTConfig cfg;
    cfg.broker = "test.local";
    cfg.clientId = "FullStackDevice";
    MQTTComponent mqtt(cfg);
    mqtt.begin();

    connectNow(mqtt);
    TEST_ASSERT_EQUAL_STRING("FullStackDevice/status", stubOf(mqtt)->getLWTTopic().c_str());
    mqtt.shutdown();
}

// Scenario: A will topic the application sets is kept
// Given the client id `Tank #2` and the will topic `home/tank/status` set by
//       the application,
// When MQTT connects,
// Then the will topic is `home/tank/status`.
// Clauses and what fails when each is wrong:
// - set by the application: lwtTopic given in the config.
// - kept: the will topic at connect is `home/tank/status` whole
//   (replacing it with the cleaned default `Tank _2/status` fails).
// Kept as today: the base already keeps it; the fix must not rewrite it.
void test_a_will_topic_set_by_the_application_is_kept() {
    MQTTConfig cfg;
    cfg.broker = "test.local";
    cfg.clientId = "Tank #2";
    cfg.lwtTopic = "home/tank/status";
    MQTTComponent mqtt(cfg);
    mqtt.begin();

    connectNow(mqtt);
    TEST_ASSERT_EQUAL_STRING("home/tank/status", stubOf(mqtt)->getLWTTopic().c_str());
    mqtt.shutdown();
}

// Scenario: Rename
// Given a device whose client id `Tank #2` gave the will topic `Tank _2/status`,
// When its client id is changed to `Tank #3`,
// Then its will topic becomes `Tank _3/status`.
// Clauses and what fails when each is wrong:
// - the Given: after begin() the will topic is `Tank _2/status`.
// - the change through setConfig(), as storage or the page hands it.
// - follows the new id: the config's will topic and the one handed at
//   connect are `Tank _3/status` (comparing with the uncleaned
//   `Tank #2/status` keeps `Tank _2/status` and fails).
// Cheapest wrong change: cleaning the default but not the "previous
// default" comparison; the will topic stays `Tank _2/status`.
void test_the_cleaned_default_will_topic_follows_a_renamed_client_id() {
    MQTTConfig cfg;
    cfg.broker = "test.local";
    cfg.clientId = "Tank #2";
    MQTTComponent mqtt(cfg);
    mqtt.begin();
    TEST_ASSERT_EQUAL_STRING("Tank _2/status", mqtt.getConfig().lwtTopic.c_str());

    MQTTConfig renamed = mqtt.getConfig();
    renamed.clientId = "Tank #3";
    mqtt.setConfig(renamed);
    TEST_ASSERT_EQUAL_STRING("Tank _3/status", mqtt.getConfig().lwtTopic.c_str());

    connectNow(mqtt);
    TEST_ASSERT_EQUAL_STRING("Tank _3/status", stubOf(mqtt)->getLWTTopic().c_str());
    mqtt.shutdown();
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_a_hash_in_the_client_id_becomes_an_underscore_in_the_default_will_topic);
    RUN_TEST(test_a_plus_in_the_client_id_becomes_an_underscore_in_the_default_will_topic);
    RUN_TEST(test_a_client_id_without_wildcards_keeps_its_default_will_topic);
    RUN_TEST(test_a_will_topic_set_by_the_application_is_kept);
    RUN_TEST(test_the_cleaned_default_will_topic_follows_a_renamed_client_id);
    return UNITY_END();
}

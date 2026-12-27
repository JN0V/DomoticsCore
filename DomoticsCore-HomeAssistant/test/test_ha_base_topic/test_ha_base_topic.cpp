/**
 * @file test_ha_base_topic.cpp
 * @brief HomeAssistant component: a document that names its generated base
 *        topic twice or more carries it once, as "~", so a light under a long
 *        device name fits the event field and reaches Home Assistant.
 */

#include <unity.h>
#include <vector>
#include "../ha_test_support.h"

// Every publish the component hands to the bus, in order. Declared before
// the Core in each test, so it outlives the subscription.
struct PublishLog {
    std::vector<String> topics;
    std::vector<String> payloads;
    size_t size() const { return topics.size(); }
};

static void recordPublishes(Core& core, PublishLog& log) {
    core.on<MQTTPublishEvent>(DomoticsCore::MQTTEvents::EVENT_PUBLISH,
        [&log](const MQTTPublishEvent& ev) {
            log.topics.push_back(String(ev.topic));
            log.payloads.push_back(String(ev.payload));
        });
}

static void pump(Core& core) {
    for (int i = 0; i < 20; i++) core.loop();
}

// The last non-empty document published on `topic`, "" when none was.
static String lastConfig(const PublishLog& log, const char* topic) {
    String last;
    for (size_t i = 0; i < log.size(); i++) {
        if (log.topics[i] == topic && !log.payloads[i].isEmpty()) last = log.payloads[i];
    }
    return last;
}

// The value of `key` as Home Assistant reads it: a leading "~" replaced by
// the document's "~". "<absent>" when the key is missing.
static String expanded(JsonDocument& doc, const char* key) {
    if (!doc[key].is<const char*>()) return String("<absent>");
    String value = doc[key].as<String>();
    if (value.startsWith("~") && doc["~"].is<const char*>()) {
        value = doc["~"].as<String>() + value.substring(1);
    }
    return value;
}

static const char* LIGHT_CONFIG =
    "homeassistant/light/living_room_ceiling_light/ceiling_light/config";
static const char* SWITCH_CONFIG =
    "homeassistant/switch/living_room_ceiling_light/relay/config";
static const char* LIGHT_BASE =
    "homeassistant/light/living_room_ceiling_light/ceiling_light";
static const char* LIGHT_STATE =
    "homeassistant/light/living_room_ceiling_light/ceiling_light/state";
static const char* LIGHT_SET =
    "homeassistant/light/living_room_ceiling_light/ceiling_light/set";
static const char* AVAILABILITY =
    "homeassistant/living_room_ceiling_light/availability";

// The event field as it is today (MQTT_EVENT_PAYLOAD_SIZE), written as a
// literal: raising the field is not this issue's fix.
static const size_t EVENT_FIELD_TODAY = 640;

// A device named "Living Room Ceiling Light", its node id derived from the
// name as System derives it, with a switch `relay` and a light
// `ceiling_light`; not yet connected.
static HomeAssistantComponent* addLivingRoomDevice(Core& core) {
    HAConfig config;
    HA::setField(config.deviceName, "Living Room Ceiling Light", sizeof(config.deviceName));
    HA::setField(config.nodeId, "living_room_ceiling_light", sizeof(config.nodeId));
    auto owned = std::make_unique<HomeAssistantComponent>(config);
    HomeAssistantComponent* ha = owned.get();
    owned->addSwitch("relay", "Relay");
    owned->addLight("ceiling_light", "Ceiling Light");
    core.addComponent(std::move(owned));
    core.begin();
    return ha;
}

// Scenario: Long device name
// Given a device named "Living Room Ceiling Light" with a switch `relay`
//       and a light `ceiling_light`,
// When MQTT connects,
// Then the switch and the light are both announced, and no document is
//      counted as refused.
// Clauses and what fails when each is wrong:
// - the name of 25 characters, the node id derived from it: the config set
//   in addLivingRoomDevice (today the light's document is 695 bytes).
// - the light is announced: a non-empty document on its config topic,
//   shorter than today's 640-byte field (a literal, so raising the field
//   does not turn this green).
// - the light keeps what Home Assistant needs to read it: stat_val_tpl,
//   bri_val_tpl and on_cmd_type with today's values (dropping keys to fit
//   fails).
// - the switch is announced too: a non-empty document on its config topic.
// - nothing refused: discoveryRefused is 0.
void test_a_long_device_name_announces_the_switch_and_the_light() {
    PublishLog log;
    Core core;
    HomeAssistantComponent* ha = addLivingRoomDevice(core);
    recordPublishes(core, log);
    simulateMqttConnect(core);
    pump(core);

    const String light = lastConfig(log, LIGHT_CONFIG);
    TEST_ASSERT_TRUE_MESSAGE(light.length() > 0,
        "the light of a device named \"Living Room Ceiling Light\" was not announced");
    TEST_ASSERT_LESS_THAN_UINT32_MESSAGE(EVENT_FIELD_TODAY, light.length(),
        "the light's document does not fit today's 640-byte field");
    TEST_ASSERT_TRUE_MESSAGE(lastConfig(log, SWITCH_CONFIG).length() > 0,
        "the switch was not announced");
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, ha->getStatistics().discoveryRefused,
        "a document was counted as refused");

    JsonDocument doc;
    TEST_ASSERT_EQUAL(DeserializationError::Ok, deserializeJson(doc, light).code());
    TEST_ASSERT_EQUAL_STRING("{{ value_json.state }}", doc["stat_val_tpl"].as<String>().c_str());
    TEST_ASSERT_EQUAL_STRING("{{ value_json.brightness }}", doc["bri_val_tpl"].as<String>().c_str());
    TEST_ASSERT_EQUAL_STRING("brightness", doc["on_cmd_type"].as<String>().c_str());
    core.shutdown();
}

// Scenario: Same topics as before
// Given that light's document,
// When the value of `~` is put back in front of each topic that starts
//      with `~`,
// Then the state and command topics are the ones the device publishes to
//      and listens on, the same as today.
// Clauses and what fails when each is wrong:
// - the document carries "~": "~" equals the light's base topic, and
//   stat_t/bri_stat_t are "~/state", cmd_t/bri_cmd_t are "~/set".
// - state topic: stat_t expanded equals today's full state topic, and the
//   topic publishState() publishes the light's state on.
// - command topic: cmd_t expanded equals today's full command topic.
// - the brightness topics too: bri_stat_t and bri_cmd_t expanded.
// - publishing does not change: getStateTopic/getCommandTopic still full.
// Cheapest wrong change: "~" set to a base one segment off; the literal
// comparisons fail.
void test_the_light_topics_expanded_are_the_ones_used_today() {
    PublishLog log;
    Core core;
    HomeAssistantComponent* ha = addLivingRoomDevice(core);
    recordPublishes(core, log);
    simulateMqttConnect(core);
    pump(core);

    const String document = lastConfig(log, LIGHT_CONFIG);
    TEST_ASSERT_TRUE_MESSAGE(document.length() > 0, "the light was not announced");
    JsonDocument doc;
    TEST_ASSERT_EQUAL_MESSAGE(DeserializationError::Ok, deserializeJson(doc, document).code(),
                              "the light's document is not JSON");

    TEST_ASSERT_EQUAL_STRING(LIGHT_BASE, doc["~"].as<String>().c_str());
    TEST_ASSERT_EQUAL_STRING("~/state", doc["stat_t"].as<String>().c_str());
    TEST_ASSERT_EQUAL_STRING("~/set", doc["cmd_t"].as<String>().c_str());
    TEST_ASSERT_EQUAL_STRING("~/state", doc["bri_stat_t"].as<String>().c_str());
    TEST_ASSERT_EQUAL_STRING("~/set", doc["bri_cmd_t"].as<String>().c_str());

    TEST_ASSERT_EQUAL_STRING(LIGHT_STATE, expanded(doc, "stat_t").c_str());
    TEST_ASSERT_EQUAL_STRING(LIGHT_SET, expanded(doc, "cmd_t").c_str());
    TEST_ASSERT_EQUAL_STRING(LIGHT_STATE, expanded(doc, "bri_stat_t").c_str());
    TEST_ASSERT_EQUAL_STRING(LIGHT_SET, expanded(doc, "bri_cmd_t").c_str());

    // Where the device publishes and listens is unchanged.
    char buf[HA_TOPIC_BUF_SIZE];
    ha->entity("ceiling_light")->getStateTopic(buf, sizeof(buf), "living_room_ceiling_light");
    TEST_ASSERT_EQUAL_STRING(LIGHT_STATE, buf);
    ha->entity("ceiling_light")->getCommandTopic(buf, sizeof(buf), "living_room_ceiling_light");
    TEST_ASSERT_EQUAL_STRING(LIGHT_SET, buf);

    const size_t mark = log.size();
    ha->publishState("ceiling_light", "{\"state\":\"ON\",\"brightness\":128}");
    pump(core);
    String publishedOn;
    for (size_t i = mark; i < log.size(); i++) {
        if (log.payloads[i] == "{\"state\":\"ON\",\"brightness\":128}") publishedOn = log.topics[i];
    }
    TEST_ASSERT_EQUAL_STRING(expanded(doc, "stat_t").c_str(), publishedOn.c_str());
    core.shutdown();
}

// Today's document of this sensor, which an existing suite already asserts
// whole (test_ha_attributes_announce).
static const char* SENSOR_DOCUMENT_TODAY =
    "{\"name\":\"Temperature\",\"uniq_id\":\"test_node_temp\","
    "\"stat_t\":\"homeassistant/sensor/test_node/temp/state\","
    "\"dev\":{\"ids\":[\"test_node\"],\"name\":\"Test Device\","
    "\"mdl\":\"TestModel\",\"mf\":\"TestMfg\",\"sw\":\"2.0.0\"},"
    "\"avty_t\":\"homeassistant/test_node/availability\"}";

// Scenario: A sensor's document does not grow
// Given a sensor, which names one topic,
// When it is announced,
// Then its document is not longer than today's.
// Clauses and what fails when each is wrong:
// - a sensor naming one topic: a sensor with no attributes published.
// - not longer: its length is at most today's document's.
// - still a working document: stat_t, expanded if it starts with "~",
//   is the full state topic (so dropping it to stay short fails).
// Kept as today: passes on the base and must keep passing.
void test_a_sensor_document_is_not_longer_than_today() {
    PublishLog log;
    Core core;
    HAConfig config;
    HA::setField(config.nodeId, "test_node", sizeof(config.nodeId));
    HA::setField(config.deviceName, "Test Device", sizeof(config.deviceName));
    HA::setField(config.manufacturer, "TestMfg", sizeof(config.manufacturer));
    HA::setField(config.model, "TestModel", sizeof(config.model));
    HA::setField(config.swVersion, "2.0.0", sizeof(config.swVersion));
    auto owned = std::make_unique<HomeAssistantComponent>(config);
    owned->addSensor("temp", "Temperature");
    core.addComponent(std::move(owned));
    core.begin();
    recordPublishes(core, log);
    simulateMqttConnect(core);
    pump(core);

    const String document = lastConfig(log, "homeassistant/sensor/test_node/temp/config");
    TEST_ASSERT_TRUE_MESSAGE(document.length() > 0, "the sensor was not announced");
    TEST_ASSERT_LESS_OR_EQUAL_UINT32_MESSAGE(strlen(SENSOR_DOCUMENT_TODAY), document.length(),
        "the sensor's document grew");
    JsonDocument doc;
    TEST_ASSERT_EQUAL(DeserializationError::Ok, deserializeJson(doc, document).code());
    TEST_ASSERT_EQUAL_STRING("homeassistant/sensor/test_node/temp/state",
                             expanded(doc, "stat_t").c_str());
    core.shutdown();
}

// Scenario: A topic set by hand stays whole
// Given an entity whose state topic or attributes topic was set by hand,
//       and the availability topic,
// When the document is built,
// Then these are written in full, with no `~`.
// Clauses and what fails when each is wrong:
// - a document that does carry "~": the light still names its generated
//   command topic twice (cmd_t, bri_cmd_t); the long name keeps today's
//   document over the field, so it is only sent once "~" is used.
// - the state topic set by hand: stat_t and bri_stat_t equal it exactly.
// - the attributes topic set by hand: json_attr_t equals it exactly.
// - the availability topic: avty_t equals it exactly.
// - the generated one still works: cmd_t expanded is the full set topic.
// Cheapest wrong change: writing every topic as "~/..." whatever its
// source; the exact comparisons fail.
void test_topics_set_by_hand_and_availability_are_written_in_full() {
    PublishLog log;
    Core core;
    HomeAssistantComponent* ha = addLivingRoomDevice(core);
    ha->entity("ceiling_light")->stateTopicOverride = "living/room/ceiling/state";
    ha->entity("ceiling_light")->jsonAttributesTopic = "living/room/ceiling/attrs";
    recordPublishes(core, log);
    simulateMqttConnect(core);
    pump(core);

    const String document = lastConfig(log, LIGHT_CONFIG);
    TEST_ASSERT_TRUE_MESSAGE(document.length() > 0, "the light was not announced");
    JsonDocument doc;
    TEST_ASSERT_EQUAL(DeserializationError::Ok, deserializeJson(doc, document).code());

    TEST_ASSERT_EQUAL_STRING("living/room/ceiling/state", doc["stat_t"].as<String>().c_str());
    TEST_ASSERT_EQUAL_STRING("living/room/ceiling/state", doc["bri_stat_t"].as<String>().c_str());
    TEST_ASSERT_EQUAL_STRING("living/room/ceiling/attrs", doc["json_attr_t"].as<String>().c_str());
    TEST_ASSERT_EQUAL_STRING(AVAILABILITY, doc["avty_t"].as<String>().c_str());
    TEST_ASSERT_EQUAL_STRING(LIGHT_SET, expanded(doc, "cmd_t").c_str());
    core.shutdown();
}

// Scenario: Commands still arrive
// Given the light announced this way,
// When `ON` then `128` arrive on its command topic,
// Then the light's command events are emitted as today.
// Clauses and what fails when each is wrong:
// - announced this way: the published cmd_t starts with "~", and the
//   command topic is that value with "~" expanded, as Home Assistant
//   reads it.
// - two events, in order: count 2, ON first, 128 second.
// - for the light: entityId "ceiling_light", component "light".
// - the raw payload: command "ON", then "128".
// Cheapest wrong change: a "~" whose expansion is not under the
// subscribed filter; no event arrives.
void test_commands_on_the_announced_topic_emit_the_light_events() {
    PublishLog log;
    Core core;
    addLivingRoomDevice(core);
    recordPublishes(core, log);
    std::vector<HAEvents::HACommandEvent> events;
    core.on<HAEvents::HACommandEvent>(HAEvents::EVENT_COMMAND,
        [&events](const HAEvents::HACommandEvent& ev) { events.push_back(ev); });
    simulateMqttConnect(core);
    pump(core);

    const String document = lastConfig(log, LIGHT_CONFIG);
    TEST_ASSERT_TRUE_MESSAGE(document.length() > 0, "the light was not announced");
    JsonDocument doc;
    TEST_ASSERT_EQUAL(DeserializationError::Ok, deserializeJson(doc, document).code());
    TEST_ASSERT_TRUE_MESSAGE(doc["cmd_t"].as<String>().startsWith("~"),
        "the light's cmd_t is not written from its base topic \"~\"");
    const String commandTopic = expanded(doc, "cmd_t");

    const char* payloads[] = {"ON", "128"};
    for (const char* payload : payloads) {
        MQTTMessageEvent msg{};
        strncpy(msg.topic, commandTopic.c_str(), MQTT_EVENT_TOPIC_SIZE - 1);
        strncpy(msg.payload, payload, MQTT_EVENT_PAYLOAD_SIZE - 1);
        core.emit<MQTTMessageEvent>(DomoticsCore::MQTTEvents::EVENT_MESSAGE, msg);
        for (int i = 0; i < 5; i++) core.loop();
    }

    TEST_ASSERT_EQUAL_UINT32_MESSAGE(2, events.size(), "the light's command events were not both emitted");
    TEST_ASSERT_EQUAL_STRING("ceiling_light", events[0].entityId);
    TEST_ASSERT_EQUAL_STRING("light", events[0].component);
    TEST_ASSERT_EQUAL_STRING("ON", events[0].command);
    TEST_ASSERT_EQUAL_STRING("ceiling_light", events[1].entityId);
    TEST_ASSERT_EQUAL_STRING("light", events[1].component);
    TEST_ASSERT_EQUAL_STRING("128", events[1].command);
    core.shutdown();
}

static int runAllTests() {
    UNITY_BEGIN();
    RUN_TEST(test_a_long_device_name_announces_the_switch_and_the_light);
    RUN_TEST(test_the_light_topics_expanded_are_the_ones_used_today);
    RUN_TEST(test_a_sensor_document_is_not_longer_than_today);
    RUN_TEST(test_topics_set_by_hand_and_availability_are_written_in_full);
    RUN_TEST(test_commands_on_the_announced_topic_emit_the_light_events);
    return UNITY_END();
}

int main(int argc, char** argv) { return runAllTests(); }

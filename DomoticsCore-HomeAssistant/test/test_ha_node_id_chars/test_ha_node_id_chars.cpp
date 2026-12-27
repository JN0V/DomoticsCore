/**
 * @file test_ha_node_id_chars.cpp
 * @brief A node id holding a character Home Assistant refuses in a topic
 *        (an accent, a dot, an apostrophe, `/`, `#`, `+`) is announced
 *        under a cleaned one: a byte in A-Z a-z 0-9 _ - kept, the first
 *        byte of any other character made one `_`, the following bytes of
 *        a UTF-8 character dropped.
 *
 * The device is a component in a Core with one sensor "temp", given an
 * MQTT connection through mqtt/connected. Every MQTTPublishEvent it emits
 * is recorded, as the MQTT component would receive it, and the discovery
 * document of "temp" is read where Home Assistant reads it.
 */

#include "../ha_test_support.h"
#include <DomoticsCore/HomeAssistantWebUI.h>
#include <map>
#include <string>
#include <vector>

using DomoticsCore::Components::WebUI::HomeAssistantWebUI;

// One publish as the MQTT component would receive it. Kept in a static, so
// a failed assertion's longjmp never leaves the recorder on a stack.
struct Published {
    std::string topic;
    std::string payload;
};
static std::vector<Published> g_published;

static void record(Core& core) {
    g_published.clear();
    core.on<MQTTPublishEvent>(DomoticsCore::MQTTEvents::EVENT_PUBLISH,
        [](const MQTTPublishEvent& ev) {
            g_published.push_back(Published{ev.topic, ev.payload});
        });
}

static void drain(Core& core) {
    for (int i = 0; i < 30; i++) core.loop();
}

static std::string publishedList() {
    std::string out = "published:";
    for (const auto& p : g_published) {
        out += " [" + p.topic + (p.payload.empty() ? " <empty>]" : " <doc>]");
    }
    return out;
}

// The last non-empty document published on `topic`, "" when none was.
static std::string lastDocument(const std::string& topic) {
    std::string last;
    for (const auto& p : g_published) {
        if (p.topic == topic && !p.payload.empty()) last = p.payload;
    }
    return last;
}

// The value of `key` as Home Assistant reads it: a leading "~" replaced by
// the document's "~".
static std::string expanded(JsonDocument& doc, const char* key) {
    if (!doc[key].is<const char*>()) return "<absent>";
    std::string value = doc[key].as<const char*>();
    if (!value.empty() && value[0] == '~' && doc["~"].is<const char*>()) {
        value = std::string(doc["~"].as<const char*>()) + value.substr(1);
    }
    return value;
}

// The sensor "temp" announced under `node`: its document on the five-level
// topic homeassistant/sensor/<node>/temp/config (compared whole, so a node
// id holding a "/" adds a level and fails), its unique id <node>_temp, its
// state topic homeassistant/sensor/<node>/temp/state, the device's
// identifier <node>, and, when asked, the availability topic
// homeassistant/<node>/availability.
static void assertAnnouncedUnder(const std::string& node, bool withAvailability) {
    const std::string configTopic = "homeassistant/sensor/" + node + "/temp/config";
    const std::string document = lastDocument(configTopic);
    const std::string why = "no document on " + configTopic + "; " + publishedList();
    TEST_ASSERT_TRUE_MESSAGE(!document.empty(), why.c_str());

    JsonDocument doc;
    TEST_ASSERT_EQUAL_MESSAGE(DeserializationError::Ok, deserializeJson(doc, document).code(),
                              document.c_str());
    TEST_ASSERT_EQUAL_STRING((node + "_temp").c_str(), doc["uniq_id"].as<const char*>());
    TEST_ASSERT_EQUAL_STRING(("homeassistant/sensor/" + node + "/temp/state").c_str(),
                             expanded(doc, "stat_t").c_str());
    TEST_ASSERT_EQUAL_STRING(node.c_str(), doc["dev"]["ids"][0].as<const char*>());
    if (withAvailability) {
        TEST_ASSERT_EQUAL_STRING(("homeassistant/" + node + "/availability").c_str(),
                                 expanded(doc, "avty_t").c_str());
    }
}

// A device built with the node id `given`, connected, its discovery drained;
// then announced under `expected`, and holding it as its node id.
static void assertConnectsUnder(const char* given, const char* expected) {
    Core core;
    HAConfig config;
    HA::setField(config.nodeId, given, sizeof(config.nodeId));
    auto owned = std::make_unique<HomeAssistantComponent>(config);
    HomeAssistantComponent* ha = owned.get();
    owned->addSensor("temp", "Temperature", "C");
    core.addComponent(std::move(owned));
    core.begin();
    record(core);
    simulateMqttConnect(core);
    drain(core);

    assertAnnouncedUnder(expected, true);
    TEST_ASSERT_EQUAL_STRING(expected, ha->getConfig().nodeId);
    core.shutdown();
}

// Scenario: Accent
// Given a device whose node id would be `capteur_entrée`,
// When MQTT connects,
// Then its topics and unique ids carry `capteur_entr_e`.
// Clauses and what fails when each is wrong:
// - the accent is the two UTF-8 bytes C3 A9: written as escapes, so the
//   source's encoding does not decide it.
// - one `_` for the character, not two: the topic compared whole
//   (capteur_entr__e fails).
// - the topics: config topic, state topic and availability topic, whole.
// - the unique id: uniq_id is capteur_entr_e_temp; the device id too.
// Cheapest wrong change: replacing every non-ASCII byte by `_`; the config
// topic carries capteur_entr__e and the first assertion fails.
void test_an_accent_becomes_one_underscore(void) {
    assertConnectsUnder("capteur_entr\xC3\xA9" "e", "capteur_entr_e");
}

// Scenario: Characters MQTT gives a meaning to
// Given the node ids `garage/door`, `tank_#2` and `level_+`,
// When MQTT connects,
// Then the topics carry `garage_door`, `tank__2` and `level__`, each with
//      the usual five levels.
// Clauses and what fails when each is wrong:
// - `/` replaced: the topic homeassistant/sensor/garage_door/temp/config,
//   compared whole (today's garage/door gives six levels).
// - `#` and `+` replaced, each by one `_`: tank__2 and level__ whole.
// - five levels: the whole-topic comparison holds exactly five.
// - each device on its own: a fresh Core for each node id.
// Cheapest wrong change: replacing `/` alone; tank_#2 stays and fails.
void test_mqtt_wildcards_and_the_level_separator_are_replaced(void) {
    assertConnectsUnder("garage/door", "garage_door");
    assertConnectsUnder("tank_#2", "tank__2");
    assertConnectsUnder("level_+", "level__");
}

// Scenario: Dot and apostrophe
// Given `sensor_v1.2` and `ann's_plug`,
// When MQTT connects,
// Then the topics carry `sensor_v1_2` and `ann_s_plug`.
// Clauses and what fails when each is wrong:
// - the dot replaced: sensor_v1_2 in the topics, whole.
// - the apostrophe replaced: ann_s_plug, whole.
// Cheapest wrong change: cleaning only MQTT's `/`, `#`, `+`; both fail.
void test_a_dot_and_an_apostrophe_are_replaced(void) {
    assertConnectsUnder("sensor_v1.2", "sensor_v1_2");
    assertConnectsUnder("ann's_plug", "ann_s_plug");
}

// Scenario: A valid node id is not touched
// Given the node ids `panel`, `Living_Room-2` and `esp32-demo`,
// When MQTT connects,
// Then the topics carry them unchanged.
// Clauses and what fails when each is wrong:
// - case kept: Living_Room-2 with its capitals (lowercasing fails).
// - `-` and `_` kept, digits kept: Living_Room-2 and esp32-demo whole.
// Kept as today: passes on the base and must keep passing.
void test_a_valid_node_id_is_kept_as_it_is(void) {
    assertConnectsUnder("panel", "panel");
    assertConnectsUnder("Living_Room-2", "Living_Room-2");
    assertConnectsUnder("esp32-demo", "esp32-demo");
}

// Scenario: From the page
// Given the Home Assistant settings card,
// When a person saves the node id `Entrée/1`,
// Then the save succeeds, the card shows `Entr_e_1`, and the entities are
//      announced under it.
// Clauses and what fails when each is wrong:
// - the card: a connected device (node old_node, sensor temp) and its
//   HomeAssistantWebUI; the save through handleWebUIRequest as the
//   dispatcher hands it (field, value).
// - the save succeeds: "success":true in the answer (a refusal fails).
// - the card shows Entr_e_1: node_id of getWebUIData("ha_settings"),
//   parsed, equal to it (today it shows Entrée/1).
// - announced under it: the sensor's document on
//   homeassistant/sensor/Entr_e_1/temp/config with its unique id and
//   device id, after the loops that send it.
// Cheapest wrong change: cleaning the value in the page only for display;
// the document under Entr_e_1 is never sent.
void test_a_node_id_saved_in_the_page_is_cleaned_and_announced(void) {
    Core core;
    HAConfig config;
    HA::setField(config.nodeId, "old_node", sizeof(config.nodeId));
    auto owned = std::make_unique<HomeAssistantComponent>(config);
    HomeAssistantComponent* ha = owned.get();
    owned->addSensor("temp", "Temperature", "C");
    core.addComponent(std::move(owned));
    core.begin();
    simulateMqttConnect(core);
    drain(core);
    HomeAssistantWebUI ui(ha);
    record(core);

    std::map<String, String> params;
    params[String("field")] = String("node_id");
    params[String("value")] = String("Entr\xC3\xA9" "e/1");
    const String response = ui.handleWebUIRequest(String("ha_settings"), String("/api/ui/action"),
                                                  String("POST"), params);
    drain(core);

    TEST_ASSERT_TRUE_MESSAGE(strstr(response.c_str(), "\"success\":true") != nullptr,
                             response.c_str());
    const String card = ui.getWebUIData(String("ha_settings"));
    JsonDocument shown;
    TEST_ASSERT_EQUAL_MESSAGE(DeserializationError::Ok, deserializeJson(shown, card.c_str()).code(),
                              card.c_str());
    TEST_ASSERT_EQUAL_STRING_MESSAGE("Entr_e_1", shown["node_id"].as<const char*>(), card.c_str());
    assertAnnouncedUnder("Entr_e_1", false);
    core.shutdown();
}

// Scenario: After a restart
// Given a node id `capteur_entrée` already stored by an earlier version,
// When the device starts,
// Then it announces itself under `capteur_entr_e`.
// Clauses and what fails when each is wrong:
// - stored by an earlier version: handed to setConfig() the way the
//   stored settings are loaded at boot (getConfig(), the stored node id
//   set in it, setConfig()), not through the constructor.
// - starts: begin(), then MQTT connects.
// - under capteur_entr_e: the sensor's config topic, state topic, unique
//   id and device id; the node id held is capteur_entr_e.
// The availability topic is not checked here: the one held from before
// is kept when the config is handed back, as today.
// Cheapest wrong change: cleaning in the constructor only; setConfig
// keeps capteur_entrée and the first assertion fails.
void test_a_stored_node_id_is_cleaned_at_start(void) {
    Core core;
    auto owned = std::make_unique<HomeAssistantComponent>();
    HomeAssistantComponent* ha = owned.get();
    owned->addSensor("temp", "Temperature", "C");
    core.addComponent(std::move(owned));

    HAConfig stored = ha->getConfig();
    HA::setField(stored.nodeId, "capteur_entr\xC3\xA9" "e", sizeof(stored.nodeId));
    ha->setConfig(stored);

    core.begin();
    record(core);
    simulateMqttConnect(core);
    drain(core);

    assertAnnouncedUnder("capteur_entr_e", false);
    TEST_ASSERT_EQUAL_STRING("capteur_entr_e", ha->getConfig().nodeId);
    core.shutdown();
}

// Scenario: Nothing left to clean
// Given a node id made only of characters that are replaced or dropped,
//       such as `###`,
// When the device starts,
// Then the node id is `___` and the entities are announced.
// Clauses and what fails when each is wrong:
// - the node id is ___: getConfig().nodeId, three underscores (an empty
//   or a fallback id fails).
// - announced: the sensor's document on homeassistant/sensor/___/temp/config
//   with uniq_id ___temp and the matching availability topic.
// Cheapest wrong change: dropping refused bytes instead of replacing them;
// the node id is empty and the topic has an empty level.
void test_a_node_id_of_refused_characters_only_becomes_underscores(void) {
    assertConnectsUnder("###", "___");
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_an_accent_becomes_one_underscore);
    RUN_TEST(test_mqtt_wildcards_and_the_level_separator_are_replaced);
    RUN_TEST(test_a_dot_and_an_apostrophe_are_replaced);
    RUN_TEST(test_a_valid_node_id_is_kept_as_it_is);
    RUN_TEST(test_a_node_id_saved_in_the_page_is_cleaned_and_announced);
    RUN_TEST(test_a_stored_node_id_is_cleaned_at_start);
    RUN_TEST(test_a_node_id_of_refused_characters_only_becomes_underscores);
    return UNITY_END();
}

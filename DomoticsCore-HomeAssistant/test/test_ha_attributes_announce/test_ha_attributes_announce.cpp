/**
 * @file test_ha_attributes_announce.cpp
 * @brief HomeAssistant component: what announcing published attributes leaves
 *        alone — an entity with none, a refused publish, the other entities,
 *        and a discovery pass still under way.
 */

#include <unity.h>
#include <vector>
#include "../ha_test_support.h"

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

static int configsSince(const PublishLog& log, size_t from, const char* topic) {
    int n = 0;
    for (size_t i = from; i < log.size(); i++) {
        if (log.topics[i] == topic && !log.payloads[i].isEmpty()) n++;
    }
    return n;
}

static String lastConfigSince(const PublishLog& log, size_t from, const char* topic) {
    String last;
    for (size_t i = from; i < log.size(); i++) {
        if (log.topics[i] == topic && !log.payloads[i].isEmpty()) last = log.payloads[i];
    }
    return last;
}

// json_attr_t as Home Assistant reads it: a leading "~" is the document's
// base topic (#531). "" when the key is missing.
static String attributesTopicOf(const String& document) {
    JsonDocument doc;
    if (deserializeJson(doc, document)) return String("<not json>");
    if (!doc["json_attr_t"].is<const char*>()) return String("");
    String topic = doc["json_attr_t"].as<String>();
    if (topic.startsWith("~") && doc["~"].is<const char*>()) topic = doc["~"].as<String>() + topic.substring(1);
    return topic;
}

static const char* TEMP_CONFIG = "homeassistant/sensor/test_node/temp/config";
static const char* HUM_CONFIG = "homeassistant/sensor/test_node/hum/config";
static const char* TEMP_ATTRS = "homeassistant/sensor/test_node/temp/attributes";

// The document main sent for this sensor before attributes were announced.
static const char* TEMP_DOCUMENT_WITHOUT_ATTRIBUTES =
    "{\"name\":\"Temperature\",\"uniq_id\":\"test_node_temp\","
    "\"stat_t\":\"homeassistant/sensor/test_node/temp/state\","
    "\"dev\":{\"ids\":[\"test_node\"],\"name\":\"Test Device\","
    "\"mdl\":\"TestModel\",\"mf\":\"TestMfg\",\"sw\":\"2.0.0\"},"
    "\"avty_t\":\"homeassistant/test_node/availability\"}";

static HomeAssistantComponent* addSensors(Core& core) {
    HAConfig config;
    HA::setField(config.nodeId, "test_node", sizeof(config.nodeId));
    HA::setField(config.deviceName, "Test Device", sizeof(config.deviceName));
    HA::setField(config.manufacturer, "TestMfg", sizeof(config.manufacturer));
    HA::setField(config.model, "TestModel", sizeof(config.model));
    HA::setField(config.swVersion, "2.0.0", sizeof(config.swVersion));
    auto ha = std::make_unique<HomeAssistantComponent>(config);
    HomeAssistantComponent* raw = ha.get();
    ha->addSensor("temp", "Temperature");
    ha->addSensor("hum", "Humidity");
    core.addComponent(std::move(ha));
    core.begin();
    return raw;
}

// Scenario: an entity with no attributes is unchanged.
// A sensor that published states but never attributes keeps the exact
// document it had, at connect and at a later discovery pass.
void test_an_entity_with_no_attributes_is_unchanged() {
    PublishLog log;
    Core core;
    HomeAssistantComponent* ha = addSensors(core);
    recordPublishes(core, log);
    simulateMqttConnect(core);
    pump(core);
    ha->publishState("temp", "21.5");
    ha->publishDiscovery();
    pump(core);

    TEST_ASSERT_EQUAL_INT(2, configsSince(log, 0, TEMP_CONFIG));
    for (size_t i = 0; i < log.size(); i++) {
        if (log.topics[i] != TEMP_CONFIG || log.payloads[i].isEmpty()) continue;
        TEST_ASSERT_EQUAL_STRING(TEMP_DOCUMENT_WITHOUT_ATTRIBUTES, log.payloads[i].c_str());
    }
    core.shutdown();
}

// Attributes of one entity announce that entity only: the other's document
// is neither sent again nor given a key.
void test_attributes_of_one_entity_leave_the_others_alone() {
    PublishLog log;
    Core core;
    HomeAssistantComponent* ha = addSensors(core);
    recordPublishes(core, log);
    simulateMqttConnect(core);
    pump(core);

    const size_t mark = log.size();
    JsonDocument attrs;
    attrs["calibrated"] = true;
    ha->publishAttributes("temp", attrs);
    pump(core);
    TEST_ASSERT_EQUAL_INT(0, configsSince(log, mark, HUM_CONFIG));

    const size_t pass = log.size();
    ha->publishDiscovery();
    pump(core);
    TEST_ASSERT_EQUAL_INT(1, configsSince(log, pass, HUM_CONFIG));
    TEST_ASSERT_TRUE(lastConfigSince(log, pass, HUM_CONFIG).indexOf("json_attr_t") < 0);
    // The steps of the issue: the document of "temp" names where they went.
    TEST_ASSERT_EQUAL_STRING(TEMP_ATTRS, attributesTopicOf(lastConfigSince(log, pass, TEMP_CONFIG)).c_str());
    core.shutdown();
}

// A publish the component refused sent nothing: announcing a topic nothing
// was published to would only be a key Home Assistant reads for nothing.
void test_refused_attributes_are_not_announced() {
    PublishLog log;
    Core core;
    HomeAssistantComponent* ha = addSensors(core);
    recordPublishes(core, log);
    simulateMqttConnect(core);
    pump(core);

    const size_t mark = log.size();
    JsonDocument attrs;
    String big;
    for (size_t i = 0; i < MQTT_EVENT_PAYLOAD_SIZE + 10; i++) big += 'x';
    attrs["blob"] = big;
    ha->publishAttributes("temp", attrs);
    pump(core);

    TEST_ASSERT_EQUAL_INT(0, configsSince(log, mark, TEMP_CONFIG));
    TEST_ASSERT_FALSE(ha->entity("temp")->attributesPublished);
    core.shutdown();
}

// Attributes published while a discovery pass has yet to reach the entity:
// the pass sends its document, naming the topic, and nothing sends it twice.
void test_a_pass_under_way_announces_the_topic_once() {
    PublishLog log;
    Core core;
    HAConfig config;
    HA::setField(config.nodeId, "test_node", sizeof(config.nodeId));
    auto owned = std::make_unique<HomeAssistantComponent>(config);
    HomeAssistantComponent* ha = owned.get();
    for (int i = 0; i < 6; i++) owned->addSensor(String("s") + i, String("S") + i);
    owned->addSensor("temp", "Temperature");
    core.addComponent(std::move(owned));
    core.begin();
    recordPublishes(core, log);

    core.emit<bool>(DomoticsCore::MQTTEvents::EVENT_CONNECTED, true);
    core.loop();
    TEST_ASSERT_TRUE_MESSAGE(ha->isDiscoveryPending(), "setup: the pass already ended");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, configsSince(log, 0, TEMP_CONFIG), "setup: temp already sent");

    JsonDocument attrs;
    attrs["calibrated"] = true;
    ha->publishAttributes("temp", attrs);
    pump(core);

    TEST_ASSERT_EQUAL_INT(1, configsSince(log, 0, TEMP_CONFIG));
    TEST_ASSERT_EQUAL_STRING(TEMP_ATTRS, attributesTopicOf(lastConfigSince(log, 0, TEMP_CONFIG)).c_str());
    core.shutdown();
}


// A document the generated attributes topic alone takes over the event field
// is still sent, without that topic, rather than refused whole: a light with
// long names is near the field already, and a refused document would leave
// the light out of Home Assistant after the next removal. Its topics are
// written from "~" (#531), so the names that bring it near the field are the
// device's and the light's, each as long as the device registry takes.
void test_a_document_over_the_field_with_the_topic_is_sent_without_it() {
    PublishLog log;
    Core core;
    HAConfig config;
    HA::setField(config.nodeId, "node_id_of_22_chars_ab", sizeof(config.nodeId));
    HA::setField(config.deviceName, "Device in the far corner of the workshop, under the second shelf",
                 sizeof(config.deviceName));
    HA::setField(config.manufacturer, "Manufacturer of thirty-two chars", sizeof(config.manufacturer));
    HA::setField(config.model, "Model name of thirty-two chars..", sizeof(config.model));
    HA::setField(config.swVersion, "2.14.1", sizeof(config.swVersion));
    auto owned = std::make_unique<HomeAssistantComponent>(config);
    HomeAssistantComponent* ha = owned.get();
    owned->addLight("lamp", "Lamp beside the reading chair in the corner of the living room");
    core.addComponent(std::move(owned));
    core.begin();
    recordPublishes(core, log);
    simulateMqttConnect(core);
    pump(core);

    const char* config_t = "homeassistant/light/node_id_of_22_chars_ab/lamp/config";
    const String before = lastConfigSince(log, 0, config_t);
    TEST_ASSERT_TRUE_MESSAGE(before.length() > 0, "setup: the light was not announced");
    // The generated topic and its key add this much to the document.
    const size_t added = strlen(",\"json_attr_t\":\"~/attributes\"");
    TEST_ASSERT_TRUE_MESSAGE(before.length() < MQTT_EVENT_PAYLOAD_SIZE
                             && before.length() + added >= MQTT_EVENT_PAYLOAD_SIZE,
                             "setup: the topic no longer takes this document over the field");

    JsonDocument attrs;
    attrs["calibrated"] = true;
    ha->publishAttributes("lamp", attrs);
    pump(core);
    const size_t pass = log.size();
    ha->publishDiscovery();
    pump(core);

    TEST_ASSERT_EQUAL_INT(1, configsSince(log, pass, config_t));
    TEST_ASSERT_EQUAL_STRING(before.c_str(), lastConfigSince(log, pass, config_t).c_str());
    TEST_ASSERT_EQUAL_UINT32(0, ha->getStatistics().discoveryRefused);
    core.shutdown();
}

// A connected device with `count` sensors s0..s(count-1), all announced.
static HomeAssistantComponent* addManySensors(Core& core, PublishLog& log, int count) {
    HAConfig config;
    HA::setField(config.nodeId, "test_node", sizeof(config.nodeId));
    auto owned = std::make_unique<HomeAssistantComponent>(config);
    HomeAssistantComponent* ha = owned.get();
    for (int i = 0; i < count; i++) owned->addSensor(String("s") + i, String("S") + i);
    core.addComponent(std::move(owned));
    core.begin();
    recordPublishes(core, log);
    simulateMqttConnect(core);
    for (int i = 0; i < count + 10; i++) core.loop();
    return ha;
}

static int countSince(const PublishLog& log, size_t from, const String& topic, const char* payload = nullptr) {
    int n = 0;
    for (size_t i = from; i < log.size(); i++) {
        if (log.topics[i] != topic) continue;
        if (payload && log.payloads[i] != payload) continue;
        n++;
    }
    return n;
}

// 20 sensors publish their first attributes in one loop turn: all 20 leave,
// and every document is sent again naming its topic, on later turns. Sending
// each document from the publish put 40 events on a queue that holds 32.
void test_first_attributes_of_many_entities_in_one_turn_all_leave() {
    PublishLog log;
    Core core;
    HomeAssistantComponent* ha = addManySensors(core, log, 20);

    const size_t mark = log.size();
    for (int i = 0; i < 20; i++) {
        JsonDocument attrs;
        attrs["calibrated"] = true;
        ha->publishAttributes(String("s") + i, attrs);
    }
    for (int i = 0; i < 40; i++) core.loop();

    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, core.getEventBus().getDroppedCount(), "events were dropped");
    for (int i = 0; i < 20; i++) {
        const String base = String("homeassistant/sensor/test_node/s") + i;
        const String attrsTopic = base + "/attributes";
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, countSince(log, mark, attrsTopic, "{\"calibrated\":true}"),
            (String("attributes lost for s") + i).c_str());
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, countSince(log, mark, base + "/config"),
            (String("document not sent again once for s") + i).c_str());
        TEST_ASSERT_EQUAL_STRING_MESSAGE(attrsTopic.c_str(),
            attributesTopicOf(lastConfigSince(log, mark, (base + "/config").c_str())).c_str(),
            (String("document does not name the topic for s") + i).c_str());
    }
    core.shutdown();
}

// 12 sensors publish a state and their first attributes in one loop turn:
// the 12 states and the 12 attributes all leave, as before attributes were
// announced; the documents follow.
void test_states_and_first_attributes_in_one_turn_all_leave() {
    PublishLog log;
    Core core;
    HomeAssistantComponent* ha = addManySensors(core, log, 12);

    const size_t mark = log.size();
    for (int i = 0; i < 12; i++) {
        ha->publishState(String("s") + i, String("21.5"));
        JsonDocument attrs;
        attrs["calibrated"] = true;
        ha->publishAttributes(String("s") + i, attrs);
    }
    for (int i = 0; i < 40; i++) core.loop();

    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, core.getEventBus().getDroppedCount(), "events were dropped");
    for (int i = 0; i < 12; i++) {
        const String base = String("homeassistant/sensor/test_node/s") + i;
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, countSince(log, mark, base + "/state", "21.5"),
            (String("state lost for s") + i).c_str());
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, countSince(log, mark, base + "/attributes", "{\"calibrated\":true}"),
            (String("attributes lost for s") + i).c_str());
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, countSince(log, mark, base + "/config"),
            (String("document not sent again once for s") + i).c_str());
    }
    core.shutdown();
}

static int runAllTests() {
    UNITY_BEGIN();
    RUN_TEST(test_an_entity_with_no_attributes_is_unchanged);
    RUN_TEST(test_attributes_of_one_entity_leave_the_others_alone);
    RUN_TEST(test_refused_attributes_are_not_announced);
    RUN_TEST(test_a_pass_under_way_announces_the_topic_once);
    RUN_TEST(test_a_document_over_the_field_with_the_topic_is_sent_without_it);
    RUN_TEST(test_first_attributes_of_many_entities_in_one_turn_all_leave);
    RUN_TEST(test_states_and_first_attributes_in_one_turn_all_leave);
    return UNITY_END();
}

int main(int argc, char** argv) { return runAllTests(); }

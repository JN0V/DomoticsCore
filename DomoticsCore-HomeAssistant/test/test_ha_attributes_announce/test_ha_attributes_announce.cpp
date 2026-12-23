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
    TEST_ASSERT_TRUE(lastConfigSince(log, pass, TEMP_CONFIG).indexOf(
        String("\"json_attr_t\":\"") + TEMP_ATTRS + "\"") >= 0);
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
    TEST_ASSERT_TRUE(lastConfigSince(log, 0, TEMP_CONFIG).indexOf(
        String("\"json_attr_t\":\"") + TEMP_ATTRS + "\"") >= 0);
    core.shutdown();
}

static int runAllTests() {
    UNITY_BEGIN();
    RUN_TEST(test_an_entity_with_no_attributes_is_unchanged);
    RUN_TEST(test_attributes_of_one_entity_leave_the_others_alone);
    RUN_TEST(test_refused_attributes_are_not_announced);
    RUN_TEST(test_a_pass_under_way_announces_the_topic_once);
    return UNITY_END();
}

int main(int argc, char** argv) { return runAllTests(); }

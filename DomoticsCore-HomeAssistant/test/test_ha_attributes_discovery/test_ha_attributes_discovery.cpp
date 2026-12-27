/**
 * @file test_ha_attributes_discovery.cpp
 * @brief HomeAssistant component: attributes published for an entity are
 *        announced in its discovery document, once.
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

static const char* TEMP_CONFIG = "homeassistant/sensor/test_node/temp/config";

static void recordPublishes(Core& core, PublishLog& log) {
    core.on<MQTTPublishEvent>(DomoticsCore::MQTTEvents::EVENT_PUBLISH,
        [&log](const MQTTPublishEvent& ev) {
            log.topics.push_back(String(ev.topic));
            log.payloads.push_back(String(ev.payload));
        });
}

static void pump(Core& core) {
    for (int i = 0; i < 10; i++) core.loop();
}

// Non-empty config documents of "temp" sent at or after index `from`.
static int tempConfigsSince(const PublishLog& log, size_t from) {
    int n = 0;
    for (size_t i = from; i < log.size(); i++) {
        if (log.topics[i] == TEMP_CONFIG && !log.payloads[i].isEmpty()) n++;
    }
    return n;
}

// The last non-empty config document of "temp" sent at or after `from`.
static String lastTempConfigSince(const PublishLog& log, size_t from) {
    String last;
    for (size_t i = from; i < log.size(); i++) {
        if (log.topics[i] == TEMP_CONFIG && !log.payloads[i].isEmpty()) last = log.payloads[i];
    }
    return last;
}

// The first non-empty config document of "temp" sent at or after `from`.
static String firstTempConfigSince(const PublishLog& log, size_t from) {
    for (size_t i = from; i < log.size(); i++) {
        if (log.topics[i] == TEMP_CONFIG && !log.payloads[i].isEmpty()) return log.payloads[i];
    }
    return String();
}

// The topic the attributes payload was published to, at or after `from`.
static String topicOfPayloadSince(const PublishLog& log, size_t from, const char* payload) {
    String topic;
    for (size_t i = from; i < log.size(); i++) {
        if (log.payloads[i] == payload) topic = log.topics[i];
    }
    return topic;
}

// The document's json_attr_t, "" when absent, "<not json>" when unparsable.
static String attributesTopicOf(const String& document) {
    JsonDocument doc;
    if (deserializeJson(doc, document)) return String("<not json>");
    if (!doc["json_attr_t"].is<const char*>()) return String("");
    // As Home Assistant reads it: a leading "~" is the document's base topic (#531).
    String topic = doc["json_attr_t"].as<String>();
    if (topic.startsWith("~") && doc["~"].is<const char*>()) topic = doc["~"].as<String>() + topic.substring(1);
    return topic;
}

static HomeAssistantComponent* addTempSensor(Core& core, const char* handSetTopic = nullptr) {
    HAConfig config;
    HA::setField(config.nodeId, "test_node", sizeof(config.nodeId));
    auto ha = std::make_unique<HomeAssistantComponent>(config);
    HomeAssistantComponent* raw = ha.get();
    ha->addSensor("temp", "Temperature");
    if (handSetTopic) ha->entity("temp")->jsonAttributesTopic = handSetTopic;
    core.addComponent(std::move(ha));
    core.begin();
    return raw;
}

// Scenario: published attributes are announced.
// Given a connected device whose sensor "temp" was already announced, with
//   no attributes topic set by hand,
// When attributes are published for "temp",
// Then the discovery document of "temp" is sent again, and it names the
//   topic the attributes were sent to.
// Clauses:
// - Given connected and announced: simulateMqttConnect, then an assertion
//   that a "temp" config without json_attr_t went out before the publish.
// - Given nothing set by hand: jsonAttributesTopic is never set here.
// - Then sent again: a "temp" config after the publish (count >= 1).
// - Then which entity: only the "temp" config topic is counted.
// - Then names the topic: json_attr_t equals the topic the attributes
//   payload was published to, compared exactly.
// Cheapest wrong change: re-sending the same document unchanged; the
// json_attr_t comparison fails it.
void test_published_attributes_are_announced() {
    PublishLog log;
    Core core;
    HomeAssistantComponent* ha = addTempSensor(core);
    recordPublishes(core, log);
    simulateMqttConnect(core);
    pump(core);

    TEST_ASSERT_EQUAL_INT_MESSAGE(1, tempConfigsSince(log, 0),
        "setup: temp was not announced at connect");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("", attributesTopicOf(lastTempConfigSince(log, 0)).c_str(),
        "setup: the first document already names an attributes topic");

    const size_t mark = log.size();
    JsonDocument attrs;
    attrs["battery"] = 87;
    ha->publishAttributes("temp", attrs);
    pump(core);

    const String attrTopic = topicOfPayloadSince(log, mark, "{\"battery\":87}");
    TEST_ASSERT_FALSE_MESSAGE(attrTopic.isEmpty(), "the attributes were never published");

    TEST_ASSERT_TRUE_MESSAGE(tempConfigsSince(log, mark) >= 1,
        "no discovery document of temp was sent after its attributes were published");
    TEST_ASSERT_EQUAL_STRING_MESSAGE(attrTopic.c_str(),
        attributesTopicOf(lastTempConfigSince(log, mark)).c_str(),
        "the document sent again does not name the topic the attributes went to");

    core.shutdown();
}

// Scenario: attributes published before the connection are announced at
//   the first discovery.
// Given the sensor "temp", attributes published while the broker is not
//   connected (after begin, before the first connect),
// When the device connects and sends discovery,
// Then the discovery document of "temp" names the attributes topic.
// Clauses:
// - Given not connected: publishAttributes is called before any connect.
// - When connects: simulateMqttConnect, then the pass and the drain.
// - Then the document of the first discovery names the topic: the FIRST
//   "temp" config sent (the one of the connect pass) has json_attr_t
//   equal to the topic the held attributes were published to.
// Cheapest wrong change: announcing only once the held attributes are
// drained after the pass; the first document then lacks the key and the
// first-config assertion fails it.
void test_attributes_published_before_the_connection_are_announced_at_first_discovery() {
    PublishLog log;
    Core core;
    HomeAssistantComponent* ha = addTempSensor(core);
    recordPublishes(core, log);

    JsonDocument attrs;
    attrs["battery"] = 87;
    ha->publishAttributes("temp", attrs);
    pump(core);

    simulateMqttConnect(core);
    pump(core);

    const String attrTopic = topicOfPayloadSince(log, 0, "{\"battery\":87}");
    TEST_ASSERT_FALSE_MESSAGE(attrTopic.isEmpty(), "the held attributes were never published");
    TEST_ASSERT_TRUE_MESSAGE(tempConfigsSince(log, 0) >= 1, "temp was never announced");
    TEST_ASSERT_EQUAL_STRING_MESSAGE(attrTopic.c_str(),
        attributesTopicOf(firstTempConfigSince(log, 0)).c_str(),
        "the document of the first discovery does not name the attributes topic");

    core.shutdown();
}

// Scenario: a topic set by hand is kept.
// Given an entity whose attributes topic was set by hand ("site/temp/attrs"),
// When its discovery document is built (at connect, and again by a
//   discovery pass after attributes were published),
// Then it names that topic, and the attributes go there.
// Clauses:
// - names that topic: every "temp" config sent has json_attr_t exactly
//   "site/temp/attrs"; a discovery pass is forced after the publish and
//   at least one "temp" config is asserted sent after it.
// - the attributes go there: the attributes payload's topic is exactly it.
// Cheapest wrong change: overwriting the hand-set topic with the generated
// one once attributes were published; the forced discovery's document
// then names the generated topic and fails.
void test_a_topic_set_by_hand_is_kept() {
    PublishLog log;
    Core core;
    HomeAssistantComponent* ha = addTempSensor(core, "site/temp/attrs");
    recordPublishes(core, log);
    simulateMqttConnect(core);
    pump(core);

    JsonDocument attrs;
    attrs["battery"] = 87;
    ha->publishAttributes("temp", attrs);
    pump(core);

    TEST_ASSERT_EQUAL_STRING_MESSAGE("site/temp/attrs",
        topicOfPayloadSince(log, 0, "{\"battery\":87}").c_str(),
        "the attributes did not go to the topic set by hand");

    const size_t mark = log.size();
    ha->publishDiscovery();
    pump(core);

    TEST_ASSERT_TRUE_MESSAGE(tempConfigsSince(log, mark) >= 1,
        "no discovery document of temp was built after the publish");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("site/temp/attrs",
        attributesTopicOf(lastTempConfigSince(log, mark)).c_str(),
        "the discovery document built after the publish does not name the topic set by hand");
    for (size_t i = 0; i < log.size(); i++) {
        if (log.topics[i] != TEMP_CONFIG || log.payloads[i].isEmpty()) continue;
        TEST_ASSERT_EQUAL_STRING_MESSAGE("site/temp/attrs",
            attributesTopicOf(log.payloads[i]).c_str(),
            "a discovery document of temp does not name the topic set by hand");
    }

    core.shutdown();
}

// Scenario: the document is announced again once, not at each publish.
// Given a sensor whose discovery document already names the attributes
//   topic (reached by one publish of attributes while connected: once the
//   change is in, that publish announces it),
// When attributes are published 3 more times,
// Then no discovery document is sent again.
// A guard: today no publish of attributes sends a discovery document, so
// this holds on the base; it must keep holding once the first publish
// announces the topic.
// Clauses:
// - Given connected and one publish done: simulateMqttConnect, then one
//   publishAttributes and the loop, before the mark.
// - When 3 more times: three publishes after the mark.
// - Then none sent: zero "temp" configs after the mark, asserted first.
// - the three publishes did happen: each payload asserted published to
//   the same topic as the first.
// Cheapest wrong change: re-announcing at every publish; the zero count
// fails it.
void test_the_document_is_announced_again_once_not_at_each_publish() {
    PublishLog log;
    Core core;
    HomeAssistantComponent* ha = addTempSensor(core);
    recordPublishes(core, log);
    simulateMqttConnect(core);
    pump(core);

    JsonDocument first;
    first["battery"] = 87;
    ha->publishAttributes("temp", first);
    pump(core);

    const size_t mark = log.size();
    JsonDocument a; a["battery"] = 86;
    JsonDocument b; b["battery"] = 85;
    JsonDocument c; c["battery"] = 84;
    ha->publishAttributes("temp", a);
    pump(core);
    ha->publishAttributes("temp", b);
    pump(core);
    ha->publishAttributes("temp", c);
    pump(core);

    TEST_ASSERT_EQUAL_INT_MESSAGE(0, tempConfigsSince(log, mark),
        "the discovery document was sent again at a later publish of attributes");

    const String attrTopic = topicOfPayloadSince(log, 0, "{\"battery\":87}");
    TEST_ASSERT_FALSE_MESSAGE(attrTopic.isEmpty(), "the attributes were never published");
    TEST_ASSERT_EQUAL_STRING(attrTopic.c_str(), topicOfPayloadSince(log, mark, "{\"battery\":86}").c_str());
    TEST_ASSERT_EQUAL_STRING(attrTopic.c_str(), topicOfPayloadSince(log, mark, "{\"battery\":85}").c_str());
    TEST_ASSERT_EQUAL_STRING(attrTopic.c_str(), topicOfPayloadSince(log, mark, "{\"battery\":84}").c_str());

    core.shutdown();
}

static int runAllTests() {
    UNITY_BEGIN();
    RUN_TEST(test_published_attributes_are_announced);
    RUN_TEST(test_attributes_published_before_the_connection_are_announced_at_first_discovery);
    RUN_TEST(test_a_topic_set_by_hand_is_kept);
    RUN_TEST(test_the_document_is_announced_again_once_not_at_each_publish);
    return UNITY_END();
}

int main(int argc, char** argv) { return runAllTests(); }

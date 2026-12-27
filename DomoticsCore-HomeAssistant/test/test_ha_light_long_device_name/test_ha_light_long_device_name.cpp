// A light on a device whose name is 25 characters long (#531): the issue's
// own test first, then the other generated documents the base topic "~"
// reaches or leaves alone.
#include <unity.h>
#include <cstdio>
#include <cstring>
#include <vector>
#include <DomoticsCore/Core.h>
#include <DomoticsCore/HomeAssistant.h>
#include <DomoticsCore/MQTT.h>
using namespace DomoticsCore;
using namespace DomoticsCore::Components;
using namespace DomoticsCore::Components::HomeAssistant;

static std::vector<String> topics;
static std::vector<size_t> sizes;
void setUp() { topics.clear(); sizes.clear(); }
void tearDown() {}

static size_t announced(const char* topic) {
    for (size_t i = 0; i < topics.size(); ++i) if (topics[i] == String(topic)) return sizes[i];
    return 0;
}

void test_the_light_of_a_long_named_device_is_announced() {
    Core core;
    HAConfig cfg;                                   // as System fills it from the device name
    HA::setField(cfg.deviceName, "Living Room Ceiling Light", sizeof(cfg.deviceName));
    HA::setField(cfg.nodeId, "living_room_ceiling_light", sizeof(cfg.nodeId));
    HA::setField(cfg.manufacturer, "DomoticsCore", sizeof(cfg.manufacturer));
    HA::setField(cfg.model, "ESP32-D0WD-V3", sizeof(cfg.model));
    HA::setField(cfg.swVersion, "1.0.0", sizeof(cfg.swVersion));
    auto ha = std::make_unique<HomeAssistantComponent>(cfg);
    HomeAssistantComponent* h = ha.get();
    h->addSwitch("relay", "Relay");
    h->addLight("ceiling_light", "Ceiling Light");
    core.addComponent(std::move(ha));
    core.begin();
    core.getEventBus().subscribe(String(DomoticsCore::MQTTEvents::EVENT_PUBLISH), [](const void* data) {
        const MQTTPublishEvent& ev = *reinterpret_cast<const MQTTPublishEvent*>(data);
        topics.push_back(String(ev.topic));
        sizes.push_back(strlen(ev.payload));
    }, nullptr);
    core.emit<bool>(DomoticsCore::MQTTEvents::EVENT_CONNECTED, true);
    for (int i = 0; i < 50; ++i) core.loop();

    const size_t sw = announced("homeassistant/switch/living_room_ceiling_light/relay/config");
    const size_t light = announced("homeassistant/light/living_room_ceiling_light/ceiling_light/config");
    printf("switch document: %zu bytes; light document: %zu bytes; refused: %u\n",
           sw, light, (unsigned)h->getStatistics().discoveryRefused);
    TEST_ASSERT_TRUE_MESSAGE(sw > 0, "the switch is announced");
    TEST_ASSERT_TRUE_MESSAGE(light > 0, "the light is announced");
}

static JsonObject deviceOf(JsonDocument& deviceDoc) {
    JsonObject device = deviceDoc.to<JsonObject>();
    device["name"] = "Dev";
    return device;
}

// A switch names its state and command topics: both are written from "~".
void test_a_switch_writes_its_two_topics_from_the_base() {
    HASwitch sw("relay", "Relay");
    JsonDocument doc, deviceDoc;
    sw.buildDiscoveryPayload(doc, "node", "homeassistant", deviceOf(deviceDoc), "homeassistant/node/availability");
    TEST_ASSERT_EQUAL_STRING("homeassistant/switch/node/relay", doc["~"].as<String>().c_str());
    TEST_ASSERT_EQUAL_STRING("~/state", doc["stat_t"].as<String>().c_str());
    TEST_ASSERT_EQUAL_STRING("~/set", doc["cmd_t"].as<String>().c_str());
    TEST_ASSERT_EQUAL_STRING("homeassistant/node/availability", doc["avty_t"].as<String>().c_str());
}

// A button names one topic, its command topic: written in full, no "~".
// Once attributes were published it names two, and "~" pays again; the state
// topic it drops never counts.
void test_a_button_uses_the_base_only_with_its_attributes_topic() {
    HAButton button("restart", "Restart");
    JsonDocument doc, deviceDoc;
    button.buildDiscoveryPayload(doc, "node", "homeassistant", deviceOf(deviceDoc), "");
    TEST_ASSERT_TRUE(doc["~"].isNull());
    TEST_ASSERT_TRUE(doc["stat_t"].isNull());
    TEST_ASSERT_EQUAL_STRING("homeassistant/button/node/restart/set", doc["cmd_t"].as<String>().c_str());

    button.attributesPublished = true;
    JsonDocument withAttrs, deviceDoc2;
    button.buildDiscoveryPayload(withAttrs, "node", "homeassistant", deviceOf(deviceDoc2), "");
    TEST_ASSERT_EQUAL_STRING("homeassistant/button/node/restart", withAttrs["~"].as<String>().c_str());
    TEST_ASSERT_EQUAL_STRING("~/set", withAttrs["cmd_t"].as<String>().c_str());
    TEST_ASSERT_EQUAL_STRING("~/attributes", withAttrs["json_attr_t"].as<String>().c_str());
    TEST_ASSERT_TRUE(withAttrs["stat_t"].isNull());
}

// A sensor whose state topic was set by hand, with attributes published,
// names its generated base once: the attributes topic stays in full.
void test_a_hand_set_state_topic_does_not_count_toward_the_base() {
    HASensor sensor("temp", "Temperature");
    sensor.stateTopicOverride = "homeassistant/sensor/node/temp/state";  // by hand, even if it looks generated
    sensor.attributesPublished = true;
    JsonDocument doc, deviceDoc;
    sensor.buildDiscoveryPayload(doc, "node", "homeassistant", deviceOf(deviceDoc), "");
    TEST_ASSERT_TRUE(doc["~"].isNull());
    TEST_ASSERT_EQUAL_STRING("homeassistant/sensor/node/temp/state", doc["stat_t"].as<String>().c_str());
    TEST_ASSERT_EQUAL_STRING("homeassistant/sensor/node/temp/attributes", doc["json_attr_t"].as<String>().c_str());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_the_light_of_a_long_named_device_is_announced);
    RUN_TEST(test_a_switch_writes_its_two_topics_from_the_base);
    RUN_TEST(test_a_button_uses_the_base_only_with_its_attributes_topic);
    RUN_TEST(test_a_hand_set_state_topic_does_not_count_toward_the_base);
    return UNITY_END();
}

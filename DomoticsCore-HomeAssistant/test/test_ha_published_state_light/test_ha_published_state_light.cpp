/**
 * @file test_ha_published_state_light.cpp
 * @brief What publishStateJson() records on a light beyond the acceptance
 *        case: OFF, a key the document lacks, a value off the scale, and an
 *        entity with no state field.
 */

#include <unity.h>
#include "../ha_test_support.h"

struct Fixture {
    Core core;
    HomeAssistantComponent* ha = nullptr;
    HALight* lamp = nullptr;
    Fixture() {
        HAConfig config;
        HA::setField(config.nodeId, "test_node", sizeof(config.nodeId));
        auto comp = std::make_unique<HomeAssistantComponent>(config);
        ha = comp.get();
        ha->addLight("lamp", "Lamp");
        ha->addSensor("temp", "Temp", "C");
        core.addComponent(std::move(comp));
        core.begin();
        simulateMqttConnect(core);
        lamp = static_cast<HALight*>(ha->entity("lamp"));
    }
    ~Fixture() { core.shutdown(); }
    void publish(const char* json) {
        JsonDocument doc;
        deserializeJson(doc, json);
        ha->publishStateJson("lamp", doc);
    }
};

void test_light_publish_off_reads_false() {
    Fixture f;
    f.lamp->state = true;  // as a command left it
    f.lamp->brightness = 200;
    f.publish("{\"state\":\"OFF\",\"brightness\":0}");
    TEST_ASSERT_FALSE(f.lamp->state);
    TEST_ASSERT_EQUAL_UINT8(0, f.lamp->brightness);
}

void test_light_key_absent_leaves_field() {
    Fixture f;
    f.publish("{\"state\":\"ON\",\"brightness\":90}");
    f.publish("{\"brightness\":40}");
    TEST_ASSERT_TRUE_MESSAGE(f.lamp->state, "a document without state changed it");
    TEST_ASSERT_EQUAL_UINT8(40, f.lamp->brightness);
    f.publish("{\"state\":\"OFF\"}");
    TEST_ASSERT_FALSE(f.lamp->state);
    TEST_ASSERT_EQUAL_UINT8_MESSAGE(40, f.lamp->brightness, "a document without brightness changed it");
}

void test_light_brightness_off_scale_leaves_field() {
    Fixture f;
    f.publish("{\"state\":\"ON\",\"brightness\":90}");
    f.publish("{\"brightness\":300}");
    TEST_ASSERT_EQUAL_UINT8(90, f.lamp->brightness);
}

void test_light_command_still_sets_fields() {
    Fixture f;
    f.publish("{\"state\":\"OFF\",\"brightness\":0}");
    MQTTMessageEvent msg{};
    strncpy(msg.topic, "homeassistant/light/test_node/lamp/set", MQTT_EVENT_TOPIC_SIZE - 1);
    strncpy(msg.payload, "{\"state\":\"ON\",\"brightness\":77}", MQTT_EVENT_PAYLOAD_SIZE - 1);
    f.core.emit<MQTTMessageEvent>(DomoticsCore::MQTTEvents::EVENT_MESSAGE, msg);
    for (int i = 0; i < 5; i++) f.core.loop();
    TEST_ASSERT_TRUE(f.lamp->state);
    TEST_ASSERT_EQUAL_UINT8(77, f.lamp->brightness);
}

void test_sensor_publish_unchanged() {
    Fixture f;
    f.ha->publishState("temp", 21.5f);  // an entity without a state field: no effect, no crash
    TEST_ASSERT_FALSE(f.lamp->state);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_light_publish_off_reads_false);
    RUN_TEST(test_light_key_absent_leaves_field);
    RUN_TEST(test_light_brightness_off_scale_leaves_field);
    RUN_TEST(test_light_command_still_sets_fields);
    RUN_TEST(test_sensor_publish_unchanged);
    return UNITY_END();
}

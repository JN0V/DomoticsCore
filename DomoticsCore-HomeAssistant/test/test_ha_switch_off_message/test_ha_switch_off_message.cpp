/**
 * @file test_ha_switch_off_message.cpp
 * @brief HomeAssistant names the message MQTT sends when switched off: its
 * availability topic, `offline`, following the topic wherever it moves.
 */

#include <unity.h>
#include "../ha_test_support.h"

namespace {

struct Device {
    Core core;
    MQTTComponent* mqtt = nullptr;
    HomeAssistantComponent* ha = nullptr;

    explicit Device(const HAConfig& haCfg, bool enableLWT = true) {
        MQTTConfig mc;
        mc.clientId = "panel";
        mc.enableLWT = enableLWT;
        auto m = std::make_unique<MQTTComponent>(mc);
        mqtt = m.get();
        core.addComponent(std::move(m));
        auto h = std::make_unique<HomeAssistantComponent>(haCfg);
        ha = h.get();
        core.addComponent(std::move(h));
        core.begin();
    }
    ~Device() { core.shutdown(); }
};

HAConfig nodeConfig() {
    HAConfig cfg;
    HA::setField(cfg.nodeId, "test_node", sizeof(cfg.nodeId));
    return cfg;
}

}  // namespace

void test_begin_names_the_availability_topic_and_offline() {
    Device d(nodeConfig());
    TEST_ASSERT_EQUAL_STRING(d.ha->getConfig().availabilityTopic, d.mqtt->getSwitchOffTopic().c_str());
    // The topic adopted from the will.
    TEST_ASSERT_EQUAL_STRING("panel/status", d.mqtt->getSwitchOffTopic().c_str());
}

void test_with_the_last_will_off_the_availability_topic_is_still_named() {
    Device d(nodeConfig(), false);
    TEST_ASSERT_EQUAL_STRING(d.ha->getConfig().availabilityTopic, d.mqtt->getSwitchOffTopic().c_str());
    TEST_ASSERT_FALSE(d.mqtt->getSwitchOffTopic().isEmpty());
}

void test_a_topic_set_later_is_followed() {
    Device d(nodeConfig());
    HAConfig cfg = d.ha->getConfig();
    HA::setField(cfg.availabilityTopic, "house/panel/avail", sizeof(cfg.availabilityTopic));
    d.ha->setConfig(cfg);
    TEST_ASSERT_EQUAL_STRING("house/panel/avail", d.mqtt->getSwitchOffTopic().c_str());
}

void test_home_assistant_off_names_none_and_on_again_names_it_back() {
    Device d(nodeConfig());
    d.ha->shutdown();
    TEST_ASSERT_TRUE(d.mqtt->getSwitchOffTopic().isEmpty());
    d.ha->begin();
    TEST_ASSERT_EQUAL_STRING(d.ha->getConfig().availabilityTopic, d.mqtt->getSwitchOffTopic().c_str());
}

void test_switching_mqtt_off_sends_offline_on_the_availability_topic() {
    HAL::Platform::setMillisForTest(1000);
    HAL::WiFiImpl::setConnectedForTest(true);
    Device d(nodeConfig());
    MQTTConfig mc = d.mqtt->getConfig();
    mc.broker = "broker.test";
    d.mqtt->setConfig(mc);
    TEST_ASSERT_TRUE(d.mqtt->connect());
    for (int i = 0; i < 5; i++) d.core.loop();

    d.mqtt->switchOff();

    TEST_ASSERT_EQUAL_STRING(d.ha->getConfig().availabilityTopic, d.mqtt->getClientForTest()->lastTopic.c_str());
    TEST_ASSERT_EQUAL_STRING("offline", d.mqtt->getClientForTest()->lastPayload.c_str());
    TEST_ASSERT_TRUE(d.mqtt->getClientForTest()->lastRetained);
    TEST_ASSERT_FALSE(d.mqtt->isConnected());
    HAL::Platform::resetMillisForTest();
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_begin_names_the_availability_topic_and_offline);
    RUN_TEST(test_with_the_last_will_off_the_availability_topic_is_still_named);
    RUN_TEST(test_a_topic_set_later_is_followed);
    RUN_TEST(test_home_assistant_off_names_none_and_on_again_names_it_back);
    RUN_TEST(test_switching_mqtt_off_sends_offline_on_the_availability_topic);
    return UNITY_END();
}

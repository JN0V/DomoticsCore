/**
 * @file test_ha_switched_off_latest.cpp
 * @brief MQTT switched off in the page, then on: Home Assistant gets its
 * availability, its discovery, then the latest value, never one in between.
 *
 * The real MQTT component and the Home Assistant component in one Core, the
 * page's provider in front of MQTT. The stub client keeps only the last
 * message and a count: with the rate limit at one message a second and one
 * Core loop() a second, each message is read as it leaves.
 */

#include "../ha_test_support.h"
#include <DomoticsCore/MQTTWebUI.h>

#include <map>
#include <string>
#include <vector>

namespace {

std::map<String, String> fieldValue(const char* field, const char* value) {
    std::map<String, String> params;
    params[String("field")] = String(field);
    params[String("value")] = String(value);
    return params;
}

bool succeeded(const String& response) {
    return strstr(response.c_str(), "\"success\":true") != nullptr;
}

bool endsWith(const std::string& s, const char* suffix) {
    const size_t n = strlen(suffix);
    return s.size() >= n && s.compare(s.size() - n, n, suffix) == 0;
}

struct Wire {
    std::vector<std::string> topics;
    std::vector<std::string> payloads;
    uint32_t total = 0;
    uint32_t bursts = 0;
    uint32_t seen = 0;
    HAL::MQTT::MQTTClientImpl* client = nullptr;

    void start(MQTTComponent& m) {
        topics.clear();
        payloads.clear();
        total = 0;
        bursts = 0;
        client = m.getClientForTest();
        seen = client->getPublishCount();
    }

    void sample(MQTTComponent& m) {
        HAL::MQTT::MQTTClientImpl* c = m.getClientForTest();
        if (c != client) {
            client = c;
            seen = 0;
        }
        const uint32_t n = c->getPublishCount();
        if (n > seen) {
            topics.push_back(c->lastTopic);
            payloads.push_back(c->lastPayload);
            total += n - seen;
            if (n - seen > 1) bursts++;
        }
        seen = n;
    }
};

struct Device {
    Core core;
    MQTTComponent* mqtt = nullptr;
    HomeAssistantComponent* ha = nullptr;
    std::unique_ptr<WebUI::MQTTWebUI> ui;
    Wire wire;

    Device() {
        HAL::Platform::setMillisForTest(1000);
        HAL::WiFiImpl::setConnectedForTest(true);
        MQTTConfig mc;
        mc.broker = "broker.test";
        mc.port = 1883;
        mc.clientId = "panel";
        mc.publishRateLimit = 1;
        auto m = std::make_unique<MQTTComponent>(mc);
        mqtt = m.get();
        core.addComponent(std::move(m));
        HAConfig hc;
        HA::setField(hc.nodeId, "test_node", sizeof(hc.nodeId));
        auto h = std::make_unique<HomeAssistantComponent>(hc);
        ha = h.get();
        ha->addSensor("temp", "Temperature", "°C", "temperature");
        core.addComponent(std::move(h));
        core.begin();
        ui.reset(new WebUI::MQTTWebUI(mqtt));
        wire.start(*mqtt);
    }
    ~Device() {
        core.shutdown();
        HAL::Platform::resetMillisForTest();
    }

    String postEnabled(const char* value) {
        String r = ui->handleWebUIRequest(String("mqtt_settings"), String("/api/ui/action"),
                                          String("POST"), fieldValue("enabled", value));
        wire.sample(*mqtt);
        return r;
    }

    void ticks(int seconds) {
        for (int i = 0; i < seconds; ++i) {
            HAL::Platform::advanceMillisForTest(1000);
            core.loop();
            wire.sample(*mqtt);
        }
    }
};

}  // namespace

// Latest Home Assistant value
// Given a sensor temp at 20.0 and MQTT switched off in the page,
// When temp is published 22.0 then 23.0 and MQTT is switched on,
// Then the broker receives online, the discovery document, then 23.0, and
// never 22.0.
//
// Clauses:
// - a sensor temp at 20.0 (Given): the sensor added, the device connected,
//   20.0 published and seen leaving on temp's state topic.
// - switched off in the page (Given): enabled=false posted, success
//   asserted, then loops so Home Assistant hears of the disconnection (this
//   scenario is not the value published before it hears of it).
// - 22.0 then 23.0 (When): two publishState() calls while off.
// - switched on (When): enabled=true posted, success asserted.
// - never 22.0 (Then): no message handed to the stub carries 22.0.
// - online first (Then): the first message is the availability topic, online.
// - the discovery document second (Then): a topic ending /temp/config.
// - then 23.0 (Then): the third is temp's state topic with 23.0, and it is
//   the only temp state sent after switch-on.
// - each read as it left: no step handed over more than one message.
// Cheapest wrong change: keep the old queue at switch-on. 22.0 or a stale
// message is then sent before online.
void test_switch_on_sends_online_discovery_then_the_latest_value() {
    Device d;
    d.ticks(15);
    TEST_ASSERT_TRUE_MESSAGE(d.mqtt->isConnected(), "the device never connected to the stub broker");

    d.ha->publishState("temp", "20.0");
    d.wire.start(*d.mqtt);
    d.ticks(5);
    TEST_ASSERT_TRUE_MESSAGE(!d.wire.payloads.empty() && d.wire.payloads.back() == "20.0",
                             "temp never reached 20.0 on the broker");

    TEST_ASSERT_TRUE(succeeded(d.postEnabled("false")));
    d.ticks(3);

    d.ha->publishState("temp", "22.0");
    d.ha->publishState("temp", "23.0");
    d.ticks(2);

    d.wire.start(*d.mqtt);
    TEST_ASSERT_TRUE(succeeded(d.postEnabled("true")));
    d.ticks(15);

    for (size_t i = 0; i < d.wire.payloads.size(); ++i) {
        TEST_ASSERT_FALSE_MESSAGE(d.wire.payloads[i] == "22.0", "22.0 reached the broker at switch-on");
    }
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, d.wire.bursts, "two messages left in one step: the order is unread");
    TEST_ASSERT_TRUE_MESSAGE(d.wire.topics.size() >= 3, "fewer than 3 messages reached the broker at switch-on");
    TEST_ASSERT_EQUAL_STRING(d.ha->getConfig().availabilityTopic, d.wire.topics[0].c_str());
    TEST_ASSERT_EQUAL_STRING("online", d.wire.payloads[0].c_str());
    TEST_ASSERT_TRUE_MESSAGE(endsWith(d.wire.topics[1], "/temp/config"),
                             "the second message is not temp's discovery document");
    TEST_ASSERT_TRUE_MESSAGE(endsWith(d.wire.topics[2], "/temp/state"),
                             "the third message is not temp's state");
    TEST_ASSERT_EQUAL_STRING("23.0", d.wire.payloads[2].c_str());
    int states = 0;
    for (size_t i = 0; i < d.wire.topics.size(); ++i) {
        if (endsWith(d.wire.topics[i], "/temp/state")) states++;
    }
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, states, "temp's state was sent more than once at switch-on");
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_switch_on_sends_online_discovery_then_the_latest_value);
    return UNITY_END();
}

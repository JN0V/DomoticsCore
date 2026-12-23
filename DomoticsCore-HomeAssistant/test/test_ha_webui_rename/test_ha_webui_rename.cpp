/**
 * @file test_ha_webui_rename.cpp
 * @brief Renaming the node, or moving the discovery prefix, in the web page
 *        withdraws the entities published under the old name.
 *
 * The device is a component in a Core, given an MQTT connection through
 * mqtt/connected, with one sensor "temp" whose discovery has gone out. Every
 * MQTTPublishEvent the component emits after that is recorded, around one
 * call of the settings page's handler, as the MQTT component would receive it.
 */

#include "../ha_test_support.h"
#include <DomoticsCore/HomeAssistantWebUI.h>
#include <map>
#include <string>
#include <vector>

using DomoticsCore::Components::WebUI::HomeAssistantWebUI;

// One publish as the MQTT component would receive it. Kept in a static, so a
// failed assertion's longjmp never leaves the recorder pointing at a stack.
struct Published {
    std::string topic;
    std::string payload;
    bool retain;
};
static std::vector<Published> g_published;

static void drain(Core& core) {
    for (int i = 0; i < 10; i++) core.loop();
}

// Given: a connected device with node "old_node" and a sensor "temp", its
// first discovery pass done, and from then on every publish recorded.
static HomeAssistantComponent* connectedDevice(Core& core) {
    HAConfig config;
    HA::setField(config.nodeId, "old_node", sizeof(config.nodeId));
    auto ha = std::make_unique<HomeAssistantComponent>(config);
    HomeAssistantComponent* haPtr = ha.get();
    ha->addSensor("temp", "Temperature", "C");
    core.addComponent(std::move(ha));
    core.begin();
    simulateMqttConnect(core);
    drain(core);

    g_published.clear();
    core.on<MQTTPublishEvent>(DomoticsCore::MQTTEvents::EVENT_PUBLISH,
        [](const MQTTPublishEvent& ev) {
            g_published.push_back(Published{ev.topic, ev.payload, ev.retain});
        });
    return haPtr;
}

// When: one field set in the web page, as the dispatcher hands it over.
static String setInPage(HomeAssistantWebUI& ui, const char* field, const char* value) {
    std::map<String, String> params;
    params[String("field")] = String(field);
    params[String("value")] = String(value);
    return ui.handleWebUIRequest(String("ha_settings"), String("/api/ui/action"),
                                 String("POST"), params);
}

static int emptyRetainedTo(const char* topic) {
    int n = 0;
    for (const auto& p : g_published) {
        if (p.topic == topic && p.payload.empty() && p.retain) n++;
    }
    return n;
}

static int documentsTo(const char* topic) {
    int n = 0;
    for (const auto& p : g_published) {
        if (p.topic == topic && !p.payload.empty()) n++;
    }
    return n;
}

static std::string publishedList() {
    std::string out = "published:";
    for (const auto& p : g_published) {
        out += " [" + p.topic + (p.payload.empty() ? " <empty>" : " <doc>") +
               (p.retain ? " retained]" : " not retained]");
    }
    return out;
}

// Scenario: a new node name removes the old entities
// Given a connected device with the node "old_node" and a sensor "temp",
// When the node is set to "new_node" in the web page,
// Then an empty retained message is sent to the old discovery topic of "temp",
// And the discovery document of "temp" is sent under "new_node".
//
// Clauses and what fails when one is wrong:
// - connected, node "old_node", sensor "temp": the setup above, its discovery
//   pass drained before recording starts;
// - the message goes to the OLD topic, homeassistant/sensor/old_node/temp/config:
//   emptyRetainedTo compares the whole topic;
// - it is empty: the payload must be empty (a document there is not a removal);
// - it is retained: the retain flag is checked (an unretained empty message
//   leaves the retained document on the broker);
// - the document goes out under new_node: a non-empty publish to
//   homeassistant/sensor/new_node/temp/config, after the loops that send it.
// Cheapest wrong change: publishing the removal to the new topic, or without
// retain; each fails the first assertion.
void test_a_new_node_name_removes_the_old_entities(void) {
    Core core;
    HomeAssistantComponent* ha = connectedDevice(core);
    HomeAssistantWebUI ui(ha);

    String response = setInPage(ui, "node_id", "new_node");
    drain(core);

    TEST_ASSERT_TRUE_MESSAGE(emptyRetainedTo("homeassistant/sensor/old_node/temp/config") >= 1,
                             publishedList().c_str());
    TEST_ASSERT_TRUE_MESSAGE(documentsTo("homeassistant/sensor/new_node/temp/config") >= 1,
                             publishedList().c_str());
    TEST_ASSERT_TRUE_MESSAGE(strstr(response.c_str(), "\"success\":true") != nullptr,
                             response.c_str());

    core.shutdown();
}

// Scenario: a new discovery prefix removes the old entities
// Given the same device (node "old_node", sensor "temp", connected),
// When the discovery prefix is changed in the web page (to "hass"),
// Then an empty retained message is sent to the old discovery topic of "temp".
//
// Clauses and what fails when one is wrong:
// - the OLD topic, under the old prefix homeassistant/: the whole topic compared;
// - empty and retained: both checked by emptyRetainedTo.
// Cheapest wrong change: removing on a node change only; this test fails.
void test_a_new_discovery_prefix_removes_the_old_entities(void) {
    Core core;
    HomeAssistantComponent* ha = connectedDevice(core);
    HomeAssistantWebUI ui(ha);

    String response = setInPage(ui, "discovery_prefix", "hass");
    drain(core);

    TEST_ASSERT_TRUE_MESSAGE(emptyRetainedTo("homeassistant/sensor/old_node/temp/config") >= 1,
                             publishedList().c_str());
    TEST_ASSERT_TRUE_MESSAGE(strstr(response.c_str(), "\"success\":true") != nullptr,
                             response.c_str());

    core.shutdown();
}

// Scenario: an unchanged value sends nothing
// Given the same device (node "old_node", sensor "temp", connected),
// When the node is set to "old_node" again,
// Then nothing is sent.
//
// Clauses and what fails when one is wrong:
// - nothing: no publish event at all after the call and its loops, so a
//   removal or a republish sent for an unchanged value fails it.
// The base already sends nothing here: a guard that the removal added for a
// real change is not sent for an unchanged one.
void test_an_unchanged_node_name_sends_nothing(void) {
    Core core;
    HomeAssistantComponent* ha = connectedDevice(core);
    HomeAssistantWebUI ui(ha);

    setInPage(ui, "node_id", "old_node");
    drain(core);

    TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_published.size(), publishedList().c_str());

    core.shutdown();
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_a_new_node_name_removes_the_old_entities);
    RUN_TEST(test_a_new_discovery_prefix_removes_the_old_entities);
    RUN_TEST(test_an_unchanged_node_name_sends_nothing);
    return UNITY_END();
}

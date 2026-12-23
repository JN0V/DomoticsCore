/**
 * @file test_ha_webui_rename_order.cpp
 * @brief What the rename acceptance tests (test_ha_webui_rename) leave open
 *        (#391): the removal leaves before the new document, under the new
 *        prefix the document is sent too, and a field no topic is built from
 *        removes nothing.
 */

#include "../ha_test_support.h"
#include <DomoticsCore/HomeAssistantWebUI.h>
#include <map>
#include <string>
#include <vector>

using DomoticsCore::Components::WebUI::HomeAssistantWebUI;

struct Published {
    std::string topic;
    std::string payload;
    bool retain;
};
static std::vector<Published> g_published;

static void drain(Core& core) {
    for (int i = 0; i < 10; i++) core.loop();
}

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

static String setInPage(HomeAssistantWebUI& ui, const char* field, const char* value) {
    std::map<String, String> params;
    params[String("field")] = String(field);
    params[String("value")] = String(value);
    return ui.handleWebUIRequest(String("ha_settings"), String("/api/ui/action"),
                                 String("POST"), params);
}

static int indexOf(const char* topic, bool empty) {
    for (size_t i = 0; i < g_published.size(); i++) {
        if (g_published[i].topic == topic && g_published[i].payload.empty() == empty) return (int)i;
    }
    return -1;
}

static std::string publishedList() {
    std::string out = "published:";
    for (const auto& p : g_published) {
        out += " [" + p.topic + (p.payload.empty() ? " <empty>" : " <doc>") +
               (p.retain ? " retained]" : " not retained]");
    }
    return out;
}

// The removal goes out before the new document: Home Assistant drops the old
// entity, then discovers the new one.
void test_the_removal_leaves_before_the_new_document(void) {
    Core core;
    HomeAssistantComponent* ha = connectedDevice(core);
    HomeAssistantWebUI ui(ha);

    setInPage(ui, "node_id", "new_node");
    drain(core);

    int removal = indexOf("homeassistant/sensor/old_node/temp/config", true);
    int document = indexOf("homeassistant/sensor/new_node/temp/config", false);
    TEST_ASSERT_TRUE_MESSAGE(removal >= 0, publishedList().c_str());
    TEST_ASSERT_TRUE_MESSAGE(document > removal, publishedList().c_str());
    // Nothing empty is sent to the new topic.
    TEST_ASSERT_EQUAL_INT_MESSAGE(-1, indexOf("homeassistant/sensor/new_node/temp/config", true),
                                  publishedList().c_str());

    core.shutdown();
}

// A new prefix: the old topic cleared, retained, and the document under the new prefix.
void test_a_new_prefix_announces_under_the_new_prefix(void) {
    Core core;
    HomeAssistantComponent* ha = connectedDevice(core);
    HomeAssistantWebUI ui(ha);

    setInPage(ui, "discovery_prefix", "hass");
    drain(core);

    int removal = indexOf("homeassistant/sensor/old_node/temp/config", true);
    TEST_ASSERT_TRUE_MESSAGE(removal >= 0, publishedList().c_str());
    TEST_ASSERT_TRUE_MESSAGE(g_published[removal].retain, publishedList().c_str());
    TEST_ASSERT_TRUE_MESSAGE(indexOf("hass/sensor/old_node/temp/config", false) > removal,
                             publishedList().c_str());

    core.shutdown();
}

// A device name is in no topic: its change republishes, and removes nothing.
void test_a_new_device_name_removes_nothing(void) {
    Core core;
    HomeAssistantComponent* ha = connectedDevice(core);
    HomeAssistantWebUI ui(ha);

    setInPage(ui, "device_name", "Kitchen");
    drain(core);

    for (const auto& p : g_published) {
        TEST_ASSERT_FALSE_MESSAGE(p.payload.empty() && p.topic.find("/config") != std::string::npos,
                                  publishedList().c_str());
    }
    TEST_ASSERT_TRUE_MESSAGE(indexOf("homeassistant/sensor/old_node/temp/config", false) >= 0,
                             publishedList().c_str());

    core.shutdown();
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_the_removal_leaves_before_the_new_document);
    RUN_TEST(test_a_new_prefix_announces_under_the_new_prefix);
    RUN_TEST(test_a_new_device_name_removes_nothing);
    return UNITY_END();
}

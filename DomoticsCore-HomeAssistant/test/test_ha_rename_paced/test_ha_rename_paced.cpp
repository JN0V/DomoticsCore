/**
 * @file test_ha_rename_paced.cpp
 * @brief What the rename's paced removals (#422) leave beside its acceptance
 *        tests: a rename back to a name still being cleared clears none of
 *        its documents, and removals made offline leave after the reconnection,
 *        before the new documents.
 *
 * The device is a component in a Core, given an MQTT connection through
 * mqtt/connected, with three sensors whose discovery has gone out. Every
 * MQTTPublishEvent the component emits after that is recorded.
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
};
static std::vector<Published> g_published;

static void drain(Core& core, int turns = 30) {
    for (int i = 0; i < turns; i++) core.loop();
}

static HomeAssistantComponent* connectedDevice(Core& core) {
    HAConfig config;
    HA::setField(config.nodeId, "old_node", sizeof(config.nodeId));
    auto ha = std::make_unique<HomeAssistantComponent>(config);
    HomeAssistantComponent* haPtr = ha.get();
    for (int i = 0; i < 3; i++) ha->addSensor(String("s") + i, String("Sensor ") + i);
    core.addComponent(std::move(ha));
    core.begin();
    simulateMqttConnect(core);
    drain(core);

    g_published.clear();
    core.on<MQTTPublishEvent>(DomoticsCore::MQTTEvents::EVENT_PUBLISH,
        [](const MQTTPublishEvent& ev) {
            g_published.push_back(Published{ev.topic, ev.payload});
        });
    return haPtr;
}

static void setNodeId(HomeAssistantWebUI& ui, const char* value) {
    std::map<String, String> params;
    params[String("field")] = String("node_id");
    params[String("value")] = String(value);
    String answer = ui.handleWebUIRequest(String("ha_settings"), String("/api/ui/action"),
                                          String("POST"), params);
    TEST_ASSERT_EQUAL_STRING("{\"success\":true}", answer.c_str());
}

static std::string topicOf(const char* node, int i) {
    return std::string("homeassistant/sensor/") + node + "/s" + std::to_string(i) + "/config";
}

static int indexOf(const std::string& topic, bool empty) {
    for (size_t i = 0; i < g_published.size(); i++) {
        if (g_published[i].topic == topic && g_published[i].payload.empty() == empty) return (int)i;
    }
    return -1;
}

static std::string publishedList() {
    std::string out = "published:";
    for (const auto& p : g_published) out += " [" + p.topic + (p.payload.empty() ? " <empty>]" : " <doc>]");
    return out;
}

// Renamed, then back before any removal left: the old name is the live one
// again, so nothing is cleared under it, and its documents are sent; what the
// intermediate name may have received is cleared.
void test_a_rename_back_clears_nothing_under_the_name_kept(void) {
    Core core;
    HomeAssistantComponent* ha = connectedDevice(core);
    HomeAssistantWebUI ui(ha);

    setNodeId(ui, "mid_node");
    setNodeId(ui, "old_node");
    drain(core);

    for (int i = 0; i < 3; i++) {
        TEST_ASSERT_EQUAL_INT_MESSAGE(-1, indexOf(topicOf("old_node", i), true), publishedList().c_str());
        TEST_ASSERT_TRUE_MESSAGE(indexOf(topicOf("old_node", i), false) >= 0, publishedList().c_str());
        TEST_ASSERT_TRUE_MESSAGE(indexOf(topicOf("mid_node", i), true) >= 0, publishedList().c_str());
    }
    TEST_ASSERT_FALSE(ha->isRetirePending());
    core.shutdown();
}

// Renamed while the broker is away: nothing leaves until it is back, then
// every removal leaves before the first new document.
void test_removals_made_offline_leave_after_the_reconnection_first(void) {
    Core core;
    HomeAssistantComponent* ha = connectedDevice(core);
    HomeAssistantWebUI ui(ha);

    core.emit<bool>(DomoticsCore::MQTTEvents::EVENT_DISCONNECTED, true);
    drain(core);
    g_published.clear();
    setNodeId(ui, "new_node");
    drain(core);
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, (int)g_published.size(), publishedList().c_str());
    TEST_ASSERT_TRUE(ha->isRetirePending());

    simulateMqttConnect(core);
    drain(core);

    int firstDocument = -1;
    for (int i = 0; i < 3; i++) {
        int doc = indexOf(topicOf("new_node", i), false);
        TEST_ASSERT_TRUE_MESSAGE(doc >= 0, publishedList().c_str());
        if (firstDocument < 0 || doc < firstDocument) firstDocument = doc;
    }
    for (int i = 0; i < 3; i++) {
        int removal = indexOf(topicOf("old_node", i), true);
        TEST_ASSERT_TRUE_MESSAGE(removal >= 0, publishedList().c_str());
        TEST_ASSERT_TRUE_MESSAGE(removal < firstDocument, publishedList().c_str());
    }
    TEST_ASSERT_FALSE(ha->isRetirePending());
    core.shutdown();
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_a_rename_back_clears_nothing_under_the_name_kept);
    RUN_TEST(test_removals_made_offline_leave_after_the_reconnection_first);
    return UNITY_END();
}

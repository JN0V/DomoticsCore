/**
 * @file test_ha_rename_many.cpp
 * @brief Renaming a device with many entities: every entity reaches Home
 *        Assistant under the new node id, none is left under the old one, and
 *        many first attributes in one turn are all announced.
 *
 * The real MQTT component is driven against its stub client, with the queues
 * the native build gives: the EventBus holds 32 reference events, as on an
 * ESP8266, and the MQTT publish queue has the ESP8266's 8192 bytes
 * (MQTT_Stub.h). The clock is the stub's, moved 10 ms per loop turn, so the
 * message limit (publishRateLimit, messages per second) bites as on a device
 * whose loop runs fast.
 *
 * What reaches the broker is read where the client is handed it: every
 * successful write of the MQTT component is followed by its "Published
 * successfully" line, and the probe then reads the topic, payload and retain
 * flag the stub client was just given. The broker below keeps what a real one
 * retains: the last retained payload of each topic, an empty one clearing it.
 * That is what Home Assistant reads when it looks at the discovery topics.
 */

#include <unity.h>
#include <map>
#include <string>
#include <vector>
#include <DomoticsCore/Core.h>
#include <DomoticsCore/HomeAssistant.h>
#include <DomoticsCore/HomeAssistantWebUI.h>
#include <DomoticsCore/ArduinoJsonString.h>
#include <DomoticsCore/MQTT.h>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;
using namespace DomoticsCore::Components::HomeAssistant;
using DomoticsCore::Components::WebUI::HomeAssistantWebUI;

// ---------------------------------------------------------------------------
// The broker, as the stub client is handed each message. Static storage: a
// failed assertion longjmps out of the test, and tearDown() removes the probe.
// ---------------------------------------------------------------------------

struct BrokerMessage {
    std::string topic;
    std::string payload;
    bool retain;
};
static std::vector<BrokerMessage> g_received;              // every message, in order
static std::map<std::string, std::string> g_retained;      // what the broker keeps
static MQTTComponent* g_mqtt = nullptr;
static bool g_probeActive = false;
static LoggerCallbacks::CallbackId g_probeId = 0;

static void stopBrokerProbe() {
    if (g_probeActive) LoggerCallbacks::removeCallback(g_probeId);
    g_probeActive = false;
    g_mqtt = nullptr;
}

static void startBrokerProbe(MQTTComponent* mqtt) {
    stopBrokerProbe();
    g_received.clear();
    g_retained.clear();
    g_mqtt = mqtt;
    g_probeId = LoggerCallbacks::addCallback(
        [](LogLevel, const char* tag, const char* message) {
            if (strcmp(tag, LOG_MQTT) != 0) return;
            if (!strstr(message, "Published successfully")) return;
            if (!g_mqtt) return;
            auto* client = g_mqtt->getClientForTest();
            if (!client) return;
            g_received.push_back(BrokerMessage{client->lastTopic, client->lastPayload,
                                               client->lastRetained});
            if (!client->lastRetained) return;
            if (client->lastPayload.empty()) g_retained.erase(client->lastTopic);
            else g_retained[client->lastTopic] = client->lastPayload;
        });
    g_probeActive = true;
}

void setUp() {}

void tearDown() {
    stopBrokerProbe();
    HAL::WiFiImpl::setConnectedForTest(false);
    HAL::Platform::resetMillisForTest();
}

// ---------------------------------------------------------------------------
// A connected device: MQTT on the stub broker, and HomeAssistant with
// `sensors` sensors s0..s(n-1) under `nodeId`, every one announced.
// ---------------------------------------------------------------------------

static std::string configTopic(const char* node, int i) {
    return std::string("homeassistant/sensor/") + node + "/s" + std::to_string(i) + "/config";
}

// The document the broker keeps for sensor i under `node`, announcing it
// there: non-empty and carrying that node's unique id for it.
static bool announcedUnder(const char* node, int i) {
    auto it = g_retained.find(configTopic(node, i));
    if (it == g_retained.end() || it->second.empty()) return false;
    const std::string uniq = std::string("\"uniq_id\":\"") + node + "_s" + std::to_string(i) + "\"";
    return it->second.find(uniq) != std::string::npos;
}

static int countAnnouncedUnder(const char* node, int sensors) {
    int n = 0;
    for (int i = 0; i < sensors; i++) if (announcedUnder(node, i)) n++;
    return n;
}

struct ConnectedDevice {
    Core core;
    MQTTComponent* mqtt = nullptr;
    HomeAssistantComponent* ha = nullptr;

    // The clock must be the stub's before anything holding a timer is built.
    static void installClock() { HAL::Platform::setMillisForTest(1000000); }

    ConnectedDevice(const char* nodeId, int sensors, uint8_t messageLimit) {
        HAL::WiFiImpl::setConnectedForTest(true);
        MQTTConfig mcfg;
        mcfg.clientId = "rename-many";
        mcfg.broker = "192.0.2.1";
        mcfg.autoReconnect = false;           // connected once, by hand, below
        mcfg.publishRateLimit = messageLimit;
        core.addComponent(std::make_unique<MQTTComponent>(mcfg));

        HAConfig hcfg;
        HA::setField(hcfg.nodeId, nodeId, sizeof(hcfg.nodeId));
        auto owned = std::make_unique<HomeAssistantComponent>(hcfg);
        for (int i = 0; i < sensors; i++) owned->addSensor(String("s") + i, String("Sensor ") + i);
        core.addComponent(std::move(owned));
        core.begin();

        mqtt = core.getComponent<MQTTComponent>("MQTT");
        ha = core.getComponent<HomeAssistantComponent>("HomeAssistant");
        TEST_ASSERT_NOT_NULL_MESSAGE(mqtt, "setup: no MQTT component");
        TEST_ASSERT_NOT_NULL_MESSAGE(ha, "setup: no HomeAssistant component");
        startBrokerProbe(mqtt);
        TEST_ASSERT_TRUE_MESSAGE(mqtt->connect(), "setup: the device never connected");
        run(3000);
        TEST_ASSERT_EQUAL_INT_MESSAGE(sensors, countAnnouncedUnder(nodeId, sensors),
                                      "setup: the device was not announced whole before the change");
    }

    ~ConnectedDevice() { core.shutdown(); }

    // Loop turns, 10 ms of the device's clock each.
    void run(int turns) {
        for (int i = 0; i < turns; i++) {
            HAL::Platform::advanceMillisForTest(10);
            core.loop();
        }
    }
};

static String setNodeId(HomeAssistantWebUI& ui, const char* value) {
    std::map<String, String> params;
    params[String("field")] = String("node_id");
    params[String("value")] = String(value);
    return ui.handleWebUIRequest(String("ha_settings"), String("/api/ui/action"),
                                 String("POST"), params);
}

// ---------------------------------------------------------------------------
// Scenario: every entity is announced after a rename
// Given a connected device with 30 sensors, the ESP8266's queue and the
//   default message limit
// When its node id is changed
// Then the 30 sensors are announced under the new node id
//
// Clauses and what holds them:
// - connected, 30 sensors, all announced first: the fixture connects the real
//   MQTT component and asserts the 30 documents are kept under old_node;
// - the ESP8266's queue: the native EventBus budget (32 reference events) and
//   the 8192-byte MQTT queue, both the defaults here;
// - the default message limit: MQTTConfig().publishRateLimit, unchanged;
// - the node id changed: through the settings page, which answers success;
// - all 30, under the new node id, each its own: per sensor, the broker keeps
//   a document on homeassistant/sensor/new_node/sN/config with uniq_id
//   new_node_sN; one lost sensor fails its own assertion.
// Cheapest wrong change: announcing only the first entities after a rename
// fails on the first missing sN; a removal of the new topics fails the same.
// ---------------------------------------------------------------------------
void test_every_entity_is_announced_after_a_rename(void) {
    ConnectedDevice::installClock();
    ConnectedDevice d("old_node", 30, MQTTConfig().publishRateLimit);
    HomeAssistantWebUI ui(d.ha);

    TEST_ASSERT_EQUAL_STRING("{\"success\":true}", setNodeId(ui, "new_node").c_str());
    d.run(5000);

    for (int i = 0; i < 30; i++) {
        TEST_ASSERT_TRUE_MESSAGE(announcedUnder("new_node", i),
            (std::string("sensor s") + std::to_string(i) +
             " is not announced under new_node after the rename").c_str());
    }
    TEST_ASSERT_EQUAL_INT(30, countAnnouncedUnder("new_node", 30));
}

// ---------------------------------------------------------------------------
// Scenario: no ghost is left after a rename
// Given a connected device with 40 sensors, the ESP8266's queue and no
//   message limit
// When its node id is changed
// Then the 40 old sensors are cleared under the old node id
// And nothing is cleared under the new one
//
// Clauses and what holds them:
// - 40 sensors announced under old_node first: the fixture's assertion, so a
//   topic missing afterwards was cleared, not never set;
// - no message limit: publishRateLimit 0, so only the queues decide;
// - cleared under the old node id, each of the 40: per sensor, the broker
//   keeps nothing on homeassistant/sensor/old_node/sN/config;
// - nothing cleared under the new one: no empty payload reached any
//   new_node config topic after the change.
// Cheapest wrong change: clearing only the sensors that fit the queue fails on
// the first ghost; clearing under the new node id fails the last assertion.
// ---------------------------------------------------------------------------
void test_no_ghost_is_left_after_a_rename(void) {
    ConnectedDevice::installClock();
    ConnectedDevice d("old_node", 40, 0);
    HomeAssistantWebUI ui(d.ha);
    const size_t mark = g_received.size();

    TEST_ASSERT_EQUAL_STRING("{\"success\":true}", setNodeId(ui, "new_node").c_str());
    d.run(5000);

    for (int i = 0; i < 40; i++) {
        TEST_ASSERT_TRUE_MESSAGE(g_retained.find(configTopic("old_node", i)) == g_retained.end(),
            (std::string("sensor s") + std::to_string(i) +
             " is still kept under old_node: a ghost in Home Assistant").c_str());
    }
    int clearedUnderNew = 0;
    for (size_t m = mark; m < g_received.size(); m++) {
        if (!g_received[m].payload.empty()) continue;
        if (g_received[m].topic.rfind("homeassistant/sensor/new_node/", 0) == 0) clearedUnderNew++;
    }
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, clearedUnderNew, "something was cleared under new_node");
}

// ---------------------------------------------------------------------------
// Scenario: twenty sensors report their first attributes together
// Given a connected device with 20 sensors, the ESP8266's queue and the
//   default message limit
// When all 20 publish their first attributes in the same loop turn
// Then the 20 announcements that reach the broker name the attributes,
//   with no reconnection
//
// Clauses and what holds them:
// - 20 sensors connected and announced, without attributes: the fixture;
// - default message limit, ESP8266's queue: as above;
// - first attributes, all 20 in one turn: 20 publishAttributes() calls with
//   no loop between them;
// - the announcements reach the broker, each naming its own attributes topic:
//   per sensor, the document the broker keeps holds
//   "json_attr_t":"~/attributes" under "~":"homeassistant/sensor/attr_node/sN"
//   (its state and attributes topics written from the base topic, #531);
// - with no reconnection: the MQTT session was opened once and never lost.
// Cheapest wrong change: announcing only the first ones fails on the first
// sN; reopening the session to flush its queue fails the connection count.
// ---------------------------------------------------------------------------
void test_twenty_sensors_report_their_first_attributes_together(void) {
    ConnectedDevice::installClock();
    ConnectedDevice d("attr_node", 20, MQTTConfig().publishRateLimit);
    const uint32_t connectsBefore = d.mqtt->getStatistics().connectCount;

    for (int i = 0; i < 20; i++) {
        JsonDocument attrs;
        attrs["calibrated"] = true;
        d.ha->publishAttributes(String("s") + i, attrs);
    }
    d.run(5000);

    for (int i = 0; i < 20; i++) {
        const std::string topic = configTopic("attr_node", i);
        auto it = g_retained.find(topic);
        const std::string doc = it == g_retained.end() ? std::string() : it->second;
        const std::string base = std::string("\"~\":\"homeassistant/sensor/attr_node/s") +
                                 std::to_string(i) + "\"";
        TEST_ASSERT_TRUE_MESSAGE(doc.find("\"json_attr_t\":\"~/attributes\"") != std::string::npos
                                 && doc.find(base) != std::string::npos,
            (std::string("the document of s") + std::to_string(i) +
             " at the broker does not name its attributes: " + doc).c_str());
    }
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(connectsBefore, d.mqtt->getStatistics().connectCount,
                                     "the MQTT session was reopened");
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, d.mqtt->getStatistics().lossCount,
                                     "the MQTT link was lost");
    TEST_ASSERT_TRUE_MESSAGE(d.mqtt->isConnected(), "the device is no longer connected");
}

// ---------------------------------------------------------------------------
// Scenario: two renames in a row
// Given a connected device with 30 sensors, the ESP8266's queue and the
//   default message limit
// When its node id is changed twice before the first change is all sent
// Then the sensors are announced under the last node id only
// And none stays announced under the two earlier ones
//
// Clauses and what holds them:
// - 30 sensors announced under old_node: the fixture;
// - twice, before the first change is all sent: old_node -> mid_node, then
//   turns one by one (at most 3000) until at least one sensor is kept under
//   mid_node; the setup asserts it is between 1 and 29, so some mid_node
//   documents really reached the broker and the rest did not, before
//   mid_node -> new_node;
// - announced under the last node id: per sensor, the document kept under
//   new_node with uniq_id new_node_sN;
// - none under the two earlier ones: per sensor, nothing kept under old_node
//   nor under mid_node; since mid_node documents did reach the broker, they
//   must have been cleared.
// Cheapest wrong change: skipping the clear of mid_node while the first
// change is pending, or clearing only the entities not yet sent, leaves the
// mid_node documents already out retained and fails here; dropping the rest
// of the first change's removals leaves them under old_node.
// ---------------------------------------------------------------------------
void test_two_renames_in_a_row(void) {
    ConnectedDevice::installClock();
    ConnectedDevice d("old_node", 30, MQTTConfig().publishRateLimit);
    HomeAssistantWebUI ui(d.ha);

    TEST_ASSERT_EQUAL_STRING("{\"success\":true}", setNodeId(ui, "mid_node").c_str());
    for (int turn = 0; turn < 3000 && countAnnouncedUnder("mid_node", 30) < 1; turn++) {
        d.run(1);
    }
    const int midSent = countAnnouncedUnder("mid_node", 30);
    TEST_ASSERT_TRUE_MESSAGE(midSent >= 1,
                             "setup: no mid_node document reached the broker before the second change");
    TEST_ASSERT_TRUE_MESSAGE(midSent < 30,
                             "setup: the first change was all sent before the second");
    TEST_ASSERT_EQUAL_STRING("{\"success\":true}", setNodeId(ui, "new_node").c_str());
    d.run(6000);

    for (int i = 0; i < 30; i++) {
        const std::string s = std::string("sensor s") + std::to_string(i);
        TEST_ASSERT_TRUE_MESSAGE(announcedUnder("new_node", i),
            (s + " is not announced under the last node id").c_str());
        TEST_ASSERT_TRUE_MESSAGE(g_retained.find(configTopic("old_node", i)) == g_retained.end(),
            (s + " stays announced under old_node").c_str());
        TEST_ASSERT_TRUE_MESSAGE(g_retained.find(configTopic("mid_node", i)) == g_retained.end(),
            (s + " stays announced under mid_node").c_str());
    }
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_every_entity_is_announced_after_a_rename);
    RUN_TEST(test_no_ghost_is_left_after_a_rename);
    RUN_TEST(test_twenty_sensors_report_their_first_attributes_together);
    RUN_TEST(test_two_renames_in_a_row);
    return UNITY_END();
}

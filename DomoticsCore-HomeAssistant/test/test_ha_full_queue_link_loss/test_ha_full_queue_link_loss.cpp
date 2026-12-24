/**
 * @file test_ha_full_queue_link_loss.cpp
 * @brief Home Assistant over a link loss that fills MQTT's publish queue: the
 *        device comes back online, and its documents reach the broker.
 *
 * The real MQTT component and the HomeAssistant component in one Core,
 * against the stub client, with the queues the native build gives (the
 * ESP8266's 8192-byte MQTT queue) and the default limits: 100 messages
 * queued, 10 a second. The clock is the stub's, moved 10 ms per loop turn.
 *
 * What reaches the broker is read where the client is handed it: every
 * successful write of the MQTT component is followed by its "Published
 * successfully" line, and the probe then reads the topic and payload the stub
 * client was just given.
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
};
static std::vector<BrokerMessage> g_received;   // every message, in order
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
    g_mqtt = mqtt;
    g_probeId = LoggerCallbacks::addCallback(
        [](LogLevel, const char* tag, const char* message) {
            if (strcmp(tag, LOG_MQTT) != 0) return;
            if (!strstr(message, "Published successfully")) return;
            if (!g_mqtt) return;
            auto* client = g_mqtt->getClientForTest();
            if (!client) return;
            g_received.push_back(BrokerMessage{client->lastTopic, client->lastPayload});
        });
    g_probeActive = true;
}

void setUp() {}

void tearDown() {
    stopBrokerProbe();
    HAL::WiFiImpl::setConnectedForTest(false);
    HAL::Platform::resetMillisForTest();
}

static std::string configTopic(const char* node, int i) {
    return std::string("homeassistant/sensor/") + node + "/s" + std::to_string(i) + "/config";
}

static std::string stateTopic(const char* node, int i) {
    return std::string("homeassistant/sensor/") + node + "/s" + std::to_string(i) + "/state";
}

// The first message at or after `from` on `topic` with exactly `payload`; -1 if none.
static int indexOfExact(size_t from, const std::string& topic, const std::string& payload) {
    for (size_t m = from; m < g_received.size(); m++) {
        if (g_received[m].topic == topic && g_received[m].payload == payload) return (int)m;
    }
    return -1;
}

// The first discovery document of sensor i under `node` at or after `from`:
// on its config topic, carrying that node's unique id for it; -1 if none.
static int indexOfDocument(size_t from, const char* node, int i) {
    const std::string topic = configTopic(node, i);
    const std::string uniq = std::string("\"uniq_id\":\"") + node + "_s" + std::to_string(i) + "\"";
    for (size_t m = from; m < g_received.size(); m++) {
        if (g_received[m].topic == topic && g_received[m].payload.find(uniq) != std::string::npos) {
            return (int)m;
        }
    }
    return -1;
}

// ---------------------------------------------------------------------------
// A device: MQTT on the stub broker, and HomeAssistant with `sensors` sensors
// s0..s(n-1) under `nodeId`, connected and run `turnsAfterConnect` turns.
// ---------------------------------------------------------------------------

struct Device {
    Core core;
    MQTTComponent* mqtt = nullptr;
    HomeAssistantComponent* ha = nullptr;

    // The clock must be the stub's before anything holding a timer is built.
    static void installClock() { HAL::Platform::setMillisForTest(1000000); }

    Device(const char* nodeId, int sensors, int turnsAfterConnect) {
        HAL::WiFiImpl::setConnectedForTest(true);
        MQTTConfig mcfg;
        mcfg.clientId = "full-queue";
        mcfg.broker = "192.0.2.1";
        mcfg.autoReconnect = false;   // the link comes and goes by hand, below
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
        run(turnsAfterConnect);
    }

    ~Device() { core.shutdown(); }

    // Loop turns, 10 ms of the device's clock each.
    void run(int turns) {
        for (int i = 0; i < turns; i++) {
            HAL::Platform::advanceMillisForTest(10);
            core.loop();
        }
    }

    // The broker drops the link: the client goes down under the component.
    void loseLink() {
        auto* client = mqtt->getClientForTest();
        TEST_ASSERT_NOT_NULL_MESSAGE(client, "setup: no client to drop");
        client->disconnect();
        run(5);
        TEST_ASSERT_FALSE_MESSAGE(mqtt->isConnected(), "setup: the link is still up");
        TEST_ASSERT_FALSE_MESSAGE(ha->isReady(), "setup: Home Assistant did not hear of the loss");
    }

    // The firmware's own messages, straight to MQTT, all in one turn.
    void firmwarePublishes(int count) {
        for (int i = 0; i < count; i++) {
            const std::string topic = "app/telemetry/" + std::to_string(i);
            const std::string payload = "{\"n\":" + std::to_string(i) + "}";
            mqtt->publish(String(topic.c_str()), String(payload.c_str()));
        }
    }

    // The link returns; the index of the first message received after it.
    size_t returnLink() {
        const size_t mark = g_received.size();
        TEST_ASSERT_TRUE_MESSAGE(mqtt->connect(), "the device never reconnected");
        return mark;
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
// Scenario: Back online in Home Assistant
// Given a device with 5 sensors whose link is lost, and a state published for
//   each sensor during the loss
// When the firmware publishes 150 messages and the link returns
// Then online, the 5 discovery documents and the 5 states reach the broker
//
// Clauses and what holds them:
// - 5 sensors, connected and announced, then the link lost: the fixture runs
//   30 s after the connection, then the client drops; HomeAssistant is no
//   longer ready;
// - a state for each sensor during the loss: publishState(sN, "vN");
// - 150 firmware messages during the loss: straight to MQTT, more than its
//   100-message queue holds;
// - the link returns: connect(), then 60 s of loop turns;
// - online: after the return, "online" on the availability topic;
// - the 5 documents: after the return, each sensor's document on its config
//   topic with its own unique id;
// - the 5 states: after the return, "vN" on each sensor's state topic.
// Cheapest wrong change: none short of letting the firmware's oldest messages
// give way; refusing the newest (today) loses online at the return.
// ---------------------------------------------------------------------------
void test_back_online_in_home_assistant(void) {
    Device::installClock();
    Device d("back_node", 5, 3000);
    d.loseLink();
    for (int i = 0; i < 5; i++) d.ha->publishState(String("s") + i, String("v") + i);
    d.firmwarePublishes(150);

    const size_t mark = d.returnLink();
    d.run(6000);

    const std::string avail = d.ha->getConfig().availabilityTopic;
    TEST_ASSERT_TRUE_MESSAGE(indexOfExact(mark, avail, "online") >= 0,
        "online never reached the broker after the return");
    for (int i = 0; i < 5; i++) {
        const std::string s = std::string("sensor s") + std::to_string(i);
        TEST_ASSERT_TRUE_MESSAGE(indexOfDocument(mark, "back_node", i) >= 0,
            (s + ": no discovery document reached the broker after the return").c_str());
        TEST_ASSERT_TRUE_MESSAGE(indexOfExact(mark, stateTopic("back_node", i), "v" + std::to_string(i)) >= 0,
            (s + ": the state published during the loss never reached the broker").c_str());
    }
}

// ---------------------------------------------------------------------------
// Scenario: Documents waiting at the loss
// Given a device with 20 sensors whose link is lost 0.5 seconds after the
//   connection
// When the firmware publishes 150 messages and the link returns
// Then online and the 20 documents reach the broker after the return
//
// Clauses and what holds them:
// - 20 sensors, the link lost 0.5 s after the connection: 50 turns of 10 ms,
//   then the client drops; documents still waiting (asserted: fewer than 20
//   reached the broker before the loss);
// - 150 firmware messages during the loss, then the return: as above;
// - online after the return: "online" on the availability topic;
// - the 20 documents after the return: each sensor's document with its own
//   unique id, one failing assertion per missing sensor.
// Cheapest wrong change: refusing the newest (today) loses online.
// ---------------------------------------------------------------------------
void test_documents_waiting_at_the_loss(void) {
    Device::installClock();
    Device d("wait_node", 20, 50);
    int before = 0;
    for (int i = 0; i < 20; i++) if (indexOfDocument(0, "wait_node", i) >= 0) before++;
    TEST_ASSERT_TRUE_MESSAGE(before < 20, "setup: every document reached the broker before the loss");
    d.loseLink();
    d.firmwarePublishes(150);

    const size_t mark = d.returnLink();
    d.run(6000);

    const std::string avail = d.ha->getConfig().availabilityTopic;
    TEST_ASSERT_TRUE_MESSAGE(indexOfExact(mark, avail, "online") >= 0,
        "online never reached the broker after the return");
    for (int i = 0; i < 20; i++) {
        TEST_ASSERT_TRUE_MESSAGE(indexOfDocument(mark, "wait_node", i) >= 0,
            (std::string("sensor s") + std::to_string(i) +
             ": no discovery document reached the broker after the return").c_str());
    }
}

// ---------------------------------------------------------------------------
// Scenario: Burst at the connection
// Given a device with 20 sensors, connected 0.3 seconds ago
// When the firmware publishes 150 messages at once
// Then online and the 20 documents reach the broker, as today
//
// Clauses and what holds them:
// - 20 sensors, connected 0.3 s ago: 30 turns of 10 ms after connect(), the
//   link never lost;
// - 150 at once: in one turn, straight to MQTT;
// - online and the 20 documents: from the connection on, "online" on the
//   availability topic and each sensor's document, after 60 s of turns.
// Cheapest wrong change: letting a message published with the link up give
// way to the firmware's newer ones loses documents here.
// ---------------------------------------------------------------------------
void test_burst_at_the_connection(void) {
    Device::installClock();
    Device d("burst_node", 20, 30);
    d.firmwarePublishes(150);
    d.run(6000);

    const std::string avail = d.ha->getConfig().availabilityTopic;
    TEST_ASSERT_TRUE_MESSAGE(indexOfExact(0, avail, "online") >= 0, "online never reached the broker");
    for (int i = 0; i < 20; i++) {
        TEST_ASSERT_TRUE_MESSAGE(indexOfDocument(0, "burst_node", i) >= 0,
            (std::string("sensor s") + std::to_string(i) +
             ": no discovery document reached the broker").c_str());
    }
}

// ---------------------------------------------------------------------------
// Scenario: Renamed during the loss
// Given a device with 5 sensors whose link is lost, and whose node id is then
//   changed in the page
// When the firmware publishes 150 messages and the link returns
// Then the 5 clearing messages under the old node id reach the broker, as
//   today, then online and the 5 documents under the new one
//
// Clauses and what holds them:
// - 5 sensors announced under old_node, the link lost: the fixture, then the
//   client drops;
// - the node id changed in the page: the settings page answers success for
//   node_id new_node;
// - 150 firmware messages, the return: as above;
// - the 5 clearing messages under the old node id: after the return, an
//   empty payload on each old_node config topic;
// - then the 5 documents under the new one: each new_node document, with
//   its new unique id, after the last of the clearings;
// - online under the new one: "online" on the availability topic the
//   component holds after the rename, after the return.
// Cheapest wrong change: refusing the newest (today) loses online and new
// documents; letting the clearings give way leaves the old entities.
// ---------------------------------------------------------------------------
void test_renamed_during_the_loss(void) {
    Device::installClock();
    Device d("old_node", 5, 3000);
    d.loseLink();
    HomeAssistantWebUI ui(d.ha);
    TEST_ASSERT_EQUAL_STRING("{\"success\":true}", setNodeId(ui, "new_node").c_str());
    d.firmwarePublishes(150);

    const size_t mark = d.returnLink();
    d.run(6000);

    int lastClearing = -1;
    for (int i = 0; i < 5; i++) {
        const int at = indexOfExact(mark, configTopic("old_node", i), "");
        TEST_ASSERT_TRUE_MESSAGE(at >= 0,
            (std::string("sensor s") + std::to_string(i) +
             " was never cleared under old_node after the return").c_str());
        if (at > lastClearing) lastClearing = at;
    }
    const std::string avail = d.ha->getConfig().availabilityTopic;
    TEST_ASSERT_TRUE_MESSAGE(indexOfExact(mark, avail, "online") >= 0,
        "online never reached the broker after the return");
    for (int i = 0; i < 5; i++) {
        TEST_ASSERT_TRUE_MESSAGE(indexOfDocument((size_t)(lastClearing + 1), "new_node", i) >= 0,
            (std::string("sensor s") + std::to_string(i) +
             " has no document under new_node after the clearings").c_str());
    }
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_back_online_in_home_assistant);
    RUN_TEST(test_documents_waiting_at_the_loss);
    RUN_TEST(test_burst_at_the_connection);
    RUN_TEST(test_renamed_during_the_loss);
    return UNITY_END();
}

/**
 * @file test_ha_offline.cpp
 * @brief MQTT switched off in the web page marks the device unavailable in
 * Home Assistant.
 *
 * A real System, built with WiFi, Storage, WebUI, MQTT and HomeAssistant, on
 * the WiFi and MQTT stubs and the stub clock. The page is reached through the
 * WebUI's own action route with its CSRF token, as the browser reaches it.
 *
 * What the broker keeps retained is read from the wire: the MQTT stub client
 * is turned in place into a recording one (same object, same state, only its
 * publish(), connect() and disconnect() also write down what they did), so
 * the test sees every message handed to the broker, in order, and each
 * disconnection among them. A message the component queues while off the
 * broker never reaches this list until a later session sends it.
 *
 * Each test's System lives on the heap and tearDown() destroys it, even
 * after a failed assertion leaves the test early: a System left alive would
 * keep its web server registered, and the next test's page would reach it.
 */

#include <unity.h>
#include <DomoticsCore/System.h>

#include <cstring>
#include <new>
#include <string>
#include <vector>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;
using HAComponent = DomoticsCore::Components::HomeAssistant::HomeAssistantComponent;
using HAEntityType = DomoticsCore::Components::HomeAssistant::HAEntity;
using StubClient = DomoticsCore::HAL::MQTT::MQTTClientImpl;

namespace {

/// One thing the broker saw: a publish, or the client's disconnection.
struct Sent {
    bool disconnect;
    std::string topic;
    std::string payload;
    bool retained;
};
std::vector<Sent> g_wire;
/// Every connect() the component asked of its client.
int g_connects = 0;

/// The stub client, also writing down what it hands to the broker.
class RecordingClient : public StubClient {
public:
    explicit RecordingClient(const StubClient& from) : StubClient(from) {}
    bool connect(const char* id, const char* user = nullptr, const char* pass = nullptr,
                 const char* willTopic = nullptr, uint8_t willQoS_ = 0, bool willRetain_ = false,
                 const char* willMessage_ = nullptr) override {
        ++g_connects;
        return StubClient::connect(id, user, pass, willTopic, willQoS_, willRetain_, willMessage_);
    }
    bool publish(const char* topic, const uint8_t* payload, unsigned int length,
                 bool retained = false) override {
        const bool ok = StubClient::publish(topic, payload, length, retained);
        if (ok) {
            g_wire.push_back({false, topic ? topic : "",
                              payload ? std::string(reinterpret_cast<const char*>(payload), length)
                                      : std::string(),
                              retained});
        }
        return ok;
    }
    void disconnect() override {
        if (connected()) g_wire.push_back({true, "", "", false});
        StubClient::disconnect();
    }
};
static_assert(sizeof(RecordingClient) == sizeof(StubClient),
              "the recording client must fit in the stub client's place");

/// Turns the component's own client object into a recording one, state kept.
void record(StubClient* client) {
    if (!client || dynamic_cast<RecordingClient*>(client)) return;
    StubClient kept(*client);
    client->~StubClient();
    new (client) RecordingClient(kept);
}

/// Index in g_wire of the last retained publish on this topic, -1 if none.
int lastRetained(const std::string& topic) {
    for (int i = static_cast<int>(g_wire.size()) - 1; i >= 0; --i) {
        if (!g_wire[i].disconnect && g_wire[i].retained && g_wire[i].topic == topic) return i;
    }
    return -1;
}

/// Index of the first disconnection at or after `from`, -1 if none.
int firstDisconnectFrom(size_t from) {
    for (size_t i = from; i < g_wire.size(); ++i) {
        if (g_wire[i].disconnect) return static_cast<int>(i);
    }
    return -1;
}

SystemConfig deviceConfig() {
    SystemConfig cfg;
    cfg.deviceName = "Panel";
    cfg.wifiSSID = "Net";
    cfg.wifiPassword = "pw";
    cfg.enableLED = false;
    cfg.enableConsole = false;
    cfg.enableStorage = true;
    cfg.storageNamespace = "haoffline";
    cfg.enableWebUI = true;
    cfg.enableSystemInfo = true;
    cfg.enableMQTT = true;
    cfg.mqttBroker = "broker.test";
    cfg.mqttPort = 1883;
    cfg.mqttClientId = "panel";
    cfg.enableHomeAssistant = true;
    cfg.loopWatchdogSeconds = 0;
    return cfg;
}

/// One device: begin() run, its MQTT client recording.
struct Device {
    System sys;

    Device() : sys(deviceConfig()) {}

    void start() {
        TEST_ASSERT_TRUE_MESSAGE(sys.begin(), "the System did not start");
        record(mqtt()->getClientForTest());
    }

    MQTTComponent* mqtt() {
        auto* m = sys.getCore().getComponent<MQTTComponent>("MQTT");
        TEST_ASSERT_NOT_NULL_MESSAGE(m, "the System has no MQTT component");
        return m;
    }
    HAComponent* ha() {
        auto* h = sys.getCore().getComponent<HAComponent>("HomeAssistant");
        TEST_ASSERT_NOT_NULL_MESSAGE(h, "the System has no HomeAssistant component");
        return h;
    }
    std::string availability() { return std::string(ha()->getConfig().availabilityTopic); }

    void tick() {
        HAL::Platform::advanceMillisForTest(1000);
        sys.loop();
        record(mqtt()->getClientForTest());
    }
    void ticks(int seconds) { for (int s = 0; s < seconds; ++s) tick(); }

    /// A field of the MQTT card posted as the page does: the CSRF token, then the action.
    String post(const char* field, const char* value) {
        RecordedRoute* tokenRoute = AsyncWebServer::findRouteAnywhere("/api/ui/token");
        TEST_ASSERT_NOT_NULL_MESSAGE(tokenRoute, "the page's token route is missing");
        AsyncWebServerRequest tokenReq;
        tokenRoute->handler(&tokenReq);
        JsonDocument tok;
        deserializeJson(tok, tokenReq.sentBody.c_str());
        const char* token = tok["token"] | "";

        RecordedRoute* action = AsyncWebServer::findRouteAnywhere("/api/ui/action");
        TEST_ASSERT_NOT_NULL_MESSAGE(action, "the page's action route is missing");
        AsyncWebServerRequest req;
        req.setUrl("/api/ui/action");
        req.setMethod(HTTP_POST);
        req.addHeader("X-DC-Token", String(token));
        req.addParam("contextId", "mqtt_settings");
        req.addParam("field", field);
        req.addParam("value", value);
        action->handler(&req);
        return req.sentBody;
    }
};

/// The device of the running test; tearDown() destroys it, failed or not.
Device* g_device = nullptr;

Device& boot() {
    g_device = new Device();
    g_device->start();
    return *g_device;
}

bool succeeded(const String& response) {
    return strstr(response.c_str(), "\"success\":true") != nullptr;
}

/// The shared Given: on the broker, Home Assistant told the device is online.
void onlineInHomeAssistant(Device& d) {
    d.ticks(10);
    TEST_ASSERT_TRUE_MESSAGE(d.mqtt()->isConnected(), "the fixture never reached the broker");
    const int online = lastRetained(d.availability());
    TEST_ASSERT_TRUE_MESSAGE(online >= 0, "the fixture never published its availability");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("online", g_wire[online].payload.c_str(),
                                     "the fixture is not online in Home Assistant");
}

/// The Then of both switch-off scenarios: since `mark`, `offline` was
/// published retained on the availability topic before the disconnection,
/// and it is the last retained message there.
void assertOfflineBeforeDisconnection(Device& d, size_t mark, const std::string& topic) {
    const int last = lastRetained(topic);
    TEST_ASSERT_TRUE_MESSAGE(last >= 0, "nothing retained on the availability topic");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("offline", g_wire[last].payload.c_str(),
                                     "the last retained availability is not offline after MQTT was switched off");
    TEST_ASSERT_TRUE_MESSAGE(static_cast<size_t>(last) >= mark,
                             "the offline was not sent by this switch-off");
    const int gone = firstDisconnectFrom(mark);
    TEST_ASSERT_TRUE_MESSAGE(gone >= 0, "switching MQTT off never disconnected the device");
    TEST_ASSERT_TRUE_MESSAGE(last < gone, "offline was not sent before the disconnection");
    TEST_ASSERT_FALSE_MESSAGE(d.mqtt()->isConnected(), "still on the broker after switching MQTT off");
}

}  // namespace

void setUp() {
    HAL::RAMOnlyStorage::forgetPersistedForTest();
    HAL::Platform::setMillisForTest(1000);
    HAL::WiFiImpl::setConnectedForTest(true);
    g_wire.clear();
    g_connects = 0;
}

void tearDown() {
    delete g_device;
    g_device = nullptr;
    HAL::RAMOnlyStorage::forgetPersistedForTest();
    HAL::WiFiImpl::resetWifiStateForTest();
    HAL::Platform::resetMillisForTest();
    g_wire.clear();
    g_connects = 0;
}

// Shown offline.
// Given a device connected to the broker with Home Assistant on,
// When MQTT is switched off in the page,
// Then the last retained message on its availability topic is `offline`,
// sent before the disconnection.
//
// Clauses:
// - connected, Home Assistant on (Given): a System with both; on the broker
//   and `online` retained on the availability topic asserted.
// - switched off in the page (When): "enabled" false posted through the
//   action route, its success asserted.
// - last retained on the availability topic (Then): the last retained
//   publish on the topic HomeAssistant names, read from the wire, 10 s on.
// - is `offline` (Then): its payload compared exactly.
// - sent by this switch-off (Then): after the post, not some earlier one.
// - before the disconnection (Then): its place on the wire comes before the
//   client's first disconnection after the post; one queued and sent at the
//   next switch-on never shows here.
// Cheapest wrong change: HomeAssistant publishing `offline` on the
// mqtt/disconnected event; it is queued after the disconnection and never
// reaches the wire, and this fails.
void test_switching_mqtt_off_sends_offline_before_disconnecting() {
    Device& d = boot();
    onlineInHomeAssistant(d);
    const std::string topic = d.availability();
    const size_t mark = g_wire.size();

    TEST_ASSERT_TRUE_MESSAGE(succeeded(d.post("enabled", "false")), "the page refused to switch MQTT off");
    d.ticks(10);

    assertOfflineBeforeDisconnection(d, mark, topic);
}

// Last will off.
// Given the same device with the last will turned off,
// When MQTT is switched off in the page,
// Then the last retained message on its availability topic is `offline`.
//
// Clauses:
// - the same device (Given): connected, Home Assistant on, online asserted.
// - last will turned off (Given): "lwt_enabled" false posted through the
//   page, the MQTT config's will asserted off, and the device back on the
//   broker and online after its session reopened.
// - switched off in the page (When): "enabled" false posted, success asserted.
// - last retained on the availability topic is `offline` (Then): as in
//   Shown offline, sent before the disconnection, since a clean disconnect
//   and a will that is off leave no one else to send it.
// Cheapest wrong change: sending `offline` only by moving the will; with
// the will off nothing is sent and this fails.
void test_switching_mqtt_off_with_the_last_will_off_sends_offline() {
    Device& d = boot();
    onlineInHomeAssistant(d);
    TEST_ASSERT_TRUE_MESSAGE(succeeded(d.post("lwt_enabled", "false")), "the page refused to turn the last will off");
    d.ticks(10);
    TEST_ASSERT_FALSE_MESSAGE(d.mqtt()->getConfig().enableLWT, "the last will is still on");
    onlineInHomeAssistant(d);
    const std::string topic = d.availability();
    const size_t mark = g_wire.size();

    TEST_ASSERT_TRUE_MESSAGE(succeeded(d.post("enabled", "false")), "the page refused to switch MQTT off");
    d.ticks(10);

    assertOfflineBeforeDisconnection(d, mark, topic);
}

// Back online (kept as today).
// Given a device switched off this way,
// When MQTT is switched on again and 10 seconds pass,
// Then the last retained message on its availability topic is `online`.
//
// Clauses:
// - switched off this way (Given): connected, online, "enabled" false
//   posted through the page, off the broker asserted.
// - switched on again (When): "enabled" true posted, success asserted.
// - 10 seconds pass (When): ten one-second loops.
// - last retained is `online` (Then): the last retained publish on the
//   availability topic is `online`, and it was sent after the switch-on.
// - not by the queue (Then, the issue's Scope): no `offline` reaches the
//   availability topic after the switch-on, the one a switch-off queued
//   included.
// Cheapest wrong change: `offline` queued at the switch-off; it leaves after
// the switch-on and this fails.
void test_switching_mqtt_on_again_shows_online() {
    Device& d = boot();
    onlineInHomeAssistant(d);
    const std::string topic = d.availability();
    TEST_ASSERT_TRUE_MESSAGE(succeeded(d.post("enabled", "false")), "the page refused to switch MQTT off");
    d.ticks(2);
    TEST_ASSERT_FALSE_MESSAGE(d.mqtt()->isConnected(), "still on the broker after switching MQTT off");
    const size_t mark = g_wire.size();

    TEST_ASSERT_TRUE_MESSAGE(succeeded(d.post("enabled", "true")), "the page refused to switch MQTT on");
    d.ticks(10);

    const int last = lastRetained(topic);
    TEST_ASSERT_TRUE_MESSAGE(last >= 0, "nothing retained on the availability topic");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("online", g_wire[last].payload.c_str(),
                                     "the last retained availability is not online 10 s after switching MQTT on");
    TEST_ASSERT_TRUE_MESSAGE(static_cast<size_t>(last) >= mark, "no online was sent after switching MQTT on");
    for (size_t i = mark; i < g_wire.size(); ++i) {
        if (!g_wire[i].disconnect && g_wire[i].topic == topic) {
            TEST_ASSERT_NOT_EQUAL_MESSAGE(0, strcmp("offline", g_wire[i].payload.c_str()),
                                          "an offline reached the availability topic after switching MQTT on");
        }
    }
}

// Setting changed (kept as today).
// Given a connected device,
// When its broker is changed in the page,
// Then it reconnects and the last retained message on its availability
// topic is `online`.
//
// Clauses:
// - connected (Given): on the broker, online asserted.
// - broker changed in the page (When): "broker" posted, success asserted.
// - reconnects (Then): a disconnection on the wire after the post, and the
//   device on the broker within 10 s.
// - last retained is `online` (Then): the last retained publish on the
//   availability topic is `online`, sent after that disconnection.
// Cheapest wrong change: sending `offline` on every disconnect(), the
// session reopen included, and no `online` after; this fails.
void test_changing_the_broker_reconnects_online() {
    Device& d = boot();
    onlineInHomeAssistant(d);
    const size_t mark = g_wire.size();

    TEST_ASSERT_TRUE_MESSAGE(succeeded(d.post("broker", "other.broker")), "the page refused the broker");
    d.ticks(10);

    const int gone = firstDisconnectFrom(mark);
    TEST_ASSERT_TRUE_MESSAGE(gone >= 0, "changing the broker did not reopen the session");
    TEST_ASSERT_TRUE_MESSAGE(d.mqtt()->isConnected(), "not back on the broker 10 s after changing it");
    const int last = lastRetained(d.availability());
    TEST_ASSERT_TRUE_MESSAGE(last >= 0, "nothing retained on the availability topic");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("online", g_wire[last].payload.c_str(),
                                     "the last retained availability is not online after the broker changed");
    TEST_ASSERT_TRUE_MESSAGE(last > gone, "no online was sent after the reconnection");
}

// Broker already gone (kept as today).
// Given a device whose broker dropped the connection,
// When MQTT is switched off in the page,
// Then the switch is accepted and the device stays disconnected.
//
// Clauses:
// - broker dropped the connection (Given): connected and online first, then
//   the stub's link closed under the component, no loop run since.
// - switched off in the page (When): "enabled" false posted.
// - accepted (Then): the page answers success.
// - stays disconnected (Then): from the drop on, the client is never asked
//   to connect again and nothing reaches the wire (no publish, no
//   disconnection), checked right after the post and after each of 20 s
//   of loop; and off the broker after each loop.
// Cheapest wrong change: a switch-off that reconnects inside the post to
// send `offline`, then disconnects; the connect() and the publish are
// recorded and this fails.
void test_switching_off_after_the_broker_dropped_stays_disconnected() {
    Device& d = boot();
    onlineInHomeAssistant(d);
    d.mqtt()->getClientForTest()->disconnect();
    const size_t mark = g_wire.size();
    const int connectsAtDrop = g_connects;

    TEST_ASSERT_TRUE_MESSAGE(succeeded(d.post("enabled", "false")),
                             "the page refused to switch MQTT off after the broker dropped it");
    TEST_ASSERT_EQUAL_INT_MESSAGE(connectsAtDrop, g_connects,
                                  "switching MQTT off connected the client again");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(mark, g_wire.size(),
                                   "the broker saw something after it dropped the device");

    for (int second = 1; second <= 20; ++second) {
        d.tick();
        TEST_ASSERT_EQUAL_INT_MESSAGE(connectsAtDrop, g_connects,
                                      "the client was connected again with MQTT switched off");
        TEST_ASSERT_EQUAL_UINT_MESSAGE(mark, g_wire.size(),
                                       "the broker saw something with MQTT switched off");
        TEST_ASSERT_FALSE_MESSAGE(d.mqtt()->isConnected(), "back on the broker with MQTT switched off");
        TEST_ASSERT_FALSE_MESSAGE(d.mqtt()->getClientForTest()->connected(),
                                  "the client reconnected with MQTT switched off");
    }
}

// Entities kept.
// Given a device with the sensor `temp`,
// When MQTT is switched off in the page,
// Then its discovery is not withdrawn: the sensor stays in Home Assistant,
// unavailable.
//
// Clauses:
// - the sensor `temp` (Given): added to the HomeAssistant component; its
//   discovery document asserted retained on the wire before the switch-off.
// - switched off in the page (When): "enabled" false posted, success asserted.
// - not withdrawn (Then): the last retained message on its discovery topic
//   is still a non-empty document, 10 s after the switch-off.
// - unavailable (Then): the last retained message on the availability
//   topic is `offline`.
// Cheapest wrong change: switching HomeAssistant off with MQTT, whose
// shutdown() sends an empty document on the discovery topic; this fails.
void test_switching_mqtt_off_keeps_the_entities_unavailable() {
    Device& d = boot();
    d.ha()->addSensor("temp", "Temperature", "°C");
    onlineInHomeAssistant(d);
    d.ticks(10);
    HAEntityType* sensor = d.ha()->entity("temp");
    TEST_ASSERT_NOT_NULL_MESSAGE(sensor, "the sensor temp is not registered");
    char buf[160];
    sensor->getDiscoveryTopic(buf, sizeof(buf), d.ha()->getConfig().nodeId,
                              d.ha()->getConfig().discoveryPrefix);
    const std::string discovery(buf);
    const int published = lastRetained(discovery);
    TEST_ASSERT_TRUE_MESSAGE(published >= 0 && !g_wire[published].payload.empty(),
                             "the sensor temp was never discovered");
    const std::string topic = d.availability();

    TEST_ASSERT_TRUE_MESSAGE(succeeded(d.post("enabled", "false")), "the page refused to switch MQTT off");
    d.ticks(10);

    const int doc = lastRetained(discovery);
    TEST_ASSERT_TRUE_MESSAGE(doc >= 0, "nothing retained on the sensor's discovery topic");
    TEST_ASSERT_FALSE_MESSAGE(g_wire[doc].payload.empty(),
                              "switching MQTT off withdrew the sensor temp from Home Assistant");
    const int last = lastRetained(topic);
    TEST_ASSERT_TRUE_MESSAGE(last >= 0, "nothing retained on the availability topic");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("offline", g_wire[last].payload.c_str(),
                                     "the sensor temp is not unavailable after switching MQTT off");
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_switching_mqtt_off_sends_offline_before_disconnecting);
    RUN_TEST(test_switching_mqtt_off_with_the_last_will_off_sends_offline);
    RUN_TEST(test_switching_mqtt_on_again_shows_online);
    RUN_TEST(test_changing_the_broker_reconnects_online);
    RUN_TEST(test_switching_off_after_the_broker_dropped_stays_disconnected);
    RUN_TEST(test_switching_mqtt_off_keeps_the_entities_unavailable);
    return UNITY_END();
}

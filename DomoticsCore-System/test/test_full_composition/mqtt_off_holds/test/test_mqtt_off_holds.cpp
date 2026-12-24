/**
 * @file test_mqtt_off_holds.cpp
 * @brief MQTT switched off in the web page stays off across a WiFi cut and a reboot.
 *
 * A real System, built with WiFi, Storage, WebUI and MQTT, on the WiFi and
 * MQTT stubs and the stub clock. The page is reached through the WebUI's
 * own routes (the action route with its CSRF token, and the settings card's
 * declared API), as the browser reaches it. The storage stub keeps what one
 * System wrote for the next one: that is the reboot.
 */

#include <unity.h>
#include <DomoticsCore/System.h>

#include <cstdio>
#include <cstring>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

namespace {

int g_staConnected = 0;  // WiFi "station connected" events seen

SystemConfig deviceConfig() {
    SystemConfig cfg;
    cfg.deviceName = "Panel";
    cfg.wifiSSID = "Net";
    cfg.wifiPassword = "pw";
    cfg.enableLED = false;
    cfg.enableConsole = false;
    cfg.enableStorage = true;
    cfg.storageNamespace = "mqttoff";
    cfg.enableWebUI = true;
    cfg.enableSystemInfo = true;
    cfg.enableMQTT = true;
    cfg.mqttBroker = "broker.test";
    cfg.mqttPort = 1883;
    cfg.mqttClientId = "panel";
    cfg.loopWatchdogSeconds = 0;
    return cfg;
}

/// One boot of the device: begin() run, the WiFi events counted.
struct Device {
    System sys;
    uint32_t staSub = 0;

    Device() : sys(deviceConfig()) {
        TEST_ASSERT_TRUE_MESSAGE(sys.begin(), "the System did not start");
        staSub = sys.getCore().getEventBus().subscribe(WifiEvents::EVENT_STA_CONNECTED,
            [](const void* payload) {
                if (payload && *static_cast<const bool*>(payload)) ++g_staConnected;
            });
    }
    ~Device() { sys.getCore().getEventBus().unsubscribe(staSub); }

    MQTTComponent* mqtt() {
        auto* m = sys.getCore().getComponent<MQTTComponent>("MQTT");
        TEST_ASSERT_NOT_NULL_MESSAGE(m, "the System has no MQTT component");
        return m;
    }
    bool storedEnabled() {
        auto* s = sys.getCore().getComponent<StorageComponent>("Storage");
        TEST_ASSERT_NOT_NULL_MESSAGE(s, "the System has no Storage component");
        TEST_ASSERT_TRUE_MESSAGE(s->getBool("mqtt_enabled", true) == s->getBool("mqtt_enabled", false),
                                 "nothing is stored for MQTT enabled");
        return s->getBool("mqtt_enabled", true);
    }
    void tick() {
        HAL::Platform::advanceMillisForTest(1000);
        sys.loop();
    }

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

    /// What the MQTT card shows in its "MQTT Enabled" switch.
    bool pageSaysEnabled() {
        AsyncWebServerRequest req;
        req.setUrl("/api/mqtt/settings");
        req.setMethod(HTTP_GET);
        bool served = false;
        for (auto* server : AsyncWebServer::instances()) {
            if (server->dispatch(req)) { served = true; break; }
        }
        TEST_ASSERT_TRUE_MESSAGE(served, "the MQTT card's settings are not served");
        TEST_ASSERT_EQUAL_INT_MESSAGE(200, req.sentCode, "the MQTT card's settings were refused");
        JsonDocument doc;
        TEST_ASSERT_EQUAL_MESSAGE(DeserializationError::Ok,
                                  deserializeJson(doc, req.sentBody.c_str()).code(),
                                  "the MQTT card's settings are not JSON");
        JsonVariant enabled = doc["mqtt_settings"]["enabled"];
        TEST_ASSERT_TRUE_MESSAGE(enabled.is<bool>(), "the MQTT card shows no enabled switch");
        return enabled.as<bool>();
    }
};

bool succeeded(const String& response) {
    return strstr(response.c_str(), "\"success\":true") != nullptr;
}

/// The Given shared by most scenarios: WiFi up, the device on the broker,
/// then MQTT switched off in the page.
void switchOffInThePage(Device& d) {
    for (int s = 0; s < 3; ++s) d.tick();
    TEST_ASSERT_TRUE_MESSAGE(d.mqtt()->isConnected(), "the fixture never reached the broker");
    TEST_ASSERT_TRUE_MESSAGE(succeeded(d.post("enabled", "false")), "the page refused to switch MQTT off");
    TEST_ASSERT_FALSE_MESSAGE(d.mqtt()->isConnected(), "still on the broker right after switching MQTT off");
}

/// WiFi lost for 10 s (the broker's link goes with it), then back.
void cutWifiAndRestore(Device& d) {
    HAL::WiFiImpl::setConnectedForTest(false);
    if (auto* client = d.mqtt()->getClientForTest()) client->disconnect();
    for (int s = 0; s < 10; ++s) d.tick();
    HAL::WiFiImpl::setConnectedForTest(true);
}

void assertOffForTwentySeconds(Device& d, const char* when) {
    for (int second = 1; second <= 20; ++second) {
        d.tick();
        char msg[128];
        snprintf(msg, sizeof(msg), "on the broker %d s after %s, with MQTT switched off", second, when);
        TEST_ASSERT_FALSE_MESSAGE(d.mqtt()->isConnected(), msg);
    }
}

}  // namespace

void setUp() {
    HAL::RAMOnlyStorage::forgetPersistedForTest();
    HAL::RAMOnlyStorage::persistAcrossInstancesForTest = true;
    HAL::Platform::setMillisForTest(1000);
    HAL::WiFiImpl::setConnectedForTest(true);
    g_staConnected = 0;
}

void tearDown() {
    HAL::RAMOnlyStorage::persistAcrossInstancesForTest = false;
    HAL::RAMOnlyStorage::forgetPersistedForTest();
    HAL::WiFiImpl::resetWifiStateForTest();
    HAL::Platform::resetMillisForTest();
}

// WiFi returns.
// Given MQTT switched off in the page,
// When WiFi is lost and comes back,
// Then the device is still off the broker 20 seconds later.
//
// Clauses:
// - switched off in the page (Given): posted through the page's action
//   route on a connected device; off right after is asserted.
// - WiFi lost and back (When): the stub's link down 10 s, the broker link
//   dropped with it, then up; the WiFi component's "station connected"
//   event is asserted to have fired, so the return really happened.
// - still off 20 s later (Then): off after each of 20 one-second loops, so
//   a reconnect that drops again is refused too.
// Cheapest wrong change: ignore the event only on its first firing; the
// reconnection then shows within the 20 s.
void test_mqtt_switched_off_stays_off_when_wifi_returns() {
    Device d;
    switchOffInThePage(d);
    const int before = g_staConnected;

    cutWifiAndRestore(d);
    assertOffForTwentySeconds(d, "WiFi came back");

    TEST_ASSERT_TRUE_MESSAGE(g_staConnected > before, "WiFi never came back in the test");
}

// Field edited.
// Given the same device after WiFi came back,
// When the broker is changed in the page,
// Then the device stays off the broker, and MQTT is still stored as off.
//
// Clauses:
// - the same device after WiFi came back (Given): switched off, WiFi cut
//   and back, 5 s of loop.
// - broker changed in the page (When): "broker" posted, its success asserted.
// - stays off (Then): off after each of 20 s of loop.
// - still stored as off (Then): the "mqtt_enabled" key in Storage is false.
// Cheapest wrong change: a broker save that writes enabled back on; the
// stored check fails, and the device reconnects.
void test_a_broker_edited_after_wifi_returned_keeps_mqtt_off() {
    Device d;
    switchOffInThePage(d);
    cutWifiAndRestore(d);
    for (int s = 0; s < 5; ++s) d.tick();

    TEST_ASSERT_TRUE_MESSAGE(succeeded(d.post("broker", "other.broker")), "the page refused the broker");

    assertOffForTwentySeconds(d, "the broker was edited");
    TEST_ASSERT_FALSE_MESSAGE(d.storedEnabled(), "editing the broker stored MQTT as on");
}

// Reboot.
// Given MQTT switched off in the page,
// When the device reboots and WiFi connects,
// Then it is off the broker 20 seconds later, and the page says off.
//
// Clauses:
// - switched off in the page (Given): first System, posted through the page.
// - reboots (When): that System destroyed, a second one started on the
//   same stored settings, WiFi down at its start.
// - WiFi connects (When): the link comes up after begin(); the "station
//   connected" event is asserted to have fired.
// - off 20 s later (Then): off after each of 20 s of loop.
// - the page says off (Then): the MQTT card's "enabled" is false.
// Cheapest wrong change: honour the stored off only in begin(); the WiFi
// event then connects and this fails.
void test_mqtt_switched_off_stays_off_after_a_reboot() {
    {
        Device first;
        switchOffInThePage(first);
    }
    HAL::WiFiImpl::setConnectedForTest(false);
    Device d;
    const int before = g_staConnected;
    HAL::WiFiImpl::setConnectedForTest(true);

    assertOffForTwentySeconds(d, "the reboot");

    TEST_ASSERT_FALSE_MESSAGE(d.pageSaysEnabled(), "after the reboot the page says MQTT is on");
    TEST_ASSERT_TRUE_MESSAGE(g_staConnected > before, "WiFi never connected after the reboot");
}

// Reboot, WiFi already up.
// Given MQTT switched off in the page,
// When WiFi is already connected as the device starts,
// Then it is off the broker once started and 20 seconds later, and the
// page says off.
//
// Clauses:
// - switched off in the page (Given): first System, as above.
// - WiFi already connected at start (When): the stub's link up before the
//   second System's begin().
// - off once started (Then): off as soon as begin() returns (a session
//   inside begin(), closed before it returns, is allowed).
// - off 20 s later (Then): off after each of 20 s of loop.
// - the page says off (Then): the MQTT card's "enabled" is false.
// Cheapest wrong change: keep the boot session that begin() opened, as
// setConfig() keeps a live session today; the first assertion fails.
void test_mqtt_switched_off_stays_off_after_a_reboot_with_wifi_already_up() {
    {
        Device first;
        switchOffInThePage(first);
    }
    HAL::WiFiImpl::setConnectedForTest(true);
    Device d;

    TEST_ASSERT_FALSE_MESSAGE(d.mqtt()->isConnected(),
                              "on the broker once started, with MQTT switched off");
    assertOffForTwentySeconds(d, "the start");
    TEST_ASSERT_FALSE_MESSAGE(d.pageSaysEnabled(), "after the reboot the page says MQTT is on");
}

// Switched on again.
// Given a device that stayed off through a WiFi cut,
// When MQTT is switched on in the page,
// Then it connects to the broker, and MQTT is stored as on.
//
// Clauses:
// - stayed off through a WiFi cut (Given): switched off, cut and back,
//   off asserted after 5 s (this is where it fails today).
// - switched on in the page (When): "enabled" true posted, success asserted.
// - connects (Then): on the broker at once or within 5 s of loop.
// - stored as on (Then): "mqtt_enabled" in Storage is true.
// Cheapest wrong change: a fix that leaves MQTT off for good; it never
// connects and this fails.
void test_switching_mqtt_on_again_after_a_wifi_cut_connects() {
    Device d;
    switchOffInThePage(d);
    cutWifiAndRestore(d);
    for (int s = 0; s < 5; ++s) d.tick();
    TEST_ASSERT_FALSE_MESSAGE(d.mqtt()->isConnected(), "the device did not stay off through the WiFi cut");

    TEST_ASSERT_TRUE_MESSAGE(succeeded(d.post("enabled", "true")), "the page refused to switch MQTT on");
    for (int s = 0; s < 5 && !d.mqtt()->isConnected(); ++s) d.tick();

    TEST_ASSERT_TRUE_MESSAGE(d.mqtt()->isConnected(), "switching MQTT on did not connect the device");
    TEST_ASSERT_TRUE_MESSAGE(d.storedEnabled(), "switching MQTT on did not store it as on");
}

// MQTT on, WiFi returns (kept as today).
// Given a device with MQTT on,
// When WiFi is lost and comes back,
// Then it connects to the broker.
//
// Clauses:
// - MQTT on (Given): never switched off; on the broker after 3 s asserted.
// - WiFi lost and back (When): as in the WiFi-returns test.
// - connects (Then): on the broker within 20 s of WiFi's return.
// Cheapest wrong change: never connecting on WiFi's return; this fails.
void test_mqtt_on_reconnects_when_wifi_returns() {
    Device d;
    for (int s = 0; s < 3; ++s) d.tick();
    TEST_ASSERT_TRUE_MESSAGE(d.mqtt()->isConnected(), "the fixture never reached the broker");

    cutWifiAndRestore(d);
    for (int s = 0; s < 20 && !d.mqtt()->isConnected(); ++s) d.tick();

    TEST_ASSERT_TRUE_MESSAGE(d.mqtt()->isConnected(), "MQTT on did not reconnect when WiFi came back");
}

// MQTT on, reboot (kept as today).
// Given a device with MQTT on,
// When the device reboots and WiFi connects,
// Then it connects to the broker.
//
// Clauses:
// - MQTT on (Given): a first System on the broker, never switched off.
// - reboots and WiFi connects (When): a second System, WiFi up after begin().
// - connects (Then): on the broker within 20 s.
// Cheapest wrong change: never connecting at a boot; this fails.
void test_mqtt_on_connects_after_a_reboot() {
    {
        Device first;
        for (int s = 0; s < 3; ++s) first.tick();
        TEST_ASSERT_TRUE_MESSAGE(first.mqtt()->isConnected(), "the fixture never reached the broker");
    }
    HAL::WiFiImpl::setConnectedForTest(false);
    Device d;
    HAL::WiFiImpl::setConnectedForTest(true);
    for (int s = 0; s < 20 && !d.mqtt()->isConnected(); ++s) d.tick();

    TEST_ASSERT_TRUE_MESSAGE(d.mqtt()->isConnected(), "MQTT on did not connect after the reboot");
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_mqtt_switched_off_stays_off_when_wifi_returns);
    RUN_TEST(test_a_broker_edited_after_wifi_returned_keeps_mqtt_off);
    RUN_TEST(test_mqtt_switched_off_stays_off_after_a_reboot);
    RUN_TEST(test_mqtt_switched_off_stays_off_after_a_reboot_with_wifi_already_up);
    RUN_TEST(test_switching_mqtt_on_again_after_a_wifi_cut_connects);
    RUN_TEST(test_mqtt_on_reconnects_when_wifi_returns);
    RUN_TEST(test_mqtt_on_connects_after_a_reboot);
    return UNITY_END();
}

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

// ---------------------------------------------------------------------------
// A slow MQTT broker over TLS and the loop watchdog.
//
// A System with WiFi and MQTT over TLS, the loop watchdog armed at its
// default 30 s. The slow broker is the MQTT stub with its TLS handshake
// scripted to fail; each failed attempt is modelled as 17 s of blocked
// loop: when the attempt reports its failure (the component's "TLS: ..."
// line, at any log level, the one thing each failed attempt leaves on the
// host), the stub clock moves 17 s. So that no attempt goes unseen, the
// component's own "Attempting reconnection" lines are counted too: each
// of them must be followed by its own "TLS: ..." line. The watchdog is
// modelled from the stub's feed counter: a feed counted since the last
// look happened before the attempt that just ended, since an attempt
// blocks the loop. The longest stretch without a feed is what the
// watchdog would see.
// ---------------------------------------------------------------------------
namespace {

const char kSlowBrokerCa[] =
    "-----BEGIN CERTIFICATE-----\nMIIBslowbrokertestca\n-----END CERTIFICATE-----\n";
constexpr unsigned long kAttemptMs = 17000;        // one TLS attempt against the slow broker
constexpr unsigned long kWatchdogMs = 30000;       // the loop watchdog's default timeout

struct SlowBrokerModel {
    bool slow = true;                 // the broker's handshake fails after kAttemptMs
    int attempts = 0;                 // failed attempts seen ("TLS: ..." lines)
    int reconnections = 0;            // "Attempting reconnection" lines seen
    unsigned long lastFeedAt = 0;     // stub clock at the last watchdog feed
    uint32_t feedsSeen = 0;
    unsigned long longestUnfedMs = 0; // longest stretch the loop went without a feed
};
SlowBrokerModel g_slow;

void noteFeeds(unsigned long at) {
    if (HAL::Platform::loopWatchdogFeedsForTest != g_slow.feedsSeen) {
        g_slow.feedsSeen = HAL::Platform::loopWatchdogFeedsForTest;
        g_slow.lastFeedAt = at;
    }
}

void onSlowAttempt(LogLevel level, const char* tag, const char* msg) {
    (void)level;
    if (!tag || !msg || strcmp(tag, LOG_MQTT) != 0) return;
    if (strncmp(msg, "Attempting reconnection", 23) == 0) {
        ++g_slow.reconnections;
        return;
    }
    if (strncmp(msg, "TLS: ", 5) != 0) return;
    const unsigned long start = HAL::Platform::getMillis();
    noteFeeds(start);   // a feed seen now came before this attempt began
    HAL::Platform::advanceMillisForTest(kAttemptMs);
    ++g_slow.attempts;
    const unsigned long unfed = HAL::Platform::getMillis() - g_slow.lastFeedAt;
    if (unfed > g_slow.longestUnfedMs) g_slow.longestUnfedMs = unfed;
}

SystemConfig slowBrokerConfig() {
    SystemConfig cfg;
    cfg.deviceName = "Panel";
    cfg.wifiSSID = "Net";
    cfg.wifiPassword = "pw";
    cfg.enableLED = false;
    cfg.enableConsole = false;
    cfg.enableStorage = false;
    cfg.enableWebUI = false;
    cfg.enableSystemInfo = false;
    cfg.enableMQTT = true;
    cfg.mqttBroker = "broker.test";
    cfg.mqttPort = 8883;
    cfg.mqttClientId = "panel";
    cfg.mqttUseTLS = true;
    cfg.mqttCaCert = kSlowBrokerCa;
    cfg.loopWatchdogSeconds = 30;
    return cfg;
}

/// One boot of a device whose broker is slow: begin() run, attempts and feeds watched.
struct SlowBrokerDevice {
    System sys;
    uint32_t staSub = 0;
    LoggerCallbacks::CallbackId logId = 0;

    SlowBrokerDevice() : sys((HAL::Platform::resetDiagnosticsForTest(), slowBrokerConfig())) {
        g_slow = SlowBrokerModel();
        logId = LoggerCallbacks::addCallback(onSlowAttempt);
        TEST_ASSERT_TRUE_MESSAGE(sys.begin(), "the System did not start");
        staSub = sys.getCore().getEventBus().subscribe(WifiEvents::EVENT_STA_CONNECTED,
            [](const void* payload) {
                if (payload && *static_cast<const bool*>(payload)) ++g_staConnected;
            });
    }
    ~SlowBrokerDevice() {
        sys.getCore().getEventBus().unsubscribe(staSub);
        LoggerCallbacks::removeCallback(logId);
        HAL::Platform::resetDiagnosticsForTest();
    }

    MQTTComponent* mqtt() {
        auto* m = sys.getCore().getComponent<MQTTComponent>("MQTT");
        TEST_ASSERT_NOT_NULL_MESSAGE(m, "the System has no MQTT component");
        return m;
    }

    /// The loop idle for idleMs (turning and feeding), then one turn of System::loop().
    /// Returns whether WiFi's "station connected" fired in that turn.
    bool turn(unsigned long idleMs) {
        if (auto* client = mqtt()->getClientForTest()) {
            if (g_slow.slow) client->failTlsForTest(1, "handshake timed out");
            else client->failTlsForTest(0, "");
        }
        HAL::Platform::advanceMillisForTest(idleMs);
        g_slow.lastFeedAt = HAL::Platform::getMillis();
        g_slow.feedsSeen = HAL::Platform::loopWatchdogFeedsForTest;
        const int before = g_staConnected;
        sys.loop();
        noteFeeds(HAL::Platform::getMillis());
        return g_staConnected > before;
    }
};

}  // namespace

// Slow broker.
// Given attempts of 17 s each,
// When the Wi-Fi connects and two attempts are due,
// Then the watchdog does not restart the device.
//
// Clauses:
// - attempts of 17 s each (Given): the TLS handshake scripted to fail, and
//   each failed attempt moves the stub clock 17 s; at least one attempt is
//   asserted to have run, so the broker really was tried. No attempt may
//   go unseen: every "Attempting reconnection" the component logs must
//   have its own "TLS: ..." line (a repeated failure logged once, or not
//   at all, would hide an attempt's 17 s and fails here).
// - the Wi-Fi connects (When): WiFi down at begin(), up before the first
//   turn; its "station connected" event is asserted to have fired.
// - two attempts are due (When): 31 s of idle loop before each turn, over
//   the 30 s longest reconnection delay, so MQTT's own reconnection is due
//   in the very turn the WiFi event asks for a connection.
// - the watchdog does not restart (Then): the watchdog armed at 30 s, and
//   the loop never goes 30 s without a feed, measured over five turns.
// Cheapest wrong change: logging a repeated TLS failure only once; the
// attempt count then falls below the reconnections, and this fails. A
// change that only pauses by a delay shorter than an attempt still lets
// 34 s pass unfed, and fails.
void test_a_slow_broker_due_twice_as_wifi_connects_never_starves_the_loop_watchdog() {
    HAL::WiFiImpl::setConnectedForTest(false);
    SlowBrokerDevice d;
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(30, HAL::Platform::loopWatchdogSecondsForTest,
                                     "the loop watchdog is not armed at 30 s");
    HAL::WiFiImpl::setConnectedForTest(true);

    bool wifiConnected = false;
    for (int t = 0; t < 5; ++t) {
        if (d.turn(31000)) wifiConnected = true;
    }

    char msg[160];
    snprintf(msg, sizeof(msg),
             "the loop went %lu ms without feeding the watchdog, which restarts the device at %lu ms",
             g_slow.longestUnfedMs, kWatchdogMs);
    TEST_ASSERT_TRUE_MESSAGE(g_slow.longestUnfedMs < kWatchdogMs, msg);
    TEST_ASSERT_TRUE_MESSAGE(wifiConnected, "WiFi never connected in the test");
    TEST_ASSERT_TRUE_MESSAGE(g_slow.attempts > 0, "the slow broker was never tried");
    snprintf(msg, sizeof(msg),
             "%d reconnections were attempted but only %d failed attempts were reported: "
             "an attempt went unseen",
             g_slow.reconnections, g_slow.attempts);
    TEST_ASSERT_TRUE_MESSAGE(g_slow.attempts >= g_slow.reconnections, msg);
}

// Stuck loop (kept as today).
// Given a loop that never returns,
// When 30 s pass,
// Then the watchdog still restarts the device.
//
// Clauses:
// - the watchdog still restarts at 30 s (Then): on the host, the loop
//   watchdog the System armed is still the 30 s one after the slow
//   broker's attempts have run, so a loop stuck for 30 s still trips it.
//   The restart itself needs a board.
// - beside the slow broker (Given): the same device and turns as the
//   slow-broker test, attempts asserted to have run.
// Cheapest wrong change: arming the watchdog longer than 30 s (or again
// with a larger timeout) so two attempts fit; this fails.
void test_the_loop_watchdog_stays_armed_at_30_s_beside_a_slow_broker() {
    HAL::WiFiImpl::setConnectedForTest(false);
    SlowBrokerDevice d;
    HAL::WiFiImpl::setConnectedForTest(true);
    for (int t = 0; t < 5; ++t) d.turn(31000);

    TEST_ASSERT_EQUAL_UINT32_MESSAGE(30, HAL::Platform::loopWatchdogSecondsForTest,
                                     "the loop watchdog is no longer armed at 30 s");
    TEST_ASSERT_TRUE_MESSAGE(g_slow.attempts > 0, "the slow broker was never tried");
}

// Broker back (kept as today).
// Given a broker that answers again,
// When the Wi-Fi is there,
// Then MQTT connects as fast as today.
//
// Clauses:
// - a broker that answers again (Given): the slow broker tried and failed
//   (not connected asserted), then its handshake succeeds again.
// - the Wi-Fi is there (When): WiFi cut 10 s, then back; its "station
//   connected" event is asserted to have fired.
// - as fast as today (Then): connected by the end of the very loop turn
//   in which WiFi's "station connected" fired, as today.
// Cheapest wrong change: deferring the WiFi-triggered attempt to a later
// turn, or dropping it and waiting for the 30 s reconnection timer; the
// device is then not connected at the end of that turn.
void test_a_broker_that_answers_again_connects_in_the_turn_wifi_returns() {
    HAL::WiFiImpl::setConnectedForTest(false);
    SlowBrokerDevice d;
    HAL::WiFiImpl::setConnectedForTest(true);
    for (int t = 0; t < 3; ++t) d.turn(31000);
    TEST_ASSERT_FALSE_MESSAGE(d.mqtt()->isConnected(), "connected to a broker that never answered");

    g_slow.slow = false;
    HAL::WiFiImpl::setConnectedForTest(false);
    for (int s = 0; s < 10; ++s) d.turn(1000);
    HAL::WiFiImpl::setConnectedForTest(true);

    bool wifiReturned = false;
    for (int s = 0; s < 20 && !wifiReturned; ++s) {
        if (d.turn(1000)) wifiReturned = true;
    }

    TEST_ASSERT_TRUE_MESSAGE(d.mqtt()->isConnected(),
                             "MQTT not connected by the end of the loop turn in which WiFi returned");
    TEST_ASSERT_TRUE_MESSAGE(wifiReturned, "WiFi never came back in the test");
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
    RUN_TEST(test_a_slow_broker_due_twice_as_wifi_connects_never_starves_the_loop_watchdog);
    RUN_TEST(test_the_loop_watchdog_stays_armed_at_30_s_beside_a_slow_broker);
    RUN_TEST(test_a_broker_that_answers_again_connects_in_the_turn_wifi_returns);
    return UNITY_END();
}

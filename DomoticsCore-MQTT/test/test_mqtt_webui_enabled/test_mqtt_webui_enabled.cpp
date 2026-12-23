/**
 * @file test_mqtt_webui_enabled.cpp
 * @brief The "MQTT Enabled" switch of the settings page, on a connected device.
 *
 * The page's switch and a configuration reload both reach setConfig() with
 * enabled=false while connected. The page must take the device off the
 * broker for good (until switched back on). The reload must keep the session.
 */

#include <unity.h>

#include <DomoticsCore/MQTT.h>
#include <DomoticsCore/MQTTWebUI.h>

#include <cstring>
#include <map>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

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

/// Installed before the component is built: its reconnection timer reads
/// the stub clock from its construction on.
struct ClockAndNetwork {
    ClockAndNetwork() {
        HAL::Platform::setMillisForTest(1000);
        HAL::WiFiImpl::setConnectedForTest(true);
    }
};

MQTTConfig connectedConfig() {
    MQTTConfig cfg;
    cfg.broker = "test.broker.com";
    cfg.port = 1883;
    cfg.enabled = true;
    cfg.autoReconnect = true;
    cfg.reconnectDelay = 1000;
    return cfg;
}

/// A device connected to the stub broker at begin(), automatic reconnection
/// on, with the settings page's provider in front of it.
struct ConnectedDevice {
    ClockAndNetwork env;
    MQTTComponent mqtt;
    WebUI::MQTTWebUI ui;

    ConnectedDevice() : env(), mqtt(connectedConfig()), ui(&mqtt) {
        mqtt.begin();
        TEST_ASSERT_TRUE_MESSAGE(mqtt.isConnected(), "the fixture never connected to the stub broker");
        TEST_ASSERT_TRUE(mqtt.getConfig().autoReconnect);
    }

    ~ConnectedDevice() { mqtt.shutdown(); }

    String postEnabled(const char* value) {
        return ui.handleWebUIRequest(String("mqtt_settings"), String("/api/ui/action"),
                                     String("POST"), fieldValue("enabled", value));
    }

    void tick() {
        HAL::Platform::advanceMillisForTest(1000);
        mqtt.loop();
    }
};

}  // namespace

void setUp() {}
void tearDown() {
    HAL::WiFiImpl::setConnectedForTest(false);
    HAL::Platform::resetMillisForTest();
}

// the off switch holds
// Given a device connected to a broker, automatic reconnection on,
// When "Enabled" is switched off in the web page,
// Then the device is disconnected, And it is still disconnected 20 seconds
// later, And the running configuration says disabled.
//
// Clauses:
// - connected, autoReconnect on (Given): the fixture's begin() connects;
//   asserted in the fixture.
// - disconnected right after: isConnected() false after the post.
// - still disconnected 20 s later: 20 ticks of 1 s on the stub clock, each
//   followed by loop(), isConnected() false after every one (a reconnect
//   then a drop is refused too).
// - the running configuration says disabled: getConfig().enabled false
//   right after and 20 s later.
// Cheapest wrong change: disconnect without clearing enabled. The 20 s loop
// then reconnects (seen on main: connected=1 config.enabled=1).
void test_switching_enabled_off_in_the_page_keeps_the_device_off_the_broker() {
    ConnectedDevice d;

    TEST_ASSERT_TRUE(succeeded(d.postEnabled("false")));

    TEST_ASSERT_FALSE_MESSAGE(d.mqtt.isConnected(), "still connected right after switching MQTT off");
    TEST_ASSERT_FALSE_MESSAGE(d.mqtt.getConfig().enabled,
                              "right after switching MQTT off, the running configuration still says enabled");

    for (int second = 1; second <= 20; ++second) {
        d.tick();
        char msg[80];
        snprintf(msg, sizeof(msg), "reconnected on its own %d s after MQTT was switched off", second);
        TEST_ASSERT_FALSE_MESSAGE(d.mqtt.isConnected(), msg);
    }

    TEST_ASSERT_FALSE_MESSAGE(d.mqtt.getConfig().enabled,
                              "20 s after switching MQTT off, the running configuration says enabled");
}

// the on switch brings it back
// Given the same device, MQTT switched off in the web page,
// When "Enabled" is switched on,
// Then the device connects to the broker again.
//
// Clauses:
// - the same device (Given): connected, autoReconnect on, the fixture.
// - switched off in the page (Given): enabled=false posted, then 20 s of
//   loop() so the switch-off has settled, whatever the code does with it.
// - connects again (Then): after enabled=true is posted, isConnected() is
//   true, either at once or within 5 s of loop(). Both outcomes pass.
// Cheapest wrong change: a fix that leaves MQTT off for good. It stays
// disconnected and this fails.
void test_switching_enabled_back_on_in_the_page_reconnects() {
    ConnectedDevice d;

    TEST_ASSERT_TRUE(succeeded(d.postEnabled("false")));
    for (int second = 0; second < 20; ++second) d.tick();

    TEST_ASSERT_TRUE(succeeded(d.postEnabled("true")));
    for (int second = 0; second < 5 && !d.mqtt.isConnected(); ++second) d.tick();

    TEST_ASSERT_TRUE_MESSAGE(d.mqtt.isConnected(),
                             "switching MQTT back on in the page did not connect the device again");
}

// a configuration reloaded while connected keeps the session
// Given a connected device,
// When the saved configuration is applied again at start-up (setConfig()
// with the stored settings, enabled=false as the reload carries it),
// Then the session is not dropped.
//
// Clauses:
// - connected (Given): the fixture.
// - the saved configuration (When): the running settings copied, so the
//   session settings are the same, enabled=false.
// - not dropped (Then): isConnected() true right after, and after each of
//   20 s of loop(). connectCount stays 1, so a drop then reconnect fails.
// Cheapest wrong change: make setConfig(enabled=false) drop the link, the
// way the page's switch does. This then fails.
void test_a_configuration_reloaded_while_connected_keeps_the_session() {
    ConnectedDevice d;
    const uint32_t connectsBefore = d.mqtt.getStatistics().connectCount;
    TEST_ASSERT_EQUAL_UINT32(1, connectsBefore);

    MQTTConfig saved = d.mqtt.getConfig();
    saved.enabled = false;
    d.mqtt.setConfig(saved);

    TEST_ASSERT_TRUE_MESSAGE(d.mqtt.isConnected(), "the reload dropped the session");
    for (int second = 1; second <= 20; ++second) {
        d.tick();
        char msg[64];
        snprintf(msg, sizeof(msg), "session dropped %d s after the reload", second);
        TEST_ASSERT_TRUE_MESSAGE(d.mqtt.isConnected(), msg);
    }
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(connectsBefore, d.mqtt.getStatistics().connectCount,
                                     "the session was dropped and opened again");
}

// switched off just after the broker left
// Given a device whose broker has just dropped the connection, no loop run
// since,
// When "Enabled" is switched off in the web page,
// Then the device is still disconnected 20 seconds later, And the running
// configuration says disabled.
//
// Clauses:
// - the broker has just dropped the connection (Given): the stub client is
//   disconnected under the component, which is never told; isConnected()
//   is asserted false before the post, so the drop really happened.
// - no loop run since (Given): the page handler is called right after the
//   drop, before any loop(), so the component still believes it is
//   connected.
// - switched off in the page (When): enabled=false posted through the
//   page's provider, its success asserted.
// - still disconnected 20 s later (Then): 20 ticks of 1 s on the stub
//   clock, each followed by loop(), isConnected() false after every one
//   (a reconnect then a drop is refused too); the reconnect delay is 1 s,
//   so automatic reconnection would have run many times.
// - the running configuration says disabled (Then): getConfig().enabled
//   false after the 20 s.
// Cheapest wrong change: only clear enabled when disconnect() actually
// closed a live link. Here the link is already down, setConfig() keeps
// enabled=true, and loop() reconnects within the first seconds.
void test_switching_enabled_off_just_after_the_broker_left_keeps_the_device_off() {
    ConnectedDevice d;

    auto* client = d.mqtt.getClientForTest();
    TEST_ASSERT_NOT_NULL_MESSAGE(client, "nothing to drop: the fixture never built a client");
    client->disconnect();
    TEST_ASSERT_FALSE_MESSAGE(d.mqtt.isConnected(), "the broker's drop did not take the link down");

    TEST_ASSERT_TRUE(succeeded(d.postEnabled("false")));

    for (int second = 1; second <= 20; ++second) {
        d.tick();
        char msg[96];
        snprintf(msg, sizeof(msg),
                 "reconnected on its own %d s after MQTT was switched off after a drop", second);
        TEST_ASSERT_FALSE_MESSAGE(d.mqtt.isConnected(), msg);
    }

    TEST_ASSERT_FALSE_MESSAGE(d.mqtt.getConfig().enabled,
                              "20 s after switching MQTT off after a drop, the running configuration says enabled");
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_switching_enabled_off_in_the_page_keeps_the_device_off_the_broker);
    RUN_TEST(test_switching_enabled_back_on_in_the_page_reconnects);
    RUN_TEST(test_a_configuration_reloaded_while_connected_keeps_the_session);
    RUN_TEST(test_switching_enabled_off_just_after_the_broker_left_keeps_the_device_off);
    return UNITY_END();
}

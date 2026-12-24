// The WiFi switch in the web page and the saved network password.
//
// A device configured for "Home" with the password "secret-pass" is driven
// through WifiWebUI::handleWebUIRequest(), as the page posts each field.
// The deferred mode update and config save run in the component's loop(),
// reached here through Core::loop(). What the device asks to join is read
// from the WiFi stub's record of connect(): stubWifiState().connectCalls,
// lastConnectSSID and lastConnectPassword. What is saved is read from the
// component's config save callback, the one persistence installs.

#include <unity.h>
#include <DomoticsCore/Core.h>
#include <DomoticsCore/Wifi.h>
#include <DomoticsCore/WifiWebUI.h>

#include <map>
#include <memory>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;
using namespace DomoticsCore::Components::WebUI;

static Core* testCore = nullptr;
static WifiComponent* wifiPtr = nullptr;
static WifiWebUI* page = nullptr;
static unsigned int saves = 0;
static WifiConfig lastSaved;

static void captureSave(const WifiConfig& cfg) {
    ++saves;
    lastSaved = cfg;
}

void setUp(void) {
    // Before any construction: NonBlockingDelay reads the clock when built.
    HAL::Platform::setMillisForTest(0);
    HAL::Platform::resetFreeHeapForTest();
    HAL::WiFiImpl::resetWifiStateForTest();
    saves = 0;
    lastSaved = WifiConfig();

    // The device configured for "Home" with "secret-pass".
    testCore = new Core();
    auto wifi = std::make_unique<WifiComponent>("Home", "secret-pass");
    wifiPtr = wifi.get();
    testCore->addComponent(std::move(wifi));
    testCore->begin();
    wifiPtr->setConfigSaveCallback(captureSave);
    page = new WifiWebUI(wifiPtr);
}

void tearDown(void) {
    delete page;
    page = nullptr;
    if (testCore) {
        testCore->shutdown();
        delete testCore;
        testCore = nullptr;
    }
    wifiPtr = nullptr;
    HAL::WiFiImpl::resetWifiStateForTest();
    HAL::WiFiImpl::resetScanForTest();
    HAL::Platform::resetMillisForTest();
    HAL::Platform::resetFreeHeapForTest();
}

// One field posted by the page's settings card.
static String post(const String& field, const String& value) {
    std::map<String, String> params;
    params["field"] = field;
    params["value"] = value;
    return page->handleWebUIRequest("wifi_settings", "/api/wifi", "POST", params);
}

// The deferred mode update and save, then past the 15 s connection timeout
// of the attempt begin() started and the 5 s reconnect interval: the
// station attempt with the credentials now configured starts.
static void runUntilConnect() {
    testCore->loop();
    HAL::Platform::advanceMillisForTest(15001);
    testCore->loop();
}

// Scenario: switching WiFi off keeps the password.
// Given a device configured for "Home" with the password "secret-pass",
// When the WiFi switch is turned off in the web page,
// Then the configured password is still "secret-pass",
// And the configuration handed to the save callback holds "secret-pass".
// Clauses:
// - configured for Home/secret-pass: the constructor's credentials, begin()
//   run, the save callback installed on the component (setUp);
// - switch turned off: wifi_enabled=false posted, accepted (success), then
//   one loop() so the deferred update and save run; WiFi reads disabled;
// - configured password still secret-pass: getConfig().password;
// - handed to the save callback: saves >= 1 and the last saved password.
// Cheapest wrong change: keep the password in the component but save a
// config built with an empty password, or never save: red on the save
// assertions. Ignoring the switch altogether: red on isWifiEnabled().
void test_switching_wifi_off_keeps_the_password(void) {
    String r = post("wifi_enabled", "false");
    testCore->loop();

    TEST_ASSERT_EQUAL_STRING("secret-pass", wifiPtr->getConfig().password.c_str());
    TEST_ASSERT_TRUE_MESSAGE(saves >= 1, "nothing was handed to the save callback");
    TEST_ASSERT_EQUAL_STRING("secret-pass", lastSaved.password.c_str());
    TEST_ASSERT_TRUE_MESSAGE(r.indexOf("\"success\":true") >= 0, r.c_str());
    TEST_ASSERT_FALSE_MESSAGE(wifiPtr->isWifiEnabled(), "the switch did not turn WiFi off");
}

// Scenario: switching WiFi back on reconnects with the password.
// Given the same device, WiFi switched off in the web page,
// When the WiFi switch is turned on again,
// Then the device asks to join "Home" with "secret-pass".
// Clauses:
// - WiFi switched off: wifi_enabled=false posted and its loop() run;
// - switched on again: wifi_enabled=true posted, nothing typed;
// - asks to join: a connect() made after the switch-on (count rose);
// - "Home": lastConnectSSID; "secret-pass": lastConnectPassword.
// Cheapest wrong change: keep the password while off but have the on path
// pass the empty typed password: red on the password.
void test_switching_wifi_back_on_reconnects_with_the_password(void) {
    post("wifi_enabled", "false");
    testCore->loop();

    const auto& st = HAL::WiFiImpl::stubWifiState();
    const unsigned int before = st.connectCalls;
    post("wifi_enabled", "true");
    runUntilConnect();

    TEST_ASSERT_TRUE_MESSAGE(st.connectCalls > before, "the device did not ask to join a network");
    TEST_ASSERT_EQUAL_STRING("Home", st.lastConnectSSID.c_str());
    TEST_ASSERT_EQUAL_STRING("secret-pass", st.lastConnectPassword.c_str());
}

// Scenario: switching WiFi on with nothing typed keeps the password.
// Given a device configured for "Home" with "secret-pass", WiFi never
//   switched off,
// When the WiFi switch is turned on in the web page and no password was typed,
// Then the configured password is still "secret-pass".
// Clauses:
// - never switched off: only wifi_enabled=true is posted, no sta_password;
// - switched on: the post accepted (success), its loop() run;
// - password still secret-pass: getConfig().password.
// Cheapest wrong change: none short of keeping the saved password when the
// typed one is empty for the same network.
void test_switching_wifi_on_with_nothing_typed_keeps_the_password(void) {
    String r = post("wifi_enabled", "true");
    testCore->loop();

    TEST_ASSERT_EQUAL_STRING("secret-pass", wifiPtr->getConfig().password.c_str());
    TEST_ASSERT_TRUE_MESSAGE(r.indexOf("\"success\":true") >= 0, r.c_str());
}

// Scenario: a new network with no password is still joined open.
// Given the same device,
// When the network name is changed to "Cafe" in the page, no password is
//   typed, and WiFi is switched on,
// Then the device asks to join "Cafe" with an empty password, not with
//   "secret-pass".
// Clauses:
// - name changed: ssid=Cafe in the save; no sta_password in it;
// - switched on: wifi_enabled=true in the same save, loops run to the attempt;
// - asks to join: connect() count rose after the switch-on;
// - "Cafe": lastConnectSSID; empty password: lastConnectPassword is "".
// Cheapest wrong change: always keep the saved password when nothing is
// typed, whatever the network: red on the password.
void test_new_network_with_no_password_is_joined_open(void) {
    const auto& st = HAL::WiFiImpl::stubWifiState();
    const unsigned int before = st.connectCalls;
    // One Save of the card, as the page sends it (#465)
    post("save", "{\"ssid\":\"Cafe\",\"wifi_enabled\":true}");
    runUntilConnect();

    TEST_ASSERT_TRUE_MESSAGE(st.connectCalls > before, "the device did not ask to join a network");
    TEST_ASSERT_EQUAL_STRING("Cafe", st.lastConnectSSID.c_str());
    TEST_ASSERT_EQUAL_STRING("", st.lastConnectPassword.c_str());
}

// Scenario: a newly typed password replaces the saved one.
// Given the same device,
// When the password "new-pass" is typed in the page and WiFi is switched on,
// Then the device asks to join "Home" with "new-pass".
// Clauses:
// - typed: sta_password=new-pass in the save; the name left as "Home";
// - switched on: wifi_enabled=true in the same save, loops run to the attempt;
// - asks to join: connect() count rose after the switch-on;
// - "Home": lastConnectSSID; "new-pass": lastConnectPassword.
// Cheapest wrong change: prefer the saved password over the typed one:
// red on the password.
void test_newly_typed_password_replaces_the_saved_one(void) {
    const auto& st = HAL::WiFiImpl::stubWifiState();
    const unsigned int before = st.connectCalls;
    // One Save of the card, as the page sends it (#465)
    post("save", "{\"sta_password\":\"new-pass\",\"wifi_enabled\":true}");
    runUntilConnect();

    TEST_ASSERT_TRUE_MESSAGE(st.connectCalls > before, "the device did not ask to join a network");
    TEST_ASSERT_EQUAL_STRING("Home", st.lastConnectSSID.c_str());
    TEST_ASSERT_EQUAL_STRING("new-pass", st.lastConnectPassword.c_str());
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_switching_wifi_off_keeps_the_password);
    RUN_TEST(test_switching_wifi_back_on_reconnects_with_the_password);
    RUN_TEST(test_switching_wifi_on_with_nothing_typed_keeps_the_password);
    RUN_TEST(test_new_network_with_no_password_is_joined_open);
    RUN_TEST(test_newly_typed_password_replaces_the_saved_one);
    return UNITY_END();
}

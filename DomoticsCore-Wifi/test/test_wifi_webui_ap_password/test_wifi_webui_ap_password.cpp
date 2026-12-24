// The access point switch in the web page and the saved WiFi password.
//
// A device configured for "Home" with the password "secret-pass" is driven
// through WifiWebUI::handleWebUIRequest(), as the page posts a save.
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

// The access point switched on in the page, its deferred update and save run.
static void switchAccessPointOn() {
    String r = post("ap_enabled", "true");
    TEST_ASSERT_TRUE_MESSAGE(r.indexOf("\"success\":true") >= 0, r.c_str());
    testCore->loop();
    TEST_ASSERT_TRUE_MESSAGE(wifiPtr->isAPEnabled(), "the switch did not turn the access point on");
}

// The deferred mode update and save, then past the 15 s connection timeout
// of the attempt begin() started and the 5 s reconnect interval: the
// station attempt with the credentials now configured starts.
static void runUntilConnect() {
    testCore->loop();
    HAL::Platform::advanceMillisForTest(15001);
    testCore->loop();
}

// Scenario: the access point switched on then off keeps the password.
// Given a device set up for "Home" with "secret-pass",
// When the access point is switched on, then off, in the web page,
// Then the configured password is still "secret-pass",
// And the configuration handed to the save callback holds "secret-pass".
// Clauses:
// - set up for Home/secret-pass: the constructor's credentials, begin()
//   run, the save callback installed on the component (setUp);
// - switched on: ap_enabled=true posted, accepted, its loop() run, the
//   access point reads enabled (switchAccessPointOn);
// - then off: ap_enabled=false posted, accepted, its loop() run, nothing
//   typed in the page; the access point reads disabled;
// - configured password still secret-pass: getConfig().password;
// - handed to the save callback: a save after the switch-off, its password.
// Cheapest wrong change: keep the password in the component but save a
// config built with an empty one: red on the saved password. Ignoring the
// switch-off: red on isAPEnabled().
void test_access_point_on_then_off_keeps_the_password(void) {
    switchAccessPointOn();
    const unsigned int before = saves;

    String r = post("ap_enabled", "false");
    testCore->loop();

    TEST_ASSERT_EQUAL_STRING("secret-pass", wifiPtr->getConfig().password.c_str());
    TEST_ASSERT_TRUE_MESSAGE(saves > before, "nothing was handed to the save callback");
    TEST_ASSERT_EQUAL_STRING("secret-pass", lastSaved.password.c_str());
    TEST_ASSERT_EQUAL_STRING("Home", lastSaved.ssid.c_str());
    TEST_ASSERT_TRUE_MESSAGE(r.indexOf("\"success\":true") >= 0, r.c_str());
    TEST_ASSERT_FALSE_MESSAGE(wifiPtr->isAPEnabled(), "the switch did not turn the access point off");
}

// Scenario: a network typed while the access point is on is still applied.
// Given the same device, its access point on,
// When "Cafe" and "new-pass" are typed in the page and the access point is
//   switched off,
// Then the device asks to join "Cafe" with "new-pass".
// Clauses:
// - access point on: switchAccessPointOn();
// - typed: ssid=Cafe and sta_password=new-pass in the save;
// - switched off: ap_enabled=false in the same save, loops run to the attempt;
// - asks to join: connect() count rose after the switch-off;
// - "Cafe": lastConnectSSID; "new-pass": lastConnectPassword.
// Cheapest wrong change: keep the saved password whenever the access
// point goes off: red on the password.
void test_network_typed_while_access_point_on_is_applied(void) {
    switchAccessPointOn();
    const auto& st = HAL::WiFiImpl::stubWifiState();
    const unsigned int before = st.connectCalls;
    // One Save of the card, as the page sends it (#465)
    post("save", "{\"ssid\":\"Cafe\",\"sta_password\":\"new-pass\",\"ap_enabled\":false}");
    runUntilConnect();

    TEST_ASSERT_TRUE_MESSAGE(st.connectCalls > before, "the device did not ask to join a network");
    TEST_ASSERT_EQUAL_STRING("Cafe", st.lastConnectSSID.c_str());
    TEST_ASSERT_EQUAL_STRING("new-pass", st.lastConnectPassword.c_str());
}

// Scenario: a new open network is joined with no password.
// Given the same device, its access point on,
// When "Cafe" is typed, no password, and the access point is switched off,
// Then the device asks to join "Cafe" with an empty password, not with
//   "secret-pass".
// Clauses:
// - access point on: switchAccessPointOn();
// - typed: ssid=Cafe in the save; no sta_password in it;
// - switched off: ap_enabled=false in the same save, loops run to the attempt;
// - asks to join: connect() count rose after the switch-off;
// - "Cafe": lastConnectSSID; empty password: lastConnectPassword is "".
// Cheapest wrong change: always keep the saved password when nothing is
// typed, whatever the network: red on the password.
void test_new_open_network_is_joined_with_no_password(void) {
    switchAccessPointOn();
    const auto& st = HAL::WiFiImpl::stubWifiState();
    const unsigned int before = st.connectCalls;
    post("save", "{\"ssid\":\"Cafe\",\"ap_enabled\":false}");
    runUntilConnect();

    TEST_ASSERT_TRUE_MESSAGE(st.connectCalls > before, "the device did not ask to join a network");
    TEST_ASSERT_EQUAL_STRING("Cafe", st.lastConnectSSID.c_str());
    TEST_ASSERT_EQUAL_STRING("", st.lastConnectPassword.c_str());
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_access_point_on_then_off_keeps_the_password);
    RUN_TEST(test_network_typed_while_access_point_on_is_applied);
    RUN_TEST(test_new_open_network_is_joined_with_no_password);
    return UNITY_END();
}

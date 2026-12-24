// The rules beside a name or password saved from the WiFi page (#443),
// which test_wifi_webui_apply leaves open: one save ends in one attempt,
// a network saved with the station off is stored and not tried, a name
// saved empty is refused and the device keeps its network, and the tick
// sent in the same save does not try the network twice.
//
// As test_wifi_webui_apply: a save of the card is one request (field
// "save", #465) through handleWebUIRequest(), the name or the password
// alone is refused, the loop runs on the stub clock, 100 ms a loop, attempts
// are read from the WiFi stub's record of connect(), and what is stored is
// what the save callback is handed.

#include <unity.h>
#include <DomoticsCore/Core.h>
#include <DomoticsCore/Wifi.h>
#include <DomoticsCore/WifiWebUI.h>

#include <map>
#include <memory>
#include <vector>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;
using namespace DomoticsCore::Components::WebUI;

static constexpr uint32_t WINDOW_MS = 15000;

static Core* testCore = nullptr;
static WifiComponent* wifiPtr = nullptr;
static WifiWebUI* page = nullptr;
static std::vector<WifiConfig> saves;
static unsigned int attemptsBefore = 0;

static void captureSave(const WifiConfig& cfg) { saves.push_back(cfg); }

void setUp(void) {
    HAL::Platform::setMillisForTest(0);
    HAL::Platform::resetFreeHeapForTest();
    HAL::WiFiImpl::resetWifiStateForTest();
    saves.clear();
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

// A device set to Home / home-pass, connected, one loop run; the page on it.
static void buildDevice() {
    HAL::WiFiImpl::setConnectedForTest(true);
    testCore = new Core();
    auto wifi = std::make_unique<WifiComponent>("Home", "home-pass");
    wifi->setConfigSaveCallback(captureSave);
    wifiPtr = wifi.get();
    testCore->addComponent(std::move(wifi));
    testCore->begin();
    HAL::Platform::advanceMillisForTest(1000);
    testCore->loop();
    page = new WifiWebUI(wifiPtr);
    attemptsBefore = HAL::WiFiImpl::stubWifiState().connectCalls;
    saves.clear();
}

static void runFor(uint32_t ms) {
    for (uint32_t t = 0; t < ms; t += 100) {
        HAL::Platform::advanceMillisForTest(100);
        testCore->loop();
    }
}

static String post(const String& field, const String& value) {
    std::map<String, String> params;
    params["field"] = field;
    params["value"] = value;
    return page->handleWebUIRequest("wifi_settings", "/api/wifi", "POST", params);
}

// One Save of the card, as the page sends it: the fields it changed, together.
static String save(const String& json) { return post("save", json); }

static unsigned int newAttempts() {
    return HAL::WiFiImpl::stubWifiState().connectCalls - attemptsBefore;
}

// The name and the password of one save end in one attempt, not one a field.
void test_one_save_is_one_attempt(void) {
    buildDevice();
    save("{\"sta_password\":\"cafe-pass\",\"ssid\":\"Cafe\"}");
    runFor(WINDOW_MS);

    const auto& st = HAL::WiFiImpl::stubWifiState();
    TEST_ASSERT_EQUAL_UINT(1, newAttempts());
    TEST_ASSERT_EQUAL_STRING("Cafe", st.lastConnectSSID.c_str());
    TEST_ASSERT_EQUAL_STRING("cafe-pass", st.lastConnectPassword.c_str());
}

// A second save, later: a name alone is an open network again, the
// password of the save before does not follow it.
void test_a_later_name_alone_does_not_keep_the_last_password(void) {
    buildDevice();
    save("{\"sta_password\":\"cafe-pass\"}");
    runFor(WINDOW_MS);
    save("{\"ssid\":\"Library\"}");
    runFor(WINDOW_MS);

    TEST_ASSERT_EQUAL_STRING("Library", HAL::WiFiImpl::stubWifiState().lastConnectSSID.c_str());
    TEST_ASSERT_EQUAL_STRING("", HAL::WiFiImpl::stubWifiState().lastConnectPassword.c_str());
    TEST_ASSERT_EQUAL_STRING("Library", saves.back().ssid.c_str());
    TEST_ASSERT_EQUAL_STRING("", saves.back().password.c_str());
}

// Saved with "Connect to Network" unticked: stored, not tried.
void test_saved_unticked_is_stored_not_tried(void) {
    buildDevice();
    TEST_ASSERT_TRUE(save("{\"ssid\":\"Cafe\",\"sta_password\":\"cafe-pass\",\"wifi_enabled\":false}")
                         .indexOf("\"success\":true") >= 0);
    attemptsBefore = HAL::WiFiImpl::stubWifiState().connectCalls;
    runFor(WINDOW_MS);

    TEST_ASSERT_EQUAL_UINT(0, newAttempts());
    TEST_ASSERT_FALSE(saves.empty());
    TEST_ASSERT_EQUAL_STRING("Cafe", saves.back().ssid.c_str());
    TEST_ASSERT_EQUAL_STRING("cafe-pass", saves.back().password.c_str());
    TEST_ASSERT_FALSE(saves.back().autoConnect);
}

// A name saved empty: refused, nothing tried nor stored, the network kept.
void test_an_empty_name_is_refused_and_the_network_kept(void) {
    buildDevice();
    String r = save("{\"ssid\":\"\"}");
    runFor(WINDOW_MS);

    TEST_ASSERT_TRUE_MESSAGE(r.indexOf("SSID required") >= 0, r.c_str());
    TEST_ASSERT_EQUAL_UINT(0, newAttempts());
    TEST_ASSERT_TRUE(saves.empty());
    TEST_ASSERT_EQUAL_STRING("Home", wifiPtr->getConfiguredSSID().c_str());
    TEST_ASSERT_EQUAL_STRING("home-pass", wifiPtr->getConfig().password.c_str());
}

// The tick unticked and ticked in the same save, Home gone: Cafe is tried
// once with cafe-pass, and stored.
void test_the_tick_in_the_same_save_tries_once(void) {
    buildDevice();
    HAL::WiFiImpl::setConnectedForTest(false);
    save("{\"ssid\":\"Cafe\",\"sta_password\":\"cafe-pass\",\"wifi_enabled\":true}");
    runFor(WINDOW_MS - 2000);   // under one attempt's timeout and the reconnect interval

    const auto& st = HAL::WiFiImpl::stubWifiState();
    TEST_ASSERT_EQUAL_UINT(1, newAttempts());
    TEST_ASSERT_EQUAL_STRING("Cafe", st.lastConnectSSID.c_str());
    TEST_ASSERT_EQUAL_STRING("cafe-pass", st.lastConnectPassword.c_str());
    TEST_ASSERT_EQUAL_STRING("Cafe", saves.back().ssid.c_str());
    TEST_ASSERT_EQUAL_STRING("cafe-pass", saves.back().password.c_str());
}

// The card shows the network the device is set to, never the password.
void test_the_card_shows_the_network_set(void) {
    buildDevice();
    save("{\"ssid\":\"Cafe\"}");
    String data = page->getWebUIData("wifi_settings");
    TEST_ASSERT_TRUE_MESSAGE(data.indexOf("\"ssid\":\"Cafe\"") >= 0, data.c_str());
    TEST_ASSERT_EQUAL_STRING("Cafe", wifiPtr->getConfiguredSSID().c_str());
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_one_save_is_one_attempt);
    RUN_TEST(test_a_later_name_alone_does_not_keep_the_last_password);
    RUN_TEST(test_saved_unticked_is_stored_not_tried);
    RUN_TEST(test_an_empty_name_is_refused_and_the_network_kept);
    RUN_TEST(test_the_tick_in_the_same_save_tries_once);
    RUN_TEST(test_the_card_shows_the_network_set);
    return UNITY_END();
}

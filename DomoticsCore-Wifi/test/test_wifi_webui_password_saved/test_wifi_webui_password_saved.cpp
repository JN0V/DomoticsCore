// Issue #385, Expected: the saved password is still "secret-pass" after
// switching WiFi off in the web page and after switching it on again; and
// a switch-off leaves the saved network name as it was.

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
    HAL::Platform::setMillisForTest(0);
    HAL::Platform::resetFreeHeapForTest();
    HAL::WiFiImpl::resetWifiStateForTest();
    saves = 0;
    lastSaved = WifiConfig();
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

static String post(const String& field, const String& value) {
    std::map<String, String> params;
    params["field"] = field;
    params["value"] = value;
    return page->handleWebUIRequest("wifi_settings", "/api/wifi", "POST", params);
}

void test_switch_off_then_on_saves_the_password_both_times(void) {
    post("wifi_enabled", "false");
    testCore->loop();
    TEST_ASSERT_EQUAL_UINT(1, saves);
    TEST_ASSERT_EQUAL_STRING("Home", lastSaved.ssid.c_str());
    TEST_ASSERT_EQUAL_STRING("secret-pass", lastSaved.password.c_str());
    TEST_ASSERT_FALSE(lastSaved.autoConnect);

    String r = post("wifi_enabled", "true");
    testCore->loop();
    TEST_ASSERT_TRUE_MESSAGE(r.indexOf("\"success\":true") >= 0, r.c_str());
    TEST_ASSERT_EQUAL_UINT(2, saves);
    TEST_ASSERT_EQUAL_STRING("Home", lastSaved.ssid.c_str());
    TEST_ASSERT_EQUAL_STRING("secret-pass", lastSaved.password.c_str());
    TEST_ASSERT_TRUE(lastSaved.autoConnect);
    TEST_ASSERT_TRUE(wifiPtr->isWifiEnabled());
    TEST_ASSERT_EQUAL_STRING("secret-pass", wifiPtr->getConfig().password.c_str());
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_switch_off_then_on_saves_the_password_both_times);
    return UNITY_END();
}

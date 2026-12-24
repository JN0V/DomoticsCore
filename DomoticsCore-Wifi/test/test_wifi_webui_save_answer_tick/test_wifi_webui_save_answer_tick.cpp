// A save of another network through the network the device is on, sent with
// "Connect to Network" ticked (the card sends its ticks with the name and
// password): its answer leaves before the device does, and the new network
// is still tried within 3 seconds. Beside test_wifi_webui_save_answer, which
// sends the name and password alone.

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

void setUp(void) {
    HAL::Platform::setMillisForTest(0);
    HAL::Platform::resetFreeHeapForTest();
    HAL::WiFiImpl::resetWifiStateForTest();
    HAL::WiFiImpl::setStartAPResultForTest(true);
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
    HAL::Platform::resetMillisForTest();
    HAL::Platform::resetFreeHeapForTest();
}

static unsigned leaves() {
    const auto& st = HAL::WiFiImpl::stubWifiState();
    return st.disconnectCalls + st.disconnectAndOffCalls;
}

void test_a_ticked_save_is_answered_before_the_device_leaves(void) {
    HAL::WiFiImpl::setConnectedForTest(true);
    testCore = new Core();
    auto wifi = std::make_unique<WifiComponent>("Home", "home-pass");
    wifiPtr = wifi.get();
    testCore->addComponent(std::move(wifi));
    testCore->begin();
    HAL::Platform::advanceMillisForTest(1000);
    testCore->loop();
    page = new WifiWebUI(wifiPtr);

    const auto& st = HAL::WiFiImpl::stubWifiState();
    const unsigned leavesBefore = leaves();
    const unsigned callsBefore = st.connectCalls;
    const unsigned long savedAt = HAL::Platform::getMillis();

    std::map<String, String> params;
    params["field"] = "save";
    params["value"] = "{\"ssid\":\"Cafe\",\"sta_password\":\"cafe-pass\",\"wifi_enabled\":true}";
    String r = page->handleWebUIRequest("wifi_settings", "/api/wifi", "POST", params);
    TEST_ASSERT_TRUE_MESSAGE(r.indexOf("\"success\":true") >= 0, r.c_str());

    // The answer on its way, 200 ms each way and more: the device stays.
    while (HAL::Platform::getMillis() - savedAt < 400) {
        HAL::Platform::advanceMillisForTest(10);
        testCore->loop();
        TEST_ASSERT_EQUAL_UINT_MESSAGE(leavesBefore, leaves(), "left Home while the answer was on its way");
        TEST_ASSERT_EQUAL_UINT_MESSAGE(callsBefore, st.connectCalls, "tried Cafe while the answer was on its way");
    }

    // Then Cafe, within 3 s of the save.
    while (HAL::Platform::getMillis() - savedAt < 3000 && st.connectCalls == callsBefore) {
        HAL::Platform::advanceMillisForTest(10);
        testCore->loop();
    }
    TEST_ASSERT_TRUE_MESSAGE(st.connectCalls > callsBefore, "Cafe was not tried within 3 s");
    TEST_ASSERT_EQUAL_STRING("Cafe", st.lastConnectSSID.c_str());
    TEST_ASSERT_EQUAL_STRING("cafe-pass", st.lastConnectPassword.c_str());
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_a_ticked_save_is_answered_before_the_device_leaves);
    return UNITY_END();
}

// The normal build: without -DDOMOTICS_WIFI_NO_SLEEP, the component never
// touches modem sleep, whichever way the credentials arrive.
// The no-sleep build is pinned by test/test_wifi_no_sleep.
//
// The call is read from the WiFi stub's record of setSleep():
// stubWifiState().setSleepCalls, reset by resetWifiStateForTest().

#include <unity.h>
#include <DomoticsCore/Core.h>
#include <DomoticsCore/Wifi.h>

#include <memory>

#ifdef DOMOTICS_WIFI_NO_SLEEP
#error "this suite is the normal build: DOMOTICS_WIFI_NO_SLEEP must not be defined"
#endif

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

static Core* testCore = nullptr;
static WifiComponent* wifiPtr = nullptr;

void setUp(void) {
    HAL::Platform::setMillisForTest(0);
    HAL::Platform::resetFreeHeapForTest();
    HAL::WiFiImpl::resetWifiStateForTest();
}

void tearDown(void) {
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

static void startDevice(const String& ssid, const String& password) {
    testCore = new Core();
    auto wifi = std::make_unique<WifiComponent>(ssid, password);
    wifiPtr = wifi.get();
    testCore->addComponent(std::move(wifi));
    testCore->begin();
}

// Normal build: credentials after start.
// Given a build without the flag and a device started with no
//   credentials, whose stored settings arrive by setConfig(), and then a
//   second name by setCredentials(),
// When the component connects as a station, each way,
// Then modem sleep is left untouched: setSleep is never called.
// Clauses: no flag (the #error above); credentials after start
// (constructed with "", begin() run); connects: connectCalls 1 then 2;
// untouched: setSleepCalls == 0 after each.
// Cheapest wrong change: call setSleep(false) unconditionally on the
// station path — red here.
void test_normal_build_late_credentials_leave_modem_sleep_untouched(void) {
    startDevice("", "");
    const auto& st = HAL::WiFiImpl::stubWifiState();

    WifiConfig cfg = wifiPtr->getConfig();
    cfg.ssid = "Home";
    cfg.password = "secret";
    cfg.autoConnect = true;
    cfg.enableAP = false;
    wifiPtr->setConfig(cfg);
    testCore->loop();
    HAL::Platform::advanceMillisForTest(5001);
    testCore->loop();

    TEST_ASSERT_EQUAL_UINT_MESSAGE(0, st.setSleepCalls, "modem sleep touched without the flag");
    TEST_ASSERT_EQUAL_UINT(1, st.connectCalls);
    TEST_ASSERT_EQUAL_STRING("Home", st.lastConnectSSID.c_str());

    wifiPtr->disconnect();
    wifiPtr->setCredentials("Other", "pw2");

    TEST_ASSERT_EQUAL_UINT_MESSAGE(0, st.setSleepCalls, "modem sleep touched without the flag");
    TEST_ASSERT_EQUAL_UINT(2, st.connectCalls);
    TEST_ASSERT_EQUAL_STRING("Other", st.lastConnectSSID.c_str());
}

// Normal build: credentials at construction.
// Given a build without the flag and credentials given at construction,
// When the component connects (begin()),
// Then modem sleep is left untouched: setSleep is never called.
// Clauses: no flag; credentials at construction; connects: connectCalls
// == 1 to "Home"; untouched: setSleepCalls == 0.
void test_normal_build_credentials_at_construction_leave_modem_sleep_untouched(void) {
    startDevice("Home", "secret");
    const auto& st = HAL::WiFiImpl::stubWifiState();

    TEST_ASSERT_EQUAL_UINT_MESSAGE(0, st.setSleepCalls, "modem sleep touched without the flag");
    TEST_ASSERT_EQUAL_UINT(1, st.connectCalls);
    TEST_ASSERT_EQUAL_STRING("Home", st.lastConnectSSID.c_str());
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_normal_build_late_credentials_leave_modem_sleep_untouched);
    RUN_TEST(test_normal_build_credentials_at_construction_leave_modem_sleep_untouched);
    return UNITY_END();
}

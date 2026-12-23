// The no-sleep measurement build: every path that starts station mode
// turns modem sleep off, whether the credentials are given at
// construction or arrive after start, as the stored settings do at boot.
//
// The flag is defined here, before Wifi.h, and not in platformio.ini: the
// component is header-only, and each suite is a program of its own, so
// this suite alone is the -DDOMOTICS_WIFI_NO_SLEEP build. The normal build
// is pinned by test/test_wifi_sleep_default, without the flag.
//
// The call is read from the WiFi stub's record of setSleep():
// stubWifiState().setSleepCalls (how many times it was called) and
// stubWifiState().lastSleepEnabled (the value it was last given),
// both reset by resetWifiStateForTest().
//
// How credentials arrive after start, each path covered:
// - setConfig() then loop(): what SystemPersistence's loadWifiConfig()
//   does with the stored settings (deferred mode update), with the AP
//   kept off and with the AP kept on;
// - setCredentials(): the late-configuration setter;
// - setSTACredentials() then scheduleUpdateWifiMode(): the WebUI's path.
//
// The late-credential tests count the setSleep calls made after begin()
// only: a call made while the device with no SSID boots its AP is not
// the station path turning sleep off, and must not make them green.

#define DOMOTICS_WIFI_NO_SLEEP 1

#include <unity.h>
#include <DomoticsCore/Core.h>
#include <DomoticsCore/Wifi.h>

#include <memory>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

static Core* testCore = nullptr;
static WifiComponent* wifiPtr = nullptr;

void setUp(void) {
    // Before any construction: NonBlockingDelay reads the clock when built.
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

// A device started with the given credentials (empty: none, it boots its AP).
static void startDevice(const String& ssid, const String& password) {
    testCore = new Core();
    auto wifi = std::make_unique<WifiComponent>(ssid, password);
    wifiPtr = wifi.get();
    testCore->addComponent(std::move(wifi));
    testCore->begin();
}

// The stored settings, as loadWifiConfig() hands them to the component.
static WifiConfig storedConfig(bool enableAP) {
    WifiConfig cfg = wifiPtr->getConfig();
    cfg.ssid = "Home";
    cfg.password = "secret";
    cfg.autoConnect = true;
    cfg.enableAP = enableAP;
    cfg.apSSID = enableAP ? String("Device-AP") : String("");
    cfg.apPassword = "";
    return cfg;
}

// Past the 5 s reconnect interval: the station attempt starts.
static void runUntilConnect() {
    testCore->loop();                          // the deferred mode update
    HAL::Platform::advanceMillisForTest(5001);
    testCore->loop();                          // the reconnect tick
}

// Saved credentials: settings from storage, the AP kept off.
// Given the no-sleep build and a device started with no credentials,
//   whose stored WiFi name and password arrive by setConfig() after start,
// When the component connects as a station,
// Then modem sleep is turned off.
// Clauses:
// - no-sleep build: DOMOTICS_WIFI_NO_SLEEP defined above Wifi.h;
// - credentials after start: constructed with "", begin() run (AP), then
//   setConfig() — begin() alone never sees an SSID;
// - connects as a station: connectCalls == 1 to "Home", mode Station;
// - sleep turned off on that path: setSleep called after begin() (count
//   rose past its value right after begin()), its last value false.
// Cheapest wrong change: setSleep(false) at the top of begin() or in its
// AP branch — red here, the count does not rise after begin(); a
// setSleep(true) after it — red on the value.
void test_saved_config_without_ap_turns_modem_sleep_off(void) {
    startDevice("", "");
    const auto& st = HAL::WiFiImpl::stubWifiState();
    const auto callsAfterBoot = st.setSleepCalls;

    wifiPtr->setConfig(storedConfig(false));
    runUntilConnect();

    TEST_ASSERT_TRUE_MESSAGE(st.setSleepCalls > callsAfterBoot, "modem sleep was never set on the station path");
    TEST_ASSERT_FALSE_MESSAGE(st.lastSleepEnabled, "modem sleep left on");
    TEST_ASSERT_EQUAL_UINT(1, st.connectCalls);
    TEST_ASSERT_EQUAL_STRING("Home", st.lastConnectSSID.c_str());
    TEST_ASSERT_EQUAL_INT((int)HAL::WiFiHAL::Mode::Station, (int)HAL::WiFiHAL::getMode());
}

// Saved credentials: settings from storage, the AP kept on.
// Given the no-sleep build and stored settings, arriving by setConfig()
//   after start, that keep the AP beside the station (heap ample),
// When the component connects as a station (AP and station together),
// Then modem sleep is turned off.
// Clauses: as above; the station-and-AP branch of updateWifiMode() is the
// one taken (mode StationAndAP), a path apart from station-only; the
// setSleep count must rise after begin().
// Cheapest wrong change: turn sleep off beside the station-only setMode()
// alone, or once at boot in AP mode — red here.
void test_saved_config_with_ap_turns_modem_sleep_off(void) {
    startDevice("", "");
    const auto& st = HAL::WiFiImpl::stubWifiState();
    const auto callsAfterBoot = st.setSleepCalls;

    wifiPtr->setConfig(storedConfig(true));
    runUntilConnect();

    TEST_ASSERT_TRUE_MESSAGE(st.setSleepCalls > callsAfterBoot, "modem sleep was never set on the station path");
    TEST_ASSERT_FALSE_MESSAGE(st.lastSleepEnabled, "modem sleep left on");
    TEST_ASSERT_EQUAL_UINT(1, st.connectCalls);
    TEST_ASSERT_EQUAL_STRING("Home", st.lastConnectSSID.c_str());
    TEST_ASSERT_EQUAL_INT((int)HAL::WiFiHAL::Mode::StationAndAP, (int)HAL::WiFiHAL::getMode());
}

// Saved credentials: given late by setCredentials().
// Given the no-sleep build and a device started with no credentials,
//   whose WiFi name and password arrive by setCredentials() after start,
// When the component connects (at once, reconnectNow defaults to true),
// Then modem sleep is turned off.
// Clauses: credentials after start (constructed with "", begin() run);
// connects: connectCalls == 1 to "Home"; sleep: setSleep called after
// begin() (count rose), last value false.
// Cheapest wrong change: turn sleep off in updateWifiMode() only, or once
// at boot — red here, setCredentials() connects without it.
void test_credentials_set_after_start_turn_modem_sleep_off(void) {
    startDevice("", "");
    const auto& st = HAL::WiFiImpl::stubWifiState();
    const auto callsAfterBoot = st.setSleepCalls;

    wifiPtr->setCredentials("Home", "secret");

    TEST_ASSERT_TRUE_MESSAGE(st.setSleepCalls > callsAfterBoot, "modem sleep was never set on the station path");
    TEST_ASSERT_FALSE_MESSAGE(st.lastSleepEnabled, "modem sleep left on");
    TEST_ASSERT_EQUAL_UINT(1, st.connectCalls);
    TEST_ASSERT_EQUAL_STRING("Home", st.lastConnectSSID.c_str());
}

// Saved credentials: given by the WebUI's setSTACredentials().
// Given the no-sleep build and a device started with no credentials,
//   whose WiFi name and password arrive by setSTACredentials(enable=true)
//   and scheduleUpdateWifiMode() after start,
// When the component connects as a station,
// Then modem sleep is turned off.
// Clauses: credentials after start; connects: connectCalls == 1 to
// "Home"; sleep: setSleep called after begin() (count rose), last value
// false.
// Cheapest wrong change: once at boot in AP mode — red here.
void test_sta_credentials_after_start_turn_modem_sleep_off(void) {
    startDevice("", "");
    const auto& st = HAL::WiFiImpl::stubWifiState();
    const auto callsAfterBoot = st.setSleepCalls;

    wifiPtr->setSTACredentials("Home", "secret", true);
    wifiPtr->scheduleUpdateWifiMode();
    runUntilConnect();

    TEST_ASSERT_TRUE_MESSAGE(st.setSleepCalls > callsAfterBoot, "modem sleep was never set on the station path");
    TEST_ASSERT_FALSE_MESSAGE(st.lastSleepEnabled, "modem sleep left on");
    TEST_ASSERT_EQUAL_UINT(1, st.connectCalls);
    TEST_ASSERT_EQUAL_STRING("Home", st.lastConnectSSID.c_str());
}

// Credentials at start.
// Given the no-sleep build and credentials given at construction,
// When the component connects (begin() starts the station attempt),
// Then modem sleep is turned off, as today.
// Clauses: credentials at construction ("Home"/"secret" to the
// constructor); connects: connectCalls == 1 to "Home", mode Station;
// sleep: called, last value false.
// Cheapest wrong change: move the call out of begin() to the late paths
// only — red here.
void test_credentials_at_construction_turn_modem_sleep_off(void) {
    startDevice("Home", "secret");

    const auto& st = HAL::WiFiImpl::stubWifiState();
    TEST_ASSERT_TRUE_MESSAGE(st.setSleepCalls >= 1, "modem sleep was never set on the station path");
    TEST_ASSERT_FALSE_MESSAGE(st.lastSleepEnabled, "modem sleep left on");
    TEST_ASSERT_EQUAL_UINT(1, st.connectCalls);
    TEST_ASSERT_EQUAL_STRING("Home", st.lastConnectSSID.c_str());
    TEST_ASSERT_EQUAL_INT((int)HAL::WiFiHAL::Mode::Station, (int)HAL::WiFiHAL::getMode());
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_saved_config_without_ap_turns_modem_sleep_off);
    RUN_TEST(test_saved_config_with_ap_turns_modem_sleep_off);
    RUN_TEST(test_credentials_set_after_start_turn_modem_sleep_off);
    RUN_TEST(test_sta_credentials_after_start_turn_modem_sleep_off);
    RUN_TEST(test_credentials_at_construction_turn_modem_sleep_off);
    return UNITY_END();
}

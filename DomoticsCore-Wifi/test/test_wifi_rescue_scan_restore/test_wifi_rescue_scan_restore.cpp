// The scan parameters the rescue AP changes come back when it closes (#555).
//
// Beside the rescue AP, the station's searches keep the AP heard (on an
// ESP32, a 150 ms home channel dwell time). Every scan uses those
// parameters, not the connect search only: the page's network list and the
// application's own scans too. So they come back as the AP closes, not at
// the next outage's connect().
//
// Read on the WiFi stub: stubWifiState().scanKeepsAPHeard is the station's
// scan parameters as connect()'s keepAPHeard and keepAPHeardWhileSearching()
// left them. The stub's clock moves one second a loop().

#include <unity.h>
#include <DomoticsCore/Core.h>
#include <DomoticsCore/Wifi.h>

#include <memory>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

static constexpr uint32_t TEN_MINUTES = 600000;

static Core* testCore = nullptr;
static WifiComponent* wifiPtr = nullptr;

void setUp(void) {
    HAL::Platform::setMillisForTest(0);
    HAL::Platform::resetFreeHeapForTest();
    HAL::WiFiImpl::resetWifiStateForTest();
    HAL::WiFiImpl::setStartAPResultForTest(true);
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

static void runFor(uint32_t ms) {
    for (uint32_t t = 0; t < ms; t += 1000) {
        HAL::Platform::advanceMillisForTest(1000);
        testCore->loop();
    }
}

static bool apUp() {
    return HAL::WiFiImpl::stubWifiState().apActive && wifiPtr->isAPMode();
}

// "Net"/"pw", rescue AP "Rescue"/"rescuepw1" after 10 minutes; connected,
// then the network lost, then the rescue AP open with a search made beside
// it that keeps it heard.
static void openRescueAndSearch() {
    testCore = new Core();
    auto wifi = std::make_unique<WifiComponent>("Net", "pw");
    WifiConfig cfg = wifi->getConfig();
    cfg.ssid = "Net";
    cfg.password = "pw";
    cfg.autoConnect = true;
    cfg.enableAP = false;
    cfg.apSSID = "Rescue";
    cfg.apPassword = "rescuepw1";
    cfg.rescueAPDelay = TEN_MINUTES;
    wifi->setConfig(cfg);
    wifiPtr = wifi.get();
    testCore->addComponent(std::move(wifi));
    testCore->begin();
    runFor(1000);

    HAL::WiFiImpl::setConnectedForTest(true);
    runFor(3000);
    TEST_ASSERT_TRUE(wifiPtr->isSTAConnected());
    HAL::WiFiImpl::setConnectedForTest(false);

    runFor(TEN_MINUTES + 20000);
    TEST_ASSERT_TRUE_MESSAGE(apUp(), "the rescue AP did not open after the delay");
    const auto& st = HAL::WiFiImpl::stubWifiState();
    const unsigned before = st.connectCalls;
    runFor(120000);
    TEST_ASSERT_GREATER_THAN_UINT_MESSAGE(before, st.connectCalls, "no search beside the rescue AP");
    TEST_ASSERT_TRUE_MESSAGE(st.scanKeepsAPHeard, "a search beside the rescue AP did not keep it heard");
}

// The network comes back
// Given the rescue AP open, its searches keeping it heard
// When the network returns and the station connects
// Then the AP closes and the scan parameters in place before come back at
//   once, and stay so while connected: no outage, no connect() needed.
// Cheapest wrong change: restore only at the next connect(false) -> the
//   parameters still keep the AP heard after the AP closed.
void test_scan_parameters_come_back_when_the_network_returns(void) {
    openRescueAndSearch();
    const auto& st = HAL::WiFiImpl::stubWifiState();

    HAL::WiFiImpl::setConnectedForTest(true);
    const unsigned connects = st.connectCalls;
    runFor(90000);
    TEST_ASSERT_FALSE_MESSAGE(apUp(), "the rescue AP stayed open with the network back");
    TEST_ASSERT_TRUE(wifiPtr->isSTAConnected());
    TEST_ASSERT_FALSE_MESSAGE(st.scanKeepsAPHeard,
                              "the scan parameters still keep the closed AP heard");

    runFor(TEN_MINUTES);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(connects, st.connectCalls, "a connect() while connected");
    TEST_ASSERT_FALSE(st.scanKeepsAPHeard);
}

// A permanent AP takes the rescue AP over
// Given the rescue AP open, its searches keeping it heard
// When the permanent AP is turned on (enableAP)
// Then the scan parameters in place before come back, as when the rescue
//   AP closes.
// Cheapest wrong change: the takeover only clears the rescue flag -> the
//   parameters still keep the AP heard.
void test_scan_parameters_come_back_when_the_permanent_ap_takes_over(void) {
    openRescueAndSearch();
    const auto& st = HAL::WiFiImpl::stubWifiState();

    wifiPtr->enableAP("Rescue", "rescuepw1", true);
    TEST_ASSERT_FALSE_MESSAGE(st.scanKeepsAPHeard,
                              "the scan parameters still keep the rescue AP heard after the takeover");
    runFor(2000);
    TEST_ASSERT_FALSE_MESSAGE(st.scanKeepsAPHeard,
                              "the scan parameters still keep the rescue AP heard after the takeover");
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_scan_parameters_come_back_when_the_network_returns);
    RUN_TEST(test_scan_parameters_come_back_when_the_permanent_ap_takes_over);
    return UNITY_END();
}

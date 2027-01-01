// When the device looks for its lost network while the rescue AP is open
// with nobody on it (#555). A client joining the AP during a search is
// often turned away on an ESP32-C3, never between two searches: the
// searches beside the AP are rare, within the 3 minutes allowed for the
// network to be found back.
//
// Driven on the WiFi stub with the stub's clock, one second a loop(). A
// search is a station attempt: a connect() for "Net".

#include <unity.h>
#include <DomoticsCore/Core.h>
#include <DomoticsCore/Wifi.h>

#include <cstdio>
#include <memory>
#include <vector>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

static constexpr uint32_t TEN_MINUTES = 600000;

static Core* testCore = nullptr;
static WifiComponent* wifiPtr = nullptr;

void setUp(void) {
    HAL::Platform::setMillisForTest(0);
    HAL::Platform::resetFreeHeapForTest();
    HAL::Platform::resetRestartCountForTest();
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
    HAL::Platform::resetRestartCountForTest();
}

static void step() {
    HAL::Platform::advanceMillisForTest(1000);
    testCore->loop();
}

static bool apUp() {
    return HAL::WiFiImpl::stubWifiState().apActive && wifiPtr->isAPMode();
}

// A device on "Net" with the rescue AP set up (delay 10 min) that loses its
// network, stepped until the AP is up. Returns the seconds of outage it took.
static int openRescue() {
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
    step();
    HAL::WiFiImpl::setConnectedForTest(true);
    for (int i = 0; i < 3; ++i) step();
    TEST_ASSERT_TRUE(wifiPtr->isSTAConnected());
    HAL::WiFiImpl::setConnectedForTest(false);
    HAL::WiFiImpl::setAPStationCountForTest(0);
    int s = 0;
    while (!apUp() && s < 700) { step(); ++s; }
    TEST_ASSERT_TRUE_MESSAGE(apUp(), "the rescue AP did not open after the delay");
    return s;
}

// Given the rescue AP open with nobody on it and the network gone
// When 30 minutes pass
// Then the first search comes within a minute of the opening, the next
//   ones 150 s apart (at least 150, at most 151 on this one-second clock),
//   and the radio searches (from a connect() to its stop at the timeout)
//   at most 16 s of every 150 s: about 11 % of the time, against 27 % with
//   one search a minute.
// Cheapest wrong change: keep one search a minute -> two searches 60 s
// apart.
void test_searches_beside_the_rescue_ap_are_150_s_apart(void) {
    openRescue();
    const auto& st = HAL::WiFiImpl::stubWifiState();
    unsigned connects = st.connectCalls;
    unsigned disconnects = st.disconnectCalls;
    std::vector<int> at;
    int searching = 0;
    bool inSearch = false;
    for (int s = 1; s <= 1800; ++s) {
        step();
        TEST_ASSERT_TRUE(apUp());
        if (st.disconnectCalls != disconnects) { disconnects = st.disconnectCalls; inSearch = false; }
        if (st.connectCalls != connects) {
            TEST_ASSERT_EQUAL_UINT(connects + 1, st.connectCalls);
            connects = st.connectCalls;
            TEST_ASSERT_EQUAL_STRING("Net", st.lastConnectSSID.c_str());
            TEST_ASSERT_TRUE(st.lastConnectKeptAPHeard);
            at.push_back(s);
            inSearch = true;
        }
        if (inSearch) ++searching;
    }
    TEST_ASSERT_TRUE_MESSAGE(at.size() >= 2, "the device stopped looking for its network");
    char msg[80];
    snprintf(msg, sizeof msg, "the first search %d s after the AP opened", at[0]);
    TEST_ASSERT_TRUE_MESSAGE(at[0] <= 60, msg);
    for (size_t i = 1; i < at.size(); ++i) {
        snprintf(msg, sizeof msg, "two searches %d s apart beside the rescue AP", at[i] - at[i - 1]);
        TEST_ASSERT_TRUE_MESSAGE(at[i] - at[i - 1] >= 150 && at[i] - at[i - 1] <= 151, msg);
    }
    TEST_ASSERT_TRUE_MESSAGE(1800 - at.back() <= 151, "no search in the last 150 s");
    snprintf(msg, sizeof msg, "searching %d s of 1800 beside the rescue AP", searching);
    TEST_ASSERT_TRUE_MESSAGE(searching * 150 <= 16 * 1800 + 16 * 150, msg);
    TEST_ASSERT_EQUAL_UINT(0, HAL::Platform::restartCountForTest);
}

// Given the rescue AP open with nobody on it
// When the network returns at any second of the first 20 minutes
// Then the device joins it and closes the AP within 3 minutes.
// The stub answers only a connect() made after the return.
// Cheapest wrong change: a period over about 3 minutes -> the AP still
// open 180 s after a return.
void test_the_network_found_back_within_3_minutes_whenever_it_returns(void) {
    for (int ret = 0; ret < 1200; ret += 37) {
        if (testCore) tearDown();
        setUp();
        openRescue();
        const auto& st = HAL::WiFiImpl::stubWifiState();
        for (int s = 0; s < ret; ++s) step();
        const unsigned connects = st.connectCalls;
        int s = 0;
        for (; s < 180 && apUp(); ++s) {
            step();
            if (st.connectCalls != connects) HAL::WiFiImpl::setConnectedForTest(true);
        }
        char msg[96];
        snprintf(msg, sizeof msg, "the rescue AP still open %d s after the network came back at %d s", s, ret);
        TEST_ASSERT_FALSE_MESSAGE(apUp(), msg);
        TEST_ASSERT_TRUE(wifiPtr->isSTAConnected());
    }
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_searches_beside_the_rescue_ap_are_150_s_apart);
    RUN_TEST(test_the_network_found_back_within_3_minutes_whenever_it_returns);
    return UNITY_END();
}

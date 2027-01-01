// How often the device looks for its lost network while its rescue access
// point is open. A client joining the AP fails only while the device
// searches (the radio then leaves the AP's channel), so beside the AP the
// searches are rarer: 3 or 4 in ten minutes, never more than 3 minutes
// apart, and a returning network is still joined within 3 minutes.
//
// Driven on the WiFi stub with the stub's clock, one second a loop(), as
// test_wifi_rescue_ap does. A search is a station attempt: a connect()
// for the configured network.

#include <unity.h>
#include <DomoticsCore/Core.h>
#include <DomoticsCore/Wifi.h>

#include <cstdio>
#include <memory>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

using HAL::WiFiHAL::Mode;

static constexpr uint32_t TEN_MINUTES = 600000;
static constexpr int THREE_MINUTES_S = 180;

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
    HAL::WiFiImpl::resetScanForTest();
    HAL::Platform::resetMillisForTest();
    HAL::Platform::resetFreeHeapForTest();
    HAL::Platform::resetRestartCountForTest();
}

static void step() {
    HAL::Platform::advanceMillisForTest(1000);
    testCore->loop();
}

static void runFor(uint32_t ms) {
    for (uint32_t t = 0; t < ms; t += 1000) step();
}

static bool apUp() {
    return HAL::WiFiImpl::stubWifiState().apActive && wifiPtr->isAPMode();
}

// A device with "Net"/"pw", the rescue AP "Rescue"/"rescuepw1" after a
// 10 minute delay, enableAP off. Its network is joined, then lost; the
// loop then runs second by second until the rescue AP opens, nobody on
// it. On return the AP has opened in the last loop().
static void openRescueNow() {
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
    runFor(3000);
    TEST_ASSERT_TRUE(wifiPtr->isSTAConnected());
    HAL::WiFiImpl::setConnectedForTest(false);
    HAL::WiFiImpl::setAPStationCountForTest(0);

    int waited = 0;
    while (!apUp() && waited < 660) {
        step();
        ++waited;
    }
    TEST_ASSERT_TRUE_MESSAGE(apUp(), "the rescue AP did not open after the delay");
}

// Searches are rarer
// Given the rescue access point open with nobody on it and the network
//   still gone
// When ten minutes pass
// Then the device has looked for its network 3 or 4 times, and never
//   waited more than 3 minutes between two searches.
// Clauses:
// - AP open, nobody on it: the window starts at the loop() the AP opened
//   in, station count 0, and the AP stays up at every second
// - network still gone: the stub's station never connects
// - ten minutes: 600 loop() calls of one second
// - looked for its network: a connect() for "Net", counted one by one
// - 3 or 4 times: the count is at least 3 (it keeps looking) and at most 4
//   (the search every minute of today gives about 10)
// - never more than 3 minutes between two: each search comes within 180 s
//   of the one before it (the first one within 180 s of the AP opening),
//   and after the window the next one still comes within 180 s of the last
// Cheapest wrong change: stop searching beside the AP -> fewer than 3;
// keep today's minute -> more than 4; space them 5 minutes -> a 300 s wait.
void test_rescue_searches_three_or_four_times_in_ten_minutes(void) {
    openRescueNow();
    const auto& st = HAL::WiFiImpl::stubWifiState();
    const unsigned stopBefore = st.stopAPCalls;

    unsigned connects = st.connectCalls;
    int lastAt = 0;               // the AP opened at 0
    unsigned searches = 0;
    char msg[96];
    for (int s = 1; s <= 600; ++s) {
        step();
        TEST_ASSERT_TRUE_MESSAGE(apUp(), "the rescue AP closed while the network was gone");
        if (st.connectCalls != connects) {
            searches += st.connectCalls - connects;
            connects = st.connectCalls;
            TEST_ASSERT_EQUAL_STRING("Net", st.lastConnectSSID.c_str());
            snprintf(msg, sizeof msg, "the device waited %d s for a search beside the rescue AP", s - lastAt);
            TEST_ASSERT_TRUE_MESSAGE(s - lastAt <= THREE_MINUTES_S, msg);
            lastAt = s;
        }
    }
    snprintf(msg, sizeof msg, "%u searches in ten minutes beside the rescue AP, 3 or 4 expected", searches);
    TEST_ASSERT_TRUE_MESSAGE(searches >= 3 && searches <= 4, msg);

    // The wait running at the end of the window is a wait between two
    // searches too: the next one comes within 3 minutes of the last.
    int s = 600;
    while (st.connectCalls == connects && s - lastAt <= THREE_MINUTES_S) {
        step();
        ++s;
    }
    snprintf(msg, sizeof msg, "no search %d s after the last one beside the rescue AP", s - lastAt);
    TEST_ASSERT_TRUE_MESSAGE(st.connectCalls != connects, msg);
    TEST_ASSERT_EQUAL_STRING("Net", st.lastConnectSSID.c_str());
    TEST_ASSERT_EQUAL_UINT(stopBefore, st.stopAPCalls);
    TEST_ASSERT_EQUAL_UINT(0, HAL::Platform::restartCountForTest);
}

// The network comes back
// Given the rescue access point open with nobody on it
// When the network returns
// Then the device joins it alone within 3 minutes and closes the access
//   point.
// Clauses:
// - AP open, nobody on it: station count 0; a search beside the AP has
//   just failed and been ended, the worst moment for a return (the whole
//   wait to the next search is still ahead)
// - the network returns: from that moment the next connect() for "Net"
//   succeeds. The stub has no radio and counts its flag as joined
//   whether or not a connect() came, so the flag is set only in the loop
//   the device's own connect() for "Net" came in: no search, no join
// - joins it alone: only loop() runs; a connect() for "Net" comes from the
//   device itself, and the AP stays up until it does; no reboot
// - within 3 minutes: that connect() comes at most 180 s after the
//   return, and the AP is closed within those 180 s too
// - closes the AP: the AP no longer up, the mode Station, the station
//   connected.
// Cheapest wrong change: stop searching once the AP is open -> no
// connect() for "Net" within 180 s, the test fails there.
void test_rescue_joins_a_returning_network_within_three_minutes(void) {
    openRescueNow();
    const auto& st = HAL::WiFiImpl::stubWifiState();

    unsigned connects = st.connectCalls;
    int waited = 0;
    while (st.connectCalls == connects && waited < 240) {
        step();
        ++waited;
    }
    TEST_ASSERT_GREATER_THAN_UINT_MESSAGE(connects, st.connectCalls, "no search beside the rescue AP");
    const unsigned disconnects = st.disconnectCalls;
    waited = 0;
    while (st.disconnectCalls == disconnects && waited < 30) {
        step();
        ++waited;
    }
    TEST_ASSERT_TRUE_MESSAGE(apUp(), "the rescue AP closed while the network was gone");

    // The network returns now: the device must look for it by itself
    // within 3 minutes.
    connects = st.connectCalls;
    int s = 0;
    while (st.connectCalls == connects && s < THREE_MINUTES_S) {
        TEST_ASSERT_TRUE_MESSAGE(apUp(), "the rescue AP closed before the device joined the network");
        step();
        ++s;
    }
    char msg[96];
    snprintf(msg, sizeof msg, "no search for the returned network %d s after it came back", s);
    TEST_ASSERT_TRUE_MESSAGE(st.connectCalls != connects, msg);
    TEST_ASSERT_EQUAL_STRING("Net", st.lastConnectSSID.c_str());

    // That search finds the network: the station is connected from here.
    HAL::WiFiImpl::setConnectedForTest(true);
    while (apUp() && s < THREE_MINUTES_S) {
        step();
        ++s;
    }
    TEST_ASSERT_FALSE_MESSAGE(apUp(), "the rescue AP still open 3 minutes after the network came back");
    TEST_ASSERT_TRUE(wifiPtr->isSTAConnected());
    TEST_ASSERT_EQUAL_INT((int)Mode::Station, (int)HAL::WiFiHAL::getMode());
    TEST_ASSERT_EQUAL_UINT(0, HAL::Platform::restartCountForTest);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_rescue_searches_three_or_four_times_in_ten_minutes);
    RUN_TEST(test_rescue_joins_a_returning_network_within_three_minutes);
    return UNITY_END();
}

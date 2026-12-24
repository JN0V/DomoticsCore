// A network saved from the WiFi page on a device that has been running a
// long time: the save's attempt is told from the one before it whatever
// the clock reads, after 25 days and after the clock starts again past
// 49.7 days. The clock is set by hand (setMillisForTest), as a device's
// 32-bit millis() would read it; the save goes through the page as a
// person sends it.

#include <unity.h>
#include <DomoticsCore/Core.h>
#include <DomoticsCore/Wifi.h>
#include <DomoticsCore/WifiWebUI.h>

#include <map>
#include <memory>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;
using namespace DomoticsCore::Components::WebUI;

static constexpr unsigned long DAY_MS = 86400000UL;
// One full turn of a device's 32-bit millis(): about 49.7 days.
static constexpr unsigned long CLOCK_TURN_MS = 4294967296UL;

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

// A device on "Home", connected by its attempt at start (clock 0).
static void buildConnectedDevice() {
    HAL::WiFiImpl::setConnectedForTest(true);
    testCore = new Core();
    auto wifi = std::make_unique<WifiComponent>("Home", "home-pass");
    wifiPtr = wifi.get();
    testCore->addComponent(std::move(wifi));
    testCore->begin();
    HAL::Platform::advanceMillisForTest(1000);
    testCore->loop();
    TEST_ASSERT_FALSE_MESSAGE(wifiPtr->isConnectionInProgress(), "the start's attempt did not end connected");
    page = new WifiWebUI(wifiPtr);
}

static String saveCafe() {
    std::map<String, String> params;
    params["field"] = "save";
    params["value"] = "{\"ssid\":\"Cafe\",\"sta_password\":\"cafe-pass\",\"wifi_enabled\":true}";
    return page->handleWebUIRequest("wifi_settings", "/api/wifi", "POST", params);
}

// Saves Cafe at the clock as it reads now, and runs loop() every 10 ms
// for up to 3 s or until an attempt starts.
static void saveCafeAndWaitForAnAttempt() {
    const auto& st = HAL::WiFiImpl::stubWifiState();
    const unsigned callsBefore = st.connectCalls;
    const unsigned long savedAt = HAL::Platform::getMillis();
    String r = saveCafe();
    TEST_ASSERT_TRUE_MESSAGE(r.indexOf("\"success\":true") >= 0, r.c_str());
    while (HAL::Platform::getMillis() - savedAt < 3000 && st.connectCalls == callsBefore) {
        HAL::Platform::advanceMillisForTest(10);
        testCore->loop();
    }
    TEST_ASSERT_TRUE_MESSAGE(st.connectCalls > callsBefore, "Cafe was not tried within 3 s of the save");
    TEST_ASSERT_EQUAL_STRING("Cafe", st.lastConnectSSID.c_str());
    TEST_ASSERT_EQUAL_STRING("cafe-pass", st.lastConnectPassword.c_str());
}

// After 25 days
// Given a device connected for 25 days (its one attempt at clock 0, the
//   clock now at 25 days: more than half a turn of a 32-bit millis()),
// When a person saves another network (Cafe) from the WiFi page,
// Then the device tries that network within a few seconds.
// Clauses:
//   - connected 25 days: connected at start, clock set to 25 days, no
//     attempt in between (setup);
//   - tried at all: connectCalls grows within 3 s;
//   - that network: the attempt's name is Cafe;
//   - with its settings: the attempt's password is cafe-pass;
//   - within a few seconds: the wait stops at 3 s after the save.
// Cheapest wrong change: trying again the network it is on, or any attempt
// after 3 s: the name and the 3 s bound refuse both.
void test_a_save_after_25_days_is_tried(void) {
    buildConnectedDevice();
    HAL::Platform::setMillisForTest(25 * DAY_MS);
    testCore->loop();
    TEST_ASSERT_TRUE(wifiPtr->isSTAConnected());
    saveCafeAndWaitForAnAttempt();
}

// After the clock starts again
// Given a device whose clock went past 49.7 days since its start: it lost
//   its network a minute before the turn of its 32-bit millis(), made a
//   reconnection attempt to Home there (about 49.7 days) and connected
//   again; its clock then started again from 0 and now reads 30 days,
// When a person saves another network (Cafe) from the WiFi page,
// Then the device tries it as well, within a few seconds.
// Clauses:
//   - the clock went past 49.7 days, with the last attempt late in the
//     turn: the station is cut at CLOCK_TURN_MS - 60000, loop() runs
//     until a reconnection to Home starts (checked: name Home, clock in
//     the last minute of the turn), it connects again (checked), then the
//     clock reads 30 days, as a device's millis() does after the turn
//     (setup). The save is then more than 24.9 days after the attempt,
//     so neither a plain comparison of the two times nor a 32-bit signed
//     difference tells the attempt is older than the save;
//   - tried: connectCalls grows within 3 s;
//   - that network, its settings: name Cafe, password cafe-pass.
// Cheapest wrong change: comparing the save's time and the attempt's as
// plain numbers (or widened to 64 bits): the attempt at about 49.7 days
// reads as newer than the save at 30 days, Cafe is never tried and the
// count stays.
void test_a_save_after_the_clock_starts_again_is_tried(void) {
    buildConnectedDevice();
    const auto& st = HAL::WiFiImpl::stubWifiState();

    const unsigned long cutAt = CLOCK_TURN_MS - 60000;
    HAL::Platform::setMillisForTest(cutAt);
    testCore->loop();
    TEST_ASSERT_TRUE(wifiPtr->isSTAConnected());

    // The station lost: a reconnection to Home starts in the last minute
    // before the turn.
    HAL::WiFiImpl::setConnectedForTest(false);
    const unsigned callsBefore = st.connectCalls;
    while (HAL::Platform::getMillis() - cutAt < 20000 && st.connectCalls == callsBefore) {
        HAL::Platform::advanceMillisForTest(100);
        testCore->loop();
    }
    TEST_ASSERT_TRUE_MESSAGE(st.connectCalls > callsBefore, "no reconnection started before the turn");
    TEST_ASSERT_EQUAL_STRING("Home", st.lastConnectSSID.c_str());
    TEST_ASSERT_TRUE(HAL::Platform::getMillis() < CLOCK_TURN_MS);

    // It connects again before the turn.
    HAL::WiFiImpl::setConnectedForTest(true);
    for (int i = 0; i < 10 && wifiPtr->isConnectionInProgress(); ++i) {
        HAL::Platform::advanceMillisForTest(1000);
        testCore->loop();
    }
    TEST_ASSERT_FALSE_MESSAGE(wifiPtr->isConnectionInProgress(), "the reconnection did not end connected");
    TEST_ASSERT_TRUE(HAL::Platform::getMillis() < CLOCK_TURN_MS);

    // The clock starts again: it now reads 30 days (49.7 days + 30 days).
    HAL::Platform::setMillisForTest(30 * DAY_MS);
    testCore->loop();
    TEST_ASSERT_TRUE(wifiPtr->isSTAConnected());
    saveCafeAndWaitForAnAttempt();
}

// An attempt already made with the saved settings (kept as today, here on
// a clock at 25 days and at 0)
// Given a connection attempt started after the save, with the saved
//   settings (the rescue AP open with a phone on it: the save's mode
//   update starts the attempt on NewNet at once, beside the AP),
// When the save is applied (1 s after the save, then on),
// Then that attempt goes on and no second one starts.
// Clauses:
//   - an attempt after the save, with its settings: one more connect, on
//     NewNet with newpass12, before the save is applied (setup, checked);
//   - that attempt goes on: still in progress after the apply, and the
//     station never left (disconnect count unchanged);
//   - no second one: connect count still one more, 5 s after the save.
// Cheapest wrong change: applying the save as if nothing had started,
// which leaves and starts again: the disconnect and connect counts grow.
static void checkTheSavesOwnAttemptGoesOn(unsigned long startClock) {
    HAL::Platform::setMillisForTest(startClock);
    testCore = new Core();
    auto wifi = std::make_unique<WifiComponent>("Net", "pw");
    WifiConfig cfg = wifi->getConfig();
    cfg.apSSID = "Rescue";
    cfg.apPassword = "rescuepw1";
    cfg.rescueAPDelay = 60000;
    wifi->setConfig(cfg);
    wifiPtr = wifi.get();
    testCore->addComponent(std::move(wifi));
    testCore->begin();
    auto runFor = [](unsigned long ms) {
        for (unsigned long t = 0; t < ms; t += 1000) {
            HAL::Platform::advanceMillisForTest(1000);
            testCore->loop();
        }
    };
    runFor(80000);
    TEST_ASSERT_TRUE_MESSAGE(wifiPtr->isRescueAPOpen(), "the rescue AP did not open");
    HAL::WiFiImpl::setAPStationCountForTest(1);
    runFor(20000);                                  // the attempt under way ends
    TEST_ASSERT_FALSE(wifiPtr->isConnectionInProgress());

    const auto& st = HAL::WiFiImpl::stubWifiState();
    const unsigned connectBefore = st.connectCalls;
    page = new WifiWebUI(wifiPtr);
    std::map<String, String> params;
    params["field"] = "save";
    params["value"] = "{\"ssid\":\"NewNet\",\"sta_password\":\"newpass12\",\"wifi_enabled\":true}";
    String r = page->handleWebUIRequest("wifi_settings", "/api/wifi", "POST", params);
    TEST_ASSERT_TRUE_MESSAGE(r.indexOf("\"success\":true") >= 0, r.c_str());

    runFor(1000);                                   // the save's mode update: its attempt
    TEST_ASSERT_EQUAL_UINT(connectBefore + 1, st.connectCalls);
    TEST_ASSERT_EQUAL_STRING("NewNet", st.lastConnectSSID.c_str());
    TEST_ASSERT_EQUAL_STRING("newpass12", st.lastConnectPassword.c_str());
    const unsigned disconnectBefore = st.disconnectCalls + st.disconnectAndOffCalls;

    runFor(4000);                                   // the save applied, and after
    TEST_ASSERT_EQUAL_UINT_MESSAGE(connectBefore + 1, st.connectCalls, "a second attempt started");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(disconnectBefore, st.disconnectCalls + st.disconnectAndOffCalls,
                                   "the save's own attempt was cut");
    TEST_ASSERT_TRUE_MESSAGE(wifiPtr->isConnectionInProgress(), "the save's own attempt did not go on");
    TEST_ASSERT_FALSE(wifiPtr->isSTASettingsApplyPending());
}

void test_an_attempt_already_on_the_saved_settings_goes_on(void) {
    checkTheSavesOwnAttemptGoesOn(25 * DAY_MS);
    tearDown();
    setUp();
    checkTheSavesOwnAttemptGoesOn(0);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_a_save_after_25_days_is_tried);
    RUN_TEST(test_a_save_after_the_clock_starts_again_is_tried);
    RUN_TEST(test_an_attempt_already_on_the_saved_settings_goes_on);
    return UNITY_END();
}

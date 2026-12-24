// A save that moves the device to another network is answered first.
//
// On a board the page's request is answered after the handler returns,
// while loop() keeps running: a loop that leaves the network at once cuts
// the answer off, and the page shows an error for a save that worked.
// These tests send one Save of the card through
// WifiWebUI::handleWebUIRequest() (field "save", a JSON object) and run
// the component's loop() through Core::loop() on the stub clock. The
// handler's return is the answer, sent; the device "leaves" its network
// at a disconnect() or disconnectAndOff() call, or at a connect() to the
// other network, read from the WiFi stub's record.
//
// The radio is modelled as a board acts: once the device has left its
// network, the station reads as not connected.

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

static constexpr uint32_t ONE_WAY_MS = 200;     // the slow link, each way
static constexpr uint32_t TRY_WITHIN_MS = 3000; // "tries network B within 3 seconds"

struct Attempt {
    String ssid;
    String password;
    unsigned long at;
};

static Core* testCore = nullptr;
static WifiComponent* wifiPtr = nullptr;
static WifiWebUI* page = nullptr;
static std::vector<WifiConfig> saves;
static std::vector<Attempt> attempts;
static unsigned int seenCalls = 0;
static unsigned int seenLeaves = 0;

static void captureSave(const WifiConfig& cfg) { saves.push_back(cfg); }

void setUp(void) {
    HAL::Platform::setMillisForTest(0);
    HAL::Platform::resetFreeHeapForTest();
    HAL::Platform::resetRestartCountForTest();
    HAL::WiFiImpl::resetWifiStateForTest();
    HAL::WiFiImpl::setStartAPResultForTest(true);
    saves.clear();
    attempts.clear();
    seenCalls = 0;
    seenLeaves = 0;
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
    HAL::Platform::resetRestartCountForTest();
}

static unsigned int leaveCount() {
    const auto& st = HAL::WiFiImpl::stubWifiState();
    return st.disconnectCalls + st.disconnectAndOffCalls;
}

// The radio: a device that left its network reads as not connected.
static void modelRadio() {
    if (leaveCount() != seenLeaves) {
        seenLeaves = leaveCount();
        HAL::WiFiImpl::setConnectedForTest(false);
    }
}

static void noteAttempt() {
    const auto& st = HAL::WiFiImpl::stubWifiState();
    if (st.connectCalls != seenCalls) {
        seenCalls = st.connectCalls;
        attempts.push_back({st.lastConnectSSID, st.lastConnectPassword, HAL::Platform::getMillis()});
    }
}

// Built as the page's device: `ssid` / `password` (empty: its own access
// point only), the network answering or not, one loop run; the page on it.
static void buildDevice(const char* ssid, const char* password, bool networkUp) {
    HAL::WiFiImpl::setConnectedForTest(networkUp);
    testCore = new Core();
    auto wifi = std::make_unique<WifiComponent>(ssid, password);
    wifi->setConfigSaveCallback(captureSave);
    wifiPtr = wifi.get();
    testCore->addComponent(std::move(wifi));
    testCore->begin();
    HAL::Platform::advanceMillisForTest(1000);
    testCore->loop();
    page = new WifiWebUI(wifiPtr);
    page->setConfigSaveCallback(captureSave);
    seenCalls = HAL::WiFiImpl::stubWifiState().connectCalls;
    seenLeaves = leaveCount();
    attempts.clear();
    saves.clear();
}

// One loop, `step` ms after the last.
static void loopOnce(uint32_t step) {
    modelRadio();
    HAL::Platform::advanceMillisForTest(step);
    testCore->loop();
    modelRadio();
    noteAttempt();
}

static void runFor(uint32_t ms, uint32_t step = 100) {
    for (uint32_t t = 0; t < ms; t += step) loopOnce(step);
}

// One Save of the card, as the page sends it.
static String save(const String& json) {
    std::map<String, String> params;
    params["field"] = "save";
    params["value"] = json;
    String r = page->handleWebUIRequest("wifi_settings", "/api/wifi", "POST", params);
    noteAttempt();
    return r;
}

static bool accepted(const String& r) { return r.indexOf("\"success\":true") >= 0; }

static const Attempt* findAttempt(const char* ssid, const char* password) {
    for (const auto& a : attempts) {
        if (a.ssid == ssid && a.password == password) return &a;
    }
    return nullptr;
}

// Answer first (also Not held back)
// Given a device on Home (home-pass), connected, its page open through Home,
// When a person saves Cafe with cafe-pass in the WiFi card, one save,
// Then the page receives the answer to that save before the device leaves
//   Home, and the device then joins Cafe; with nothing more done, it
//   tries Cafe within 3 seconds of the save.
// Clauses:
//   Given on Home, connected: buildDevice with the network answering.
//   the answer received: the save returns "success":true.
//   before the device leaves Home: at the handler's return and at the loop
//     that runs right after it (10 ms on, as a board's loop runs while the
//     answer is sent), no disconnect and no connect, the station still
//     reads connected.
//   then joins Cafe: an attempt with Cafe and cafe-pass, and Cafe with
//     cafe-pass is what is stored.
//   within 3 seconds: that attempt's time is at most 3000 ms after the save.
// Cheapest wrong change: none of leaving at the first loop (today), never
// trying Cafe, or trying it later than 3 s passes.
void test_a_save_is_answered_before_the_device_leaves_its_network(void) {
    buildDevice("Home", "home-pass", true);
    const auto& st = HAL::WiFiImpl::stubWifiState();
    const unsigned leavesBefore = leaveCount();
    const unsigned callsBefore = st.connectCalls;
    const unsigned long savedAt = HAL::Platform::getMillis();

    String r = save("{\"ssid\":\"Cafe\",\"sta_password\":\"cafe-pass\"}");
    TEST_ASSERT_TRUE_MESSAGE(accepted(r), r.c_str());
    TEST_ASSERT_EQUAL_UINT_MESSAGE(leavesBefore, leaveCount(), "the device left Home before answering");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(callsBefore, st.connectCalls, "the device tried Cafe before answering");

    loopOnce(10);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(leavesBefore, leaveCount(),
                                   "the device left Home at the loop right after the save, while its answer was on its way");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(callsBefore, st.connectCalls,
                                   "the device tried Cafe at the loop right after the save, while its answer was on its way");
    TEST_ASSERT_TRUE(wifiPtr->isSTAConnected());

    runFor(TRY_WITHIN_MS - 10);
    const Attempt* cafe = findAttempt("Cafe", "cafe-pass");
    TEST_ASSERT_NOT_NULL_MESSAGE(cafe, "Cafe with cafe-pass was not tried within 3 seconds of the save");
    TEST_ASSERT_TRUE(cafe->at - savedAt <= TRY_WITHIN_MS);
    TEST_ASSERT_FALSE(saves.empty());
    TEST_ASSERT_EQUAL_STRING("Cafe", saves.back().ssid.c_str());
    TEST_ASSERT_EQUAL_STRING("cafe-pass", saves.back().password.c_str());
}

// Slow link (also Not held back)
// Given the same page on a link that takes 200 ms each way,
// When the person saves Cafe with cafe-pass,
// Then the answer still arrives before the device leaves Home, and Cafe
//   is tried within 3 seconds of the save.
// Clauses:
//   Given 200 ms each way: the answer leaves at the handler's return and
//     reaches the page 200 ms later (one way; the scenario asks nothing
//     of the way back). The device stays on Home until it has arrived:
//     loops every 10 ms, none before 200 ms after the save leaves or
//     tries Cafe (the last checked at 190 ms).
//   the answer arrives: the save returns "success":true.
//   tries Cafe within 3 s: an attempt with Cafe and cafe-pass, at most
//     3000 ms after the save.
// Cheapest wrong change: leaving at the first loop (today), or after a
// one-loop wait of 100 ms, leaves before the answer arrives and fails; a
// wait past 3 s fails the attempt's time.
void test_on_a_slow_link_the_answer_arrives_before_the_device_leaves(void) {
    buildDevice("Home", "home-pass", true);
    const auto& st = HAL::WiFiImpl::stubWifiState();
    const unsigned leavesBefore = leaveCount();
    const unsigned callsBefore = st.connectCalls;
    const unsigned long savedAt = HAL::Platform::getMillis();

    String r = save("{\"ssid\":\"Cafe\",\"sta_password\":\"cafe-pass\"}");
    TEST_ASSERT_TRUE_MESSAGE(accepted(r), r.c_str());

    while (HAL::Platform::getMillis() - savedAt + 10 < ONE_WAY_MS) {
        loopOnce(10);
        TEST_ASSERT_EQUAL_UINT_MESSAGE(leavesBefore, leaveCount(),
                                       "the device left Home before its answer crossed the 200 ms link");
        TEST_ASSERT_EQUAL_UINT_MESSAGE(callsBefore, st.connectCalls,
                                       "the device tried Cafe before its answer crossed the 200 ms link");
    }

    while (HAL::Platform::getMillis() - savedAt < TRY_WITHIN_MS) loopOnce(10);
    const Attempt* cafe = findAttempt("Cafe", "cafe-pass");
    TEST_ASSERT_NOT_NULL_MESSAGE(cafe, "Cafe with cafe-pass was not tried within 3 seconds of the save");
    TEST_ASSERT_TRUE(cafe->at - savedAt <= TRY_WITHIN_MS);
}

// Own access point (kept as today)
// Given a page open through the device's own access point (no network
//   set, its AP up, a phone on it),
// When Cafe with cafe-pass is saved with "Connect to Network" ticked,
// Then the page is answered and the access point stays up.
// Clauses:
//   Given the AP up: asserted up before the save; a phone on it:
//     setAPStationCountForTest(1).
//   the page is answered: the save returns "success":true.
//   the AP stays up: at every loop for 5 s the stub's AP is active, the
//     component reports it enabled, no stopAP call, and no restart.
// Cheapest wrong change: a change that stops the AP to move the station,
// or restarts the device, fails the per-loop check.
void test_a_save_through_the_own_access_point_keeps_it_up(void) {
    buildDevice("", "", false);
    const auto& st = HAL::WiFiImpl::stubWifiState();
    TEST_ASSERT_TRUE_MESSAGE(st.apActive && wifiPtr->isAPEnabled(), "the fixture: the device's AP is not up");
    HAL::WiFiImpl::setAPStationCountForTest(1);
    const unsigned stopsBefore = st.stopAPCalls;

    String r = save("{\"ssid\":\"Cafe\",\"sta_password\":\"cafe-pass\",\"wifi_enabled\":true}");
    TEST_ASSERT_TRUE_MESSAGE(accepted(r), r.c_str());

    for (int i = 0; i < 50; ++i) {
        loopOnce(100);
        TEST_ASSERT_TRUE_MESSAGE(st.apActive, "the access point went down after the save");
        TEST_ASSERT_TRUE(wifiPtr->isAPEnabled());
        TEST_ASSERT_EQUAL_UINT_MESSAGE(stopsBefore, st.stopAPCalls, "the access point was stopped after the save");
        TEST_ASSERT_EQUAL_UINT(0, HAL::Platform::restartCountForTest);
    }
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_a_save_is_answered_before_the_device_leaves_its_network);
    RUN_TEST(test_on_a_slow_link_the_answer_arrives_before_the_device_leaves);
    RUN_TEST(test_a_save_through_the_own_access_point_keeps_it_up);
    return UNITY_END();
}

// A network name or password saved from the WiFi page, with no tick.
//
// The page sends one Save of the card as one request (field "save", a JSON
// object of the fields the person changed, #465); the name or the password
// sent alone is refused (half a save). These tests send them so, through
// WifiWebUI::handleWebUIRequest(), and run the component's loop() through
// Core::loop() on the stub clock, 100 ms a loop. What the device tries is
// read from the WiFi stub's record of connect() (connectCalls,
// lastConnectSSID, lastConnectPassword), each new attempt noted with its
// time. What is stored is the configuration handed to the save callback,
// set on the component and on the page as the System setup does.
//
// The radio is modelled as a board would act: when the device leaves its
// network (a disconnect() or disconnectAndOff() call after the device is
// built), the station reads as not connected until a test says the
// network answers. So a change that tries the new network at once and a
// change that leaves the old one and lets the reconnect loop try the new
// one are both judged on the attempt and the stored network alone.

#include <unity.h>
#include <DomoticsCore/Core.h>
#include <DomoticsCore/Logger.h>
#include <DomoticsCore/Wifi.h>
#include <DomoticsCore/WifiWebUI.h>

#include <map>
#include <memory>
#include <utility>
#include <vector>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;
using namespace DomoticsCore::Components::WebUI;

static constexpr uint32_t TEN_MINUTES = 600000;
static constexpr uint32_t WINDOW_MS = 15000;   // the "within 15 seconds"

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
static std::vector<std::pair<String, String>> logLines;
static bool logHooked = false;
static LoggerCallbacks::CallbackId logId = 0;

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
    logLines.clear();
}

void tearDown(void) {
    if (logHooked) {
        LoggerCallbacks::removeCallback(logId);
        logHooked = false;
    }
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

// A device set to `ssid` / `password`, its AP set up for a rescue AP
// ("Rescue", "rescuepw1") after `rescueDelay` ms (0: off), the network
// answering or not, one loop run; the page built on it.
static void buildDevice(const char* ssid, const char* password, bool networkUp, uint32_t rescueDelay) {
    HAL::WiFiImpl::setConnectedForTest(networkUp);
    testCore = new Core();
    auto wifi = std::make_unique<WifiComponent>(ssid, password);
    WifiConfig cfg = wifi->getConfig();
    cfg.apSSID = "Rescue";
    cfg.apPassword = "rescuepw1";
    cfg.rescueAPDelay = rescueDelay;
    wifi->setConfig(cfg);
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

// Runs the loop for `ms`, `step` ms a loop, noting each new attempt.
static void runFor(uint32_t ms, uint32_t step = 100) {
    const auto& st = HAL::WiFiImpl::stubWifiState();
    for (uint32_t t = 0; t < ms; t += step) {
        modelRadio();
        HAL::Platform::advanceMillisForTest(step);
        testCore->loop();
        modelRadio();
        if (st.connectCalls != seenCalls) {
            seenCalls = st.connectCalls;
            attempts.push_back({st.lastConnectSSID, st.lastConnectPassword, HAL::Platform::getMillis()});
        }
    }
}

static String post(const String& field, const String& value) {
    std::map<String, String> params;
    params["field"] = field;
    params["value"] = value;
    String r = page->handleWebUIRequest("wifi_settings", "/api/wifi", "POST", params);
    const auto& st = HAL::WiFiImpl::stubWifiState();
    if (st.connectCalls != seenCalls) {
        seenCalls = st.connectCalls;
        attempts.push_back({st.lastConnectSSID, st.lastConnectPassword, HAL::Platform::getMillis()});
    }
    return r;
}

// One Save of the card, as the page sends it: the fields it changed, together.
static String save(const String& json) { return post("save", json); }

static const Attempt* findAttempt(const char* ssid, const char* password) {
    for (const auto& a : attempts) {
        if (a.ssid == ssid && a.password == password) return &a;
    }
    return nullptr;
}

// Name and password
// Given a device connected to Home (home-pass), Home answering throughout,
// When the name Cafe and the password cafe-pass are saved from the page,
//   in one save, no tick,
// Then within 15 seconds it tries Cafe with cafe-pass, with Home still up,
//   and Cafe with cafe-pass is what is stored.
// Clauses:
//   Given connected to Home: buildDevice with the network answering.
//   tries Cafe: an attempt noted with SSID Cafe (findAttempt not null).
//   with cafe-pass: that attempt's password is cafe-pass (same search).
//   within 15 s of the last field: attempts are noted in the 15 s window only.
//   with Home still up: Home is never taken away by the test; the device
//     may leave it (the issue settles it does), the radio model follows.
//   stored Cafe / cafe-pass: the last configuration handed to the save.
// Cheapest wrong change: store Cafe / cafe-pass without trying it: the
// attempt assertion fails; try it without storing: the save assertion fails.
void test_name_then_password_are_tried_and_stored(void) {
    buildDevice("Home", "home-pass", true, 0);

    save("{\"ssid\":\"Cafe\",\"sta_password\":\"cafe-pass\"}");
    runFor(WINDOW_MS);

    TEST_ASSERT_NOT_NULL_MESSAGE(findAttempt("Cafe", "cafe-pass"),
                                 "no attempt on Cafe with cafe-pass within 15 s of the save");
    TEST_ASSERT_FALSE_MESSAGE(saves.empty(), "nothing was handed over to be saved");
    TEST_ASSERT_EQUAL_STRING("Cafe", saves.back().ssid.c_str());
    TEST_ASSERT_EQUAL_STRING("cafe-pass", saves.back().password.c_str());
}

// Password sent first
// Given the same device, connected to Home (home-pass),
// When a save holds the password cafe-pass before the name Cafe,
// Then it ends the same: the last attempt and the stored network are Cafe
//   with cafe-pass.
// Clauses:
//   last attempt Cafe: the last noted attempt's SSID, 15 s after the save.
//   last attempt cafe-pass: its password.
//   stored Cafe / cafe-pass: the last configuration handed to the save.
// Cheapest wrong change: apply each field as it comes: the password tries
// Home with cafe-pass, the name then Cafe with no password: the last
// attempt's password assertion fails.
void test_password_then_name_end_on_the_new_network(void) {
    buildDevice("Home", "home-pass", true, 0);

    save("{\"sta_password\":\"cafe-pass\",\"ssid\":\"Cafe\"}");
    runFor(WINDOW_MS);

    TEST_ASSERT_FALSE_MESSAGE(attempts.empty(), "no attempt within 15 s of the save");
    TEST_ASSERT_EQUAL_STRING("Cafe", attempts.back().ssid.c_str());
    TEST_ASSERT_EQUAL_STRING("cafe-pass", attempts.back().password.c_str());
    TEST_ASSERT_FALSE_MESSAGE(saves.empty(), "nothing was handed over to be saved");
    TEST_ASSERT_EQUAL_STRING("Cafe", saves.back().ssid.c_str());
    TEST_ASSERT_EQUAL_STRING("cafe-pass", saves.back().password.c_str());
}

// Only the name
// Given the same device, connected to Home (home-pass),
// When only the name Library is saved,
// Then it tries Library with no password, and Library with an empty
//   password is what is stored.
// Clauses:
//   tries Library: the last noted attempt's SSID.
//   with no password: its password is empty (home-pass must not follow).
//   stored Library / empty: the last configuration handed to the save.
// Cheapest wrong change: keep the old password with the new name: the
// empty-password assertions fail.
void test_only_the_name_is_tried_open_and_stored(void) {
    buildDevice("Home", "home-pass", true, 0);

    save("{\"ssid\":\"Library\"}");
    runFor(WINDOW_MS);

    TEST_ASSERT_FALSE_MESSAGE(attempts.empty(), "no attempt within 15 s of the save");
    TEST_ASSERT_EQUAL_STRING("Library", attempts.back().ssid.c_str());
    TEST_ASSERT_EQUAL_STRING("", attempts.back().password.c_str());
    TEST_ASSERT_FALSE_MESSAGE(saves.empty(), "nothing was handed over to be saved");
    TEST_ASSERT_EQUAL_STRING("Library", saves.back().ssid.c_str());
    TEST_ASSERT_EQUAL_STRING("", saves.back().password.c_str());
}

// Only the password
// Given the same device, connected to Home (home-pass),
// When only the password new-pass is saved,
// Then it tries Home with new-pass, and that is what is stored.
// Clauses:
//   tries Home: the last noted attempt's SSID.
//   with new-pass: its password.
//   stored Home / new-pass: the last configuration handed to the save.
// Cheapest wrong change: store new-pass without a new attempt: no attempt
// is noted and the first assertion fails.
void test_only_the_password_is_tried_and_stored(void) {
    buildDevice("Home", "home-pass", true, 0);

    save("{\"sta_password\":\"new-pass\"}");
    runFor(WINDOW_MS);

    TEST_ASSERT_FALSE_MESSAGE(attempts.empty(), "no attempt within 15 s of the save");
    TEST_ASSERT_EQUAL_STRING("Home", attempts.back().ssid.c_str());
    TEST_ASSERT_EQUAL_STRING("new-pass", attempts.back().password.c_str());
    TEST_ASSERT_FALSE_MESSAGE(saves.empty(), "nothing was handed over to be saved");
    TEST_ASSERT_EQUAL_STRING("Home", saves.back().ssid.c_str());
    TEST_ASSERT_EQUAL_STRING("new-pass", saves.back().password.c_str());
}

// From the rescue access point
// Given a device set to Home with a wrong password (wrong-pass), Home not
//   answering, its rescue AP open after 10 minutes and a phone on it,
// When the right password home-pass is saved from the page,
// Then within 15 seconds the device tries Home with home-pass, the AP stays
//   open until the network answers, then closes, and home-pass is stored.
// Clauses:
//   Given rescue AP open: asserted up before the save.
//   Given a phone on it: setAPStationCountForTest(1), its attempt ended.
//   tries Home with home-pass within 15 s: findAttempt over the window.
//   AP stays open until the network answers: up at every loop of the
//     window, and no stopAP call.
//   then closes: down 2 s after the network answers.
//   stored: the last configuration handed to the save is Home / home-pass.
// Cheapest wrong change: store the password and leave the attempts to the
// phone-held timer: no attempt in the window, the attempt assertion fails;
// close the AP to try: the per-loop AP assertion fails.
void test_right_password_from_the_rescue_ap_is_tried_and_stored(void) {
    buildDevice("Home", "wrong-pass", false, TEN_MINUTES);
    runFor(TEN_MINUTES + 20000, 1000);
    const auto& st = HAL::WiFiImpl::stubWifiState();
    TEST_ASSERT_TRUE_MESSAGE(st.apActive && wifiPtr->isRescueAPOpen(), "the rescue AP did not open");
    HAL::WiFiImpl::setAPStationCountForTest(1);
    runFor(20000, 1000);                        // the attempt under way ends
    attempts.clear();
    saves.clear();
    const unsigned stopBefore = st.stopAPCalls;

    save("{\"sta_password\":\"home-pass\"}");
    for (uint32_t t = 0; t < WINDOW_MS; t += 100) {
        runFor(100);
        TEST_ASSERT_TRUE_MESSAGE(st.apActive, "the rescue AP closed before the network answered");
    }
    TEST_ASSERT_EQUAL_UINT_MESSAGE(stopBefore, st.stopAPCalls, "the rescue AP was stopped before the network answered");
    TEST_ASSERT_NOT_NULL_MESSAGE(findAttempt("Home", "home-pass"),
                                 "no attempt on Home with home-pass within 15 s of the save");

    seenLeaves = leaveCount();
    HAL::WiFiImpl::setConnectedForTest(true);
    runFor(2000);
    TEST_ASSERT_FALSE_MESSAGE(st.apActive, "the rescue AP stayed open with the network back");

    TEST_ASSERT_FALSE_MESSAGE(saves.empty(), "nothing was handed over to be saved");
    TEST_ASSERT_EQUAL_STRING("Home", saves.back().ssid.c_str());
    TEST_ASSERT_EQUAL_STRING("home-pass", saves.back().password.c_str());
}

// Another field saved (kept as today)
// Given a device connected to Home (home-pass), its AP password valid,
// When only the rescue delay (10 minutes) is saved from the page,
// Then the station is left alone: no new attempt, no disconnection in the
//   60 s after, and the device is set to the same network.
// Clauses:
//   no new attempt: connect calls unchanged over 60 s.
//   no disconnection: disconnect and disconnect-and-off calls unchanged.
//   same network: configured SSID Home and password home-pass, and the
//     save handed over says Home / home-pass.
// Cheapest wrong change: apply the page's held name (Home) on any save:
// a new attempt is noted and the first assertion fails.
void test_another_field_saved_leaves_the_station_alone(void) {
    buildDevice("Home", "home-pass", true, 0);
    const auto& st = HAL::WiFiImpl::stubWifiState();
    const unsigned connectBefore = st.connectCalls;
    const unsigned disconnectBefore = st.disconnectCalls;
    const unsigned offBefore = st.disconnectAndOffCalls;

    String r = post("rescue_delay", "10");
    TEST_ASSERT_TRUE_MESSAGE(r.indexOf("\"success\":true") >= 0, r.c_str());
    runFor(60000);

    TEST_ASSERT_EQUAL_UINT_MESSAGE(connectBefore, st.connectCalls, "a new attempt followed the save");
    TEST_ASSERT_EQUAL_UINT(disconnectBefore, st.disconnectCalls);
    TEST_ASSERT_EQUAL_UINT(offBefore, st.disconnectAndOffCalls);
    TEST_ASSERT_EQUAL_STRING("Home", wifiPtr->getConfiguredSSID().c_str());
    TEST_ASSERT_EQUAL_STRING("home-pass", wifiPtr->getConfig().password.c_str());
    TEST_ASSERT_FALSE(saves.empty());
    TEST_ASSERT_EQUAL_STRING("Home", saves.back().ssid.c_str());
    TEST_ASSERT_EQUAL_STRING("home-pass", saves.back().password.c_str());
}

// Password kept out (kept as today)
// Given Cafe and cafe-pass saved from the page on a device connected to Home,
// When the card, the page's update and the WiFi status are read,
// Then none holds cafe-pass, and the page's log line gives the password's
//   length only.
// Clauses:
//   the card answers: the save's answer holds no cafe-pass.
//   the page's update: the data of each of the page's four contexts.
//   the WiFi status: the status badge, network info, detailed status and
//     connection status hold no cafe-pass.
//   the page's log line: no WIFI_WEBUI line holds cafe-pass, and one reads
//     exactly "Updated password (length: 9)".
// Cheapest wrong change: echo the password in the settings card: its
// assertion fails; log it: the log assertion fails.
void test_the_password_is_kept_out_of_the_page_and_status(void) {
    buildDevice("Home", "home-pass", true, 0);
    logId = LoggerCallbacks::addCallback([](LogLevel, const char* tag, const char* msg) {
        logLines.push_back({String(tag ? tag : ""), String(msg ? msg : "")});
    });
    logHooked = true;

    std::vector<std::pair<String, String>> read;
    read.push_back({"answer to the save", save("{\"ssid\":\"Cafe\",\"sta_password\":\"cafe-pass\"}")});
    runFor(WINDOW_MS);

    const char* contexts[] = {"wifi_component", "wifi_settings", "wifi_scan", "wifi_status"};
    for (const char* c : contexts) read.push_back({c, page->getWebUIData(c)});
    read.push_back({"network info", wifiPtr->getNetworkInfo()});
    read.push_back({"detailed status", wifiPtr->getDetailedStatus()});
    read.push_back({"connection status", wifiPtr->getConnectionStatus()});
    for (const auto& r : read) {
        TEST_ASSERT_TRUE_MESSAGE(r.second.indexOf("cafe-pass") < 0, r.first.c_str());
    }

    bool lengthLine = false;
    for (const auto& l : logLines) {
        if (l.first != LOG_WIFI_WEBUI) continue;
        TEST_ASSERT_TRUE_MESSAGE(l.second.indexOf("cafe-pass") < 0, l.second.c_str());
        if (l.second == "Updated password (length: 9)") lengthLine = true;
    }
    TEST_ASSERT_TRUE_MESSAGE(lengthLine, "no page log line 'Updated password (length: 9)'");
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_name_then_password_are_tried_and_stored);
    RUN_TEST(test_password_then_name_end_on_the_new_network);
    RUN_TEST(test_only_the_name_is_tried_open_and_stored);
    RUN_TEST(test_only_the_password_is_tried_and_stored);
    RUN_TEST(test_right_password_from_the_rescue_ap_is_tried_and_stored);
    RUN_TEST(test_another_field_saved_leaves_the_station_alone);
    RUN_TEST(test_the_password_is_kept_out_of_the_page_and_status);
    return UNITY_END();
}

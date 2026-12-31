// The rescue access point: a device whose configured WiFi network stays
// lost opens its own password-protected access point after a delay, keeps
// trying the network, and closes it when the network is back.
//
// Driven on the WiFi stub with the stub's clock (setMillisForTest is set
// before any construction: NonBlockingDelay reads the clock when built).
// The clock moves one second a loop(), so each "for N minutes" below is N
// minutes of loop() calls, as on a device.
//
// The delay is read from WifiConfig::rescueAPDelay, in milliseconds like
// the two timing fields beside it; 0 means off.
//
// "The rescue AP is up" is read where a phone would see it: the stub's AP
// is running (startAP accepted it, no stopAP since) AND the radio's mode
// carries an AP (AccessPoint or StationAndAP). Switching the mode to
// Station alone closes the AP on a real ESP32, so either way of closing
// it reads as closed here.

#include <unity.h>
#include <DomoticsCore/Core.h>
#include <DomoticsCore/Logger.h>
#include <DomoticsCore/Wifi.h>
#include <DomoticsCore/WifiWebUI.h>

#include <cstdio>
#include <map>
#include <memory>
#include <vector>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;
using namespace DomoticsCore::Components::WebUI;

using HAL::WiFiHAL::Mode;

static constexpr uint32_t TEN_MINUTES = 600000;

static Core* testCore = nullptr;
static WifiComponent* wifiPtr = nullptr;
static std::vector<WifiConfig> saves;
static unsigned int warnings = 0;
static LoggerCallbacks::CallbackId logId = 0;
static bool logHooked = false;

static void captureSave(const WifiConfig& cfg) { saves.push_back(cfg); }

static void onLog(LogLevel level, const char*, const char*) {
    if (level == LOG_LEVEL_WARN) ++warnings;
}

void setUp(void) {
    HAL::Platform::setMillisForTest(0);
    HAL::Platform::resetFreeHeapForTest();
    HAL::Platform::resetRestartCountForTest();
    HAL::WiFiImpl::resetWifiStateForTest();
    HAL::WiFiImpl::setStartAPResultForTest(true);  // an AP asked for comes up
    saves.clear();
    warnings = 0;
    logId = LoggerCallbacks::addCallback(onLog);
    logHooked = true;
}

void tearDown(void) {
    if (logHooked) {
        LoggerCallbacks::removeCallback(logId);
        logHooked = false;
    }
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

// A device with SSID "Net"/"pw", the AP set up on it ("Rescue" and its
// password), enableAP off, and the given rescue delay. The save callback is
// the one System wires to storage. On return the deferred mode update has
// run: station mode, nothing connected, t = 1 s.
static void buildDevice(uint32_t rescueDelay, const String& apPassword,
                        bool enableAP = false, const String& apSSID = "Rescue") {
    testCore = new Core();
    auto wifi = std::make_unique<WifiComponent>("Net", "pw");
    WifiConfig cfg = wifi->getConfig();
    cfg.ssid = "Net";
    cfg.password = "pw";
    cfg.autoConnect = true;
    cfg.enableAP = enableAP;
    cfg.apSSID = apSSID;
    cfg.apPassword = apPassword;
    cfg.rescueAPDelay = rescueDelay;
    wifi->setConfig(cfg);
    wifi->setConfigSaveCallback(captureSave);
    wifiPtr = wifi.get();
    testCore->addComponent(std::move(wifi));
    testCore->begin();
    HAL::Platform::advanceMillisForTest(1000);
    testCore->loop();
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

// The station joins its network, then loses it: on return the outage
// starts now.
static void connectThenLose() {
    HAL::WiFiImpl::setConnectedForTest(true);
    runFor(3000);
    TEST_ASSERT_TRUE(wifiPtr->isSTAConnected());
    HAL::WiFiImpl::setConnectedForTest(false);
}

// Opens the rescue AP for the default device (delay 10 min) and checks it.
static void openRescue() {
    buildDevice(TEN_MINUTES, "rescuepw1");
    connectThenLose();
    runFor(TEN_MINUTES + 20000);
    TEST_ASSERT_TRUE_MESSAGE(apUp(), "the rescue AP did not open after the delay");
}

static String post(WifiWebUI& page, const String& field, const String& value) {
    std::map<String, String> params;
    params["field"] = field;
    params["value"] = value;
    return page.handleWebUIRequest("wifi_settings", "/api/wifi", "POST", params);
}

// Opens after the delay
// Given an ESP32 with an SSID, an AP password and a rescue delay of
//   10 minutes (the native stub stands for it)
// When its station has been disconnected for 10 minutes without a break
// Then it opens the AP already set up on it, with its name and password.
// Clauses:
// - not before the delay: no startAP and no AP through 9 min 55 s of outage
// - after the delay: the AP is up by 10 min 20 s (one attempt's 15 s
//   timeout of slack)
// - which AP: the name "Rescue" set up on it
// - its password: startAP given a password, never an open network
// - the WebUI answering on it: the AP is up in the radio's mode; the page
//   itself is served on every interface and is checked on a board.
// Cheapest wrong change: open the AP at once on loss -> the first
// assertion fails.
void test_rescue_opens_after_the_delay(void) {
    buildDevice(TEN_MINUTES, "rescuepw1");
    connectThenLose();
    const auto& st = HAL::WiFiImpl::stubWifiState();
    const unsigned startBefore = st.startAPCalls;

    runFor(TEN_MINUTES - 5000);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(startBefore, st.startAPCalls, "AP opened before the delay");
    TEST_ASSERT_FALSE(apUp());

    runFor(25000);
    TEST_ASSERT_TRUE_MESSAGE(apUp(), "the rescue AP did not open after the delay");
    TEST_ASSERT_EQUAL_STRING("Rescue", st.apSSID.c_str());
    TEST_ASSERT_FALSE_MESSAGE(st.lastAPPasswordWasNull, "the rescue AP was opened without its password");
    TEST_ASSERT_EQUAL_UINT(0, HAL::Platform::restartCountForTest);
}

// Short outage
// Given the same device
// When the network comes back before the delay
// Then no AP is opened, and the next outage starts a new count.
// Clauses:
// - back before the delay: 5 min out, back, then 6 min 40 s out (11 min 40 s
//   in all): no startAP, no AP -> an outage clock not reset on return fails
// - new count: the second outage still opens the AP once it alone lasts
//   the delay -> a change that simply never opens fails.
void test_short_outage_opens_nothing_and_restarts_the_count(void) {
    buildDevice(TEN_MINUTES, "rescuepw1");
    connectThenLose();
    const auto& st = HAL::WiFiImpl::stubWifiState();
    const unsigned startBefore = st.startAPCalls;

    runFor(300000);                         // 5 minutes out
    HAL::WiFiImpl::setConnectedForTest(true);
    runFor(30000);                          // back, before the delay
    TEST_ASSERT_TRUE(wifiPtr->isSTAConnected());
    HAL::WiFiImpl::setConnectedForTest(false);
    runFor(400000);                         // 6 min 40 s out again

    TEST_ASSERT_EQUAL_UINT_MESSAGE(startBefore, st.startAPCalls, "AP opened though no outage lasted the delay");
    TEST_ASSERT_FALSE(apUp());

    runFor(225000);                         // this outage alone: 10 min 25 s
    TEST_ASSERT_TRUE_MESSAGE(apUp(), "the next outage did not open the AP after its own delay");
}

// Never connected since boot
// Given the same device booted with its network absent
// When the delay has passed
// Then the AP opens as well.
// Clauses:
// - never connected: the stub's network is absent from boot on
// - not before the delay: no startAP through 9 min 55 s
// - after: the AP "Rescue" is up by 10 min 20 s.
// Cheapest wrong change: count only from a lost connection -> never opens.
void test_rescue_opens_when_never_connected_since_boot(void) {
    buildDevice(TEN_MINUTES, "rescuepw1");
    const auto& st = HAL::WiFiImpl::stubWifiState();
    const unsigned startBefore = st.startAPCalls;

    runFor(TEN_MINUTES - 5000);
    TEST_ASSERT_EQUAL_UINT(startBefore, st.startAPCalls);

    runFor(25000);
    TEST_ASSERT_TRUE_MESSAGE(apUp(), "the rescue AP did not open for a device never connected");
    TEST_ASSERT_EQUAL_STRING("Rescue", st.apSSID.c_str());
    TEST_ASSERT_FALSE(st.lastAPPasswordWasNull);
}

// Keeps trying
// Given the rescue AP is open and nobody is connected to it
// When the configured network returns
// Then the station reconnects without a reboot and the rescue AP closes.
// Clauses:
// - keeps trying: while the AP is open, connect() is called again for "Net"
// - nobody on it: AP station count 0
// - reconnects: the station is connected and its mode is Station
// - without a reboot: restart count 0
// - closes: the AP is no longer up.
// Cheapest wrong change: stop the station while the AP is open -> no
// connect() call.
void test_rescue_keeps_trying_and_closes_when_the_network_returns(void) {
    openRescue();
    const auto& st = HAL::WiFiImpl::stubWifiState();
    HAL::WiFiImpl::setAPStationCountForTest(0);
    const unsigned connectBefore = st.connectCalls;

    runFor(60000);
    TEST_ASSERT_GREATER_THAN_UINT_MESSAGE(connectBefore, st.connectCalls,
                                          "no connection attempt while the rescue AP is open");
    TEST_ASSERT_EQUAL_STRING("Net", st.lastConnectSSID.c_str());

    HAL::WiFiImpl::setConnectedForTest(true);
    runFor(30000);
    TEST_ASSERT_FALSE_MESSAGE(apUp(), "the rescue AP stayed open with the network back");
    TEST_ASSERT_TRUE(wifiPtr->isSTAConnected());
    TEST_ASSERT_EQUAL_INT((int)Mode::Station, (int)HAL::WiFiHAL::getMode());
    TEST_ASSERT_EQUAL_UINT(0, HAL::Platform::restartCountForTest);
}

// Joining during a search (#555)
// Given the rescue AP open with nobody on it
// When the device keeps looking for its network
// Then the radio is left on the AP's channel most of the time: a station
//   attempt (a search, which takes the radio off that channel and can turn
//   a joining phone away) starts at most once a minute, and each one that
//   fails is stopped at its timeout.
// Clauses:
// - spaced: over 10 minutes, two connect() calls are 60 s apart at least,
//   and there are 9 at least (it keeps trying, as today)
// - stopped: each failed attempt is followed by disconnect() within its
//   15 s timeout and a second, and nothing else touches the station
//   until the next one -> searching at most 16 s of every 60 s
// - the AP stays: up at every second, no stopAP, no new startAP
// - before the AP: attempts are as frequent as today, one at least every
//   25 s through the first minutes of the outage.
// Cheapest wrong change: keep attempting every reconnect interval beside
// the AP -> two attempts 20 s apart.
void test_rescue_searches_at_most_once_a_minute(void) {
    buildDevice(TEN_MINUTES, "rescuepw1");
    connectThenLose();
    const auto& st = HAL::WiFiImpl::stubWifiState();

    unsigned connects = st.connectCalls;
    runFor(120000);
    TEST_ASSERT_GREATER_OR_EQUAL_UINT_MESSAGE(connects + 5, st.connectCalls,
                                              "attempts before the rescue AP were spaced too");

    runFor(TEN_MINUTES - 120000 + 20000);
    TEST_ASSERT_TRUE_MESSAGE(apUp(), "the rescue AP did not open after the delay");
    HAL::WiFiImpl::setAPStationCountForTest(0);
    const unsigned stopBefore = st.stopAPCalls;
    const unsigned startBefore = st.startAPCalls;

    connects = st.connectCalls;
    unsigned disconnects = st.disconnectCalls;
    int lastConnectAt = -1;
    int searchingSince = -1;
    unsigned attempts = 0;
    for (int s = 1; s <= 600; ++s) {
        HAL::Platform::advanceMillisForTest(1000);
        testCore->loop();
        TEST_ASSERT_TRUE_MESSAGE(apUp(), "the rescue AP closed while the device searched");
        if (st.disconnectCalls != disconnects) {
            disconnects = st.disconnectCalls;
            TEST_ASSERT_TRUE_MESSAGE(searchingSince >= 0 || lastConnectAt < 0,
                                     "a disconnect with no search to stop");
            searchingSince = -1;
        }
        if (st.connectCalls != connects) {
            TEST_ASSERT_EQUAL_UINT(connects + 1, st.connectCalls);
            connects = st.connectCalls;
            if (lastConnectAt >= 0) {
                char msg[64];
                snprintf(msg, sizeof msg, "two searches %d s apart beside the rescue AP", s - lastConnectAt);
                TEST_ASSERT_TRUE_MESSAGE(s - lastConnectAt >= 60, msg);
            }
            TEST_ASSERT_EQUAL_STRING("Net", st.lastConnectSSID.c_str());
            lastConnectAt = s;
            searchingSince = s;
            ++attempts;
        }
        if (searchingSince >= 0) {
            TEST_ASSERT_TRUE_MESSAGE(s - searchingSince <= 16, "a failed search was not stopped at its timeout");
        }
    }
    TEST_ASSERT_GREATER_OR_EQUAL_UINT_MESSAGE(9, attempts, "the device stopped looking for its network");
    TEST_ASSERT_EQUAL_UINT(stopBefore, st.stopAPCalls);
    TEST_ASSERT_EQUAL_UINT(startBefore, st.startAPCalls);
    TEST_ASSERT_EQUAL_UINT(0, HAL::Platform::restartCountForTest);
}

// Joining during a search, the search itself (#555)
// Given the rescue AP open
// When the device looks for its network
// Then each search asks connect() to come back to the AP's channel for
//   150 ms between the channels it searches (on an ESP32, the IDF's home
//   channel dwell time), so a client joining then is refused less often;
//   it can still be: on an ESP32-C3, 6 of 20 first tries during a search
//   were still refused on the boards.
// Clauses:
// - before the AP: the searches of the outage are the platform's own, as
//   today (keepAPHeard false), and there are some
// - nobody on it: over 10 minutes, every connect() for "Net" keeps the AP
//   heard, and there are 9 at least (the spacing of #559 is unchanged)
// - a phone on it: the attempt made a rescue delay later keeps it heard too
// - the network back: the AP closes, and the next outage searches as
//   today again.
// Cheapest wrong change: connect() as before beside the AP -> the first
// search with the AP open does not keep it heard.
void test_rescue_searches_keep_the_ap_heard(void) {
    buildDevice(TEN_MINUTES, "rescuepw1");
    connectThenLose();
    const auto& st = HAL::WiFiImpl::stubWifiState();

    unsigned connects = st.connectCalls;
    for (int s = 0; s < 120; ++s) {
        HAL::Platform::advanceMillisForTest(1000);
        testCore->loop();
        if (st.connectCalls != connects) {
            connects = st.connectCalls;
            TEST_ASSERT_FALSE_MESSAGE(st.lastConnectKeptAPHeard, "a search with no AP open changed");
        }
    }
    TEST_ASSERT_GREATER_THAN_UINT(0, connects);

    runFor(TEN_MINUTES - 120000 + 20000);
    TEST_ASSERT_TRUE_MESSAGE(apUp(), "the rescue AP did not open after the delay");
    HAL::WiFiImpl::setAPStationCountForTest(0);
    connects = st.connectCalls;
    unsigned attempts = 0;
    for (int s = 0; s < 600; ++s) {
        HAL::Platform::advanceMillisForTest(1000);
        testCore->loop();
        if (st.connectCalls != connects) {
            connects = st.connectCalls;
            ++attempts;
            TEST_ASSERT_EQUAL_STRING("Net", st.lastConnectSSID.c_str());
            TEST_ASSERT_TRUE_MESSAGE(st.lastConnectKeptAPHeard,
                                     "a search beside the rescue AP did not keep it heard");
        }
    }
    TEST_ASSERT_GREATER_OR_EQUAL_UINT(9, attempts);

    HAL::WiFiImpl::setAPStationCountForTest(1);
    connects = st.connectCalls;
    runFor(TEN_MINUTES + 20000);
    TEST_ASSERT_GREATER_THAN_UINT_MESSAGE(connects, st.connectCalls, "no attempt with a phone on the AP");
    TEST_ASSERT_TRUE(st.lastConnectKeptAPHeard);
    HAL::WiFiImpl::setAPStationCountForTest(0);

    HAL::WiFiImpl::setConnectedForTest(true);
    runFor(90000);
    TEST_ASSERT_FALSE_MESSAGE(apUp(), "the rescue AP stayed open with the network back");
    TEST_ASSERT_TRUE(wifiPtr->isSTAConnected());

    HAL::WiFiImpl::setConnectedForTest(false);
    connects = st.connectCalls;
    runFor(60000);
    TEST_ASSERT_GREATER_THAN_UINT(connects, st.connectCalls);
    TEST_ASSERT_FALSE_MESSAGE(st.lastConnectKeptAPHeard, "a search after the AP closed still kept it heard");
    TEST_ASSERT_EQUAL_UINT(0, HAL::Platform::restartCountForTest);
}

// Joining during a search, the join itself (#555)
// Given the rescue AP open with nobody on it, and a search running
// When a client joins the AP during that search
// Then the search ends at once, so that the rest of the join (handshake,
//   address, page) happens with the radio on the AP's channel.
// Clauses:
// - during a search: a connect() for "Net" with the AP open and nobody on
//   it, a second later a station on the AP
// - ends at once: disconnect() in the same loop(), the component no longer
//   connecting, the AP still up, no stopAP
// - not again at once: no new connect() for the next 5 minutes with the
//   client on the AP (the hold with a phone on it, as today)
// - the next one at once: once the client leaves, a search for "Net"
//   within 10 s (one reconnect tick), not a minute later
// - never ended itself: a client joining during that search leaves it
//   running (no disconnect), so a client that keeps joining cannot keep
//   the device off its network
// - the network back: it returns and the AP closes.
// Cheapest wrong change: leave the search to its timeout -> no disconnect
// in that loop().
void test_a_client_joining_during_a_search_ends_it(void) {
    openRescue();
    const auto& st = HAL::WiFiImpl::stubWifiState();
    HAL::WiFiImpl::setAPStationCountForTest(0);

    unsigned connects = st.connectCalls;
    int waited = 0;
    while (st.connectCalls == connects && waited < 70) {
        runFor(1000);
        ++waited;
    }
    TEST_ASSERT_GREATER_THAN_UINT_MESSAGE(connects, st.connectCalls, "no search beside the rescue AP");
    TEST_ASSERT_EQUAL_STRING("Net", st.lastConnectSSID.c_str());
    TEST_ASSERT_TRUE(wifiPtr->isConnectionInProgress());

    unsigned disconnects = st.disconnectCalls;
    const unsigned stopBefore = st.stopAPCalls;
    HAL::WiFiImpl::setAPStationCountForTest(1);
    runFor(1000);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(disconnects + 1, st.disconnectCalls,
                                   "the search went on with a client joining the rescue AP");
    TEST_ASSERT_FALSE(wifiPtr->isConnectionInProgress());
    TEST_ASSERT_TRUE(apUp());
    TEST_ASSERT_EQUAL_UINT(stopBefore, st.stopAPCalls);

    connects = st.connectCalls;
    runFor(300000);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(connects, st.connectCalls, "a new search with the client on the AP");
    TEST_ASSERT_TRUE(apUp());

    HAL::WiFiImpl::setAPStationCountForTest(0);
    waited = 0;
    while (st.connectCalls == connects && waited < 10) {
        runFor(1000);
        ++waited;
    }
    TEST_ASSERT_GREATER_THAN_UINT_MESSAGE(connects, st.connectCalls,
                                          "no search within 10 s once the client left a search it ended");
    TEST_ASSERT_EQUAL_STRING("Net", st.lastConnectSSID.c_str());
    TEST_ASSERT_TRUE(wifiPtr->isConnectionInProgress());

    disconnects = st.disconnectCalls;
    HAL::WiFiImpl::setAPStationCountForTest(1);
    runFor(1000);
    HAL::WiFiImpl::setAPStationCountForTest(0);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(disconnects, st.disconnectCalls,
                                   "the search after an ended one was ended by a join too");
    TEST_ASSERT_TRUE(wifiPtr->isConnectionInProgress());

    HAL::WiFiImpl::setConnectedForTest(true);
    runFor(30000);
    TEST_ASSERT_FALSE_MESSAGE(apUp(), "the rescue AP stayed open with the network back");
    TEST_ASSERT_TRUE(wifiPtr->isSTAConnected());
}

// A client that keeps joining (#555, review of #592)
// Given the rescue AP open with nobody on it, and the network back: an
//   attempt links 4 s after its connect()
// When a client joins the AP every 4 s and leaves at once (a wrong password)
// Then the device is on its network again soon after its first search: a
//   join ends one search at most, never the one after it.
// Clauses:
// - a search ended: at least one disconnect() before the station links
// - soon: the AP closed and the station connected within 20 s of the first
//   search's start (on main, about 5 s: the 4 s link)
// Cheapest wrong change: end every search a client joins -> each one is
// ended before it links, and the AP stays open.
void test_a_client_that_keeps_joining_does_not_keep_the_device_off_its_network(void) {
    openRescue();
    auto& st = HAL::WiFiImpl::stubWifiState();
    HAL::WiFiImpl::setAPStationCountForTest(0);

    unsigned connects = st.connectCalls;
    int waited = 0;
    while (st.connectCalls == connects && waited < 70) {
        runFor(1000);
        ++waited;
    }
    TEST_ASSERT_GREATER_THAN_UINT_MESSAGE(connects, st.connectCalls, "no search beside the rescue AP");
    connects = st.connectCalls;
    unsigned disconnects = st.disconnectCalls;
    const unsigned disconnectsAtStart = disconnects;
    int linkingSince = 0;
    bool linking = true;
    int t = 1;
    for (; t <= 60 && apUp(); ++t) {
        HAL::WiFiImpl::setAPStationCountForTest(t % 4 == 0 ? 1 : 0);
        HAL::Platform::advanceMillisForTest(1000);
        testCore->loop();
        if (st.connectCalls != connects) { connects = st.connectCalls; linking = true; linkingSince = t; }
        if (st.disconnectCalls != disconnects) { disconnects = st.disconnectCalls; linking = false; }
        if (linking && t - linkingSince >= 4) HAL::WiFiImpl::setConnectedForTest(true);
    }
    HAL::WiFiImpl::setAPStationCountForTest(0);
    TEST_ASSERT_GREATER_THAN_UINT_MESSAGE(disconnectsAtStart, st.disconnectCalls,
                                          "no search was ended by the client's join");
    TEST_ASSERT_FALSE_MESSAGE(apUp(), "the rescue AP still open a minute after the network came back");
    TEST_ASSERT_LESS_OR_EQUAL_INT_MESSAGE(20, t, "the network joined more than 20 s after the first search");
    TEST_ASSERT_TRUE(wifiPtr->isSTAConnected());
}

// Linked, waiting for its address (review of #592)
// Given the rescue AP open with nobody on it, and a search that has linked
//   the station to its network, its address not yet got
// When a client joins the AP then
// Then the attempt goes on: no disconnect(), still connecting; once its
//   address comes, the AP closes.
// Cheapest wrong change: drop the "not linked" guard -> a disconnect().
void test_a_join_leaves_a_linked_station_alone(void) {
    openRescue();
    const auto& st = HAL::WiFiImpl::stubWifiState();
    HAL::WiFiImpl::setAPStationCountForTest(0);

    unsigned connects = st.connectCalls;
    int waited = 0;
    while (st.connectCalls == connects && waited < 70) {
        runFor(1000);
        ++waited;
    }
    TEST_ASSERT_GREATER_THAN_UINT_MESSAGE(connects, st.connectCalls, "no search beside the rescue AP");
    TEST_ASSERT_TRUE(wifiPtr->isConnectionInProgress());

    HAL::WiFiImpl::setLinkedForTest(true);
    const unsigned disconnects = st.disconnectCalls;
    HAL::WiFiImpl::setAPStationCountForTest(1);
    runFor(1000);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(disconnects, st.disconnectCalls,
                                   "a station linked to its network was cut by a join");
    TEST_ASSERT_TRUE(wifiPtr->isConnectionInProgress());

    HAL::WiFiImpl::setConnectedForTest(true);
    runFor(5000);
    TEST_ASSERT_FALSE_MESSAGE(apUp(), "the rescue AP stayed open with the network back");
    TEST_ASSERT_TRUE(wifiPtr->isSTAConnected());
}

// Person at work
// Given a phone is connected to the rescue AP
// When a reconnection attempt is due
// Then it does not cut the phone off while the settings are being edited.
// Clauses:
// - a phone on it: AP station count 1
// - attempts due: 5 minutes pass, many reconnect intervals
// - not cut off: at every second the AP is up, and no stopAP, no new
//   startAP (a restart drops the phone too), no reboot.
// Cheapest wrong change: switch to Station for each attempt -> fails at
// the first one.
void test_rescue_does_not_cut_off_a_connected_phone(void) {
    openRescue();
    const auto& st = HAL::WiFiImpl::stubWifiState();
    HAL::WiFiImpl::setAPStationCountForTest(1);
    const unsigned stopBefore = st.stopAPCalls;
    const unsigned startBefore = st.startAPCalls;

    for (int s = 0; s < 300; ++s) {
        HAL::Platform::advanceMillisForTest(1000);
        testCore->loop();
        TEST_ASSERT_TRUE_MESSAGE(apUp(), "the phone was cut off the rescue AP");
    }
    TEST_ASSERT_EQUAL_UINT(stopBefore, st.stopAPCalls);
    TEST_ASSERT_EQUAL_UINT(startBefore, st.startAPCalls);
    TEST_ASSERT_EQUAL_UINT(0, HAL::Platform::restartCountForTest);
}

// New settings
// Given a person saves new WiFi credentials through the rescue AP
// When the station connects with them
// Then they are stored and the rescue AP closes.
// Clauses:
// - through the rescue AP: the WiFi page's settings card, posted while
//   the rescue AP is open
// - connects with them: connect() given "NewNet" / "newpass12"
// - stored: the last save holds "NewNet", "newpass12", autoConnect on
// - closes: the AP is no longer up once the station is connected.
void test_new_settings_are_stored_and_the_rescue_ap_closes(void) {
    openRescue();
    const auto& st = HAL::WiFiImpl::stubWifiState();
    WifiWebUI page(wifiPtr);

    // One Save of the card, as the page sends it (#465)
    String r = post(page, "save", "{\"ssid\":\"NewNet\",\"sta_password\":\"newpass12\",\"wifi_enabled\":true}");
    TEST_ASSERT_TRUE_MESSAGE(r.indexOf("\"success\":true") >= 0, r.c_str());

    runFor(40000);
    TEST_ASSERT_EQUAL_STRING("NewNet", st.lastConnectSSID.c_str());
    TEST_ASSERT_EQUAL_STRING("newpass12", st.lastConnectPassword.c_str());

    HAL::WiFiImpl::setConnectedForTest(true);
    runFor(30000);
    TEST_ASSERT_TRUE(wifiPtr->isSTAConnected());
    TEST_ASSERT_FALSE_MESSAGE(apUp(), "the rescue AP stayed open after connecting with the new settings");
    TEST_ASSERT_TRUE_MESSAGE(!saves.empty(), "the new settings were not stored");
    TEST_ASSERT_EQUAL_STRING("NewNet", saves.back().ssid.c_str());
    TEST_ASSERT_EQUAL_STRING("newpass12", saves.back().password.c_str());
    TEST_ASSERT_TRUE(saves.back().autoConnect);
}

// Nothing stored by the outage
// Given the rescue AP has opened
// When the device reboots
// Then the stored SSID, password, autoConnect and enableAP are what they
//   were before the outage.
// Clauses:
// - opened: the AP is up (setup), then stays 5 more minutes
// - stored: every save the component made (the storage System wires to
//   it) holds "Net", "pw", autoConnect on, enableAP off; none made is
//   fine. What a reboot reads is what was saved.
// Cheapest wrong change: open the rescue AP by saving enableAP on ->
//   the enableAP assertion fails.
void test_the_outage_stores_nothing(void) {
    openRescue();
    runFor(300000);

    for (const auto& cfg : saves) {
        TEST_ASSERT_EQUAL_STRING("Net", cfg.ssid.c_str());
        TEST_ASSERT_EQUAL_STRING("pw", cfg.password.c_str());
        TEST_ASSERT_TRUE_MESSAGE(cfg.autoConnect, "the outage stored autoConnect off");
        TEST_ASSERT_FALSE_MESSAGE(cfg.enableAP, "the outage stored enableAP on");
    }
}

// Never an open network (no AP password; one shorter than 8 characters)
// Given a rescue delay and the given AP password
// When the delay passes
// Then no AP opens and one warning is logged.
// Clauses:
// - no AP: no startAP at all and no AP through 20 minutes of outage
// - one warning: exactly one warning logged from the configuration on,
//   through twice the delay -> none, or one each attempt, fails.
static void checkNoOpenNetwork(const String& apPassword) {
    buildDevice(TEN_MINUTES, apPassword);
    const auto& st = HAL::WiFiImpl::stubWifiState();
    const unsigned startBefore = st.startAPCalls;

    runFor(2 * TEN_MINUTES);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(startBefore, st.startAPCalls, "a rescue AP was opened without a valid password");
    TEST_ASSERT_FALSE(apUp());
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, warnings, "expected exactly one warning");
}

void test_no_rescue_ap_without_a_password(void) {
    checkNoOpenNetwork("");
}

void test_no_rescue_ap_with_a_password_under_8_characters(void) {
    checkNoOpenNetwork("short77");
}

// Existing devices unchanged
// Given a device updated without any new setting
// When its network is lost
// Then it behaves as today: the rescue delay is 0, which means off.
// Clauses:
// - no new setting: WifiConfig's default and a fresh component read 0
// - off: an AP name and password set up, 20 minutes of outage, no startAP
//   and no AP, and it keeps trying "Net" as today.
void test_rescue_delay_defaults_to_off(void) {
    WifiConfig fresh;
    TEST_ASSERT_EQUAL_UINT32(0, fresh.rescueAPDelay);
    {
        WifiComponent standalone("Net", "pw");
        TEST_ASSERT_EQUAL_UINT32(0, standalone.getConfig().rescueAPDelay);
    }

    buildDevice(0, "rescuepw1");
    connectThenLose();
    const auto& st = HAL::WiFiImpl::stubWifiState();
    const unsigned startBefore = st.startAPCalls;
    const unsigned connectBefore = st.connectCalls;

    runFor(2 * TEN_MINUTES);
    TEST_ASSERT_EQUAL_UINT(startBefore, st.startAPCalls);
    TEST_ASSERT_FALSE(apUp());
    TEST_ASSERT_GREATER_THAN_UINT(connectBefore, st.connectCalls);
    TEST_ASSERT_EQUAL_STRING("Net", st.lastConnectSSID.c_str());
}

// Permanent access point unchanged
// Given enableAP is on (with a rescue delay set)
// When the station is lost, past the delay, and comes back
// Then that AP stays as it is, and the rescue logic does not close it.
// Clauses:
// - stays as it is: no stopAP, no startAP, still "PermAP" in StationAndAP
//   through 11 minutes of outage
// - not closed by the rescue logic: still up after the station is back.
void test_permanent_ap_is_left_as_it_is(void) {
    buildDevice(TEN_MINUTES, "permpw123", true, "PermAP");
    const auto& st = HAL::WiFiImpl::stubWifiState();
    TEST_ASSERT_TRUE(apUp());
    connectThenLose();
    const unsigned stopBefore = st.stopAPCalls;
    const unsigned startBefore = st.startAPCalls;

    runFor(TEN_MINUTES + 60000);
    TEST_ASSERT_EQUAL_UINT(stopBefore, st.stopAPCalls);
    TEST_ASSERT_EQUAL_UINT(startBefore, st.startAPCalls);
    TEST_ASSERT_TRUE(apUp());
    TEST_ASSERT_EQUAL_STRING("PermAP", st.apSSID.c_str());

    HAL::WiFiImpl::setConnectedForTest(true);
    runFor(30000);
    TEST_ASSERT_TRUE_MESSAGE(apUp(), "the permanent AP was closed when the station came back");
    TEST_ASSERT_EQUAL_UINT(stopBefore, st.stopAPCalls);
    TEST_ASSERT_EQUAL_INT((int)Mode::StationAndAP, (int)HAL::WiFiHAL::getMode());
    TEST_ASSERT_EQUAL_STRING("PermAP", st.apSSID.c_str());
}

// Searches are rarer
// Given the rescue AP open with nobody on it and the network still gone
// When ten minutes pass
// Then the device has looked for its network at most 4 times (about 10
//   times today), and never waited more than 3 minutes between two
//   searches.
// A search is a station attempt, connect() for "Net": the only way the
// stub shows the device looking for its network.
// Clauses:
// - AP open: the 10 minutes are counted from the second the AP is up
//   (stepped one second at a time until then), and it stays up
// - nobody on it: AP station count 0 all along
// - network still gone: the stub's network stays absent
// - at most 4: connect() calls in those 600 s, counted -> 10 today fails
// - searches for its own network: each connect() is for "Net"
// - never more than 3 minutes: at every second, at most 180 s since the
//   last search (the AP's opening counts as the start), through the end
//   of the 10 minutes -> a change that stops searching fails
// Cheapest wrong change: stop searching while the AP is open -> the 3
// minute bound fails; keep one a minute -> the count fails.
void test_rescue_searches_at_most_4_times_in_ten_minutes(void) {
    buildDevice(TEN_MINUTES, "rescuepw1");
    connectThenLose();
    HAL::WiFiImpl::setAPStationCountForTest(0);
    const auto& st = HAL::WiFiImpl::stubWifiState();

    int waited = 0;
    while (!apUp() && waited < 660) {
        HAL::Platform::advanceMillisForTest(1000);
        testCore->loop();
        ++waited;
    }
    TEST_ASSERT_TRUE_MESSAGE(apUp(), "the rescue AP did not open after the delay");

    unsigned connects = st.connectCalls;
    unsigned searches = 0;
    int lastSearchAt = 0;
    for (int s = 1; s <= 600; ++s) {
        HAL::Platform::advanceMillisForTest(1000);
        testCore->loop();
        if (st.connectCalls != connects) {
            searches += st.connectCalls - connects;
            connects = st.connectCalls;
            TEST_ASSERT_EQUAL_STRING("Net", st.lastConnectSSID.c_str());
            lastSearchAt = s;
        }
        char msg[80];
        snprintf(msg, sizeof msg, "%d s without a search beside the rescue AP", s - lastSearchAt);
        TEST_ASSERT_TRUE_MESSAGE(s - lastSearchAt <= 180, msg);
    }
    char msg[80];
    snprintf(msg, sizeof msg, "%u searches in ten minutes beside the rescue AP", searches);
    TEST_ASSERT_TRUE_MESSAGE(searches <= 4, msg);
    TEST_ASSERT_TRUE_MESSAGE(apUp(), "the rescue AP closed with the network still gone");
    TEST_ASSERT_EQUAL_UINT(0, HAL::Platform::restartCountForTest);
}

// The network comes back
// Given the rescue AP open with nobody on it
// When the network returns
// Then the device joins it alone within 3 minutes and closes the AP.
// The network returns in the second a search for "Net" has just started,
// the worst moment: that search began before the return and is never
// answered; the stub's network answers only a search started since (it
// links the second after that connect()), so the AP can close only
// through the device's next search of its own, and that one must come
// and link within 180 s of the return.
// Clauses:
// - AP open, nobody on it: openRescue, AP station count 0
// - returns: the second a search for "Net" is seen starting, that search
//   left unanswered
// - joins it alone: a new connect() for "Net" after the return, no
//   settings posted; the station connected, mode Station
// - within 3 minutes: the AP is closed at most 180 s after the return
//   -> a search period over about 178 s fails
// - closes the AP: apUp false; no reboot
// Cheapest wrong change: stop searching while the AP is open -> the AP
// never closes.
void test_rescue_joins_the_returned_network_within_3_minutes(void) {
    openRescue();
    const auto& st = HAL::WiFiImpl::stubWifiState();
    HAL::WiFiImpl::setAPStationCountForTest(0);

    unsigned connects = st.connectCalls;
    int waited = 0;
    while (st.connectCalls == connects && waited < 200) {
        runFor(1000);
        ++waited;
    }
    TEST_ASSERT_GREATER_THAN_UINT_MESSAGE(connects, st.connectCalls, "no search beside the rescue AP");
    TEST_ASSERT_EQUAL_STRING("Net", st.lastConnectSSID.c_str());
    TEST_ASSERT_TRUE(apUp());

    // The network is back from now on, the search just started left
    // unanswered: only a connect() made from here on is answered.
    connects = st.connectCalls;
    bool searched = false;
    int s = 0;
    for (; s < 180 && apUp(); ) {
        ++s;
        HAL::Platform::advanceMillisForTest(1000);
        testCore->loop();
        if (searched) HAL::WiFiImpl::setConnectedForTest(true);
        if (st.connectCalls != connects && st.lastConnectSSID == "Net") searched = true;
    }
    char msg[80];
    snprintf(msg, sizeof msg, "the rescue AP still open %d s after the network came back", s);
    TEST_ASSERT_FALSE_MESSAGE(apUp(), msg);
    TEST_ASSERT_TRUE(searched);
    TEST_ASSERT_TRUE(wifiPtr->isSTAConnected());
    TEST_ASSERT_EQUAL_STRING("Net", st.lastConnectSSID.c_str());
    TEST_ASSERT_EQUAL_INT((int)Mode::Station, (int)HAL::WiFiHAL::getMode());
    TEST_ASSERT_EQUAL_UINT(0, HAL::Platform::restartCountForTest);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_rescue_opens_after_the_delay);
    RUN_TEST(test_short_outage_opens_nothing_and_restarts_the_count);
    RUN_TEST(test_rescue_opens_when_never_connected_since_boot);
    RUN_TEST(test_rescue_keeps_trying_and_closes_when_the_network_returns);
    RUN_TEST(test_rescue_searches_at_most_once_a_minute);
    RUN_TEST(test_rescue_searches_keep_the_ap_heard);
    RUN_TEST(test_a_client_joining_during_a_search_ends_it);
    RUN_TEST(test_a_client_that_keeps_joining_does_not_keep_the_device_off_its_network);
    RUN_TEST(test_a_join_leaves_a_linked_station_alone);
    RUN_TEST(test_rescue_does_not_cut_off_a_connected_phone);
    RUN_TEST(test_new_settings_are_stored_and_the_rescue_ap_closes);
    RUN_TEST(test_the_outage_stores_nothing);
    RUN_TEST(test_no_rescue_ap_without_a_password);
    RUN_TEST(test_no_rescue_ap_with_a_password_under_8_characters);
    RUN_TEST(test_rescue_delay_defaults_to_off);
    RUN_TEST(test_permanent_ap_is_left_as_it_is);
    RUN_TEST(test_rescue_searches_at_most_4_times_in_ten_minutes);
    RUN_TEST(test_rescue_joins_the_returned_network_within_3_minutes);
    return UNITY_END();
}

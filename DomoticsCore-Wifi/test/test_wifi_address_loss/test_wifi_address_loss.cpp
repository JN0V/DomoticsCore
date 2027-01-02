// A loss the Arduino core does not report: the network ends the
// connection with reason 2 ("authentication expired"), and the ESP32
// core leaves its status at "connected" (its STA.cpp, lines 145-160)
// while the station's address is gone, 0.0.0.0. On 2.15.0 the board then
// said it was connected and tried again only after about two minutes.
//
// Driven on the WiFi stub with the stub's clock, one second a loop(), as
// test_wifi_rescue_ap does. The stub's radio is modelled in step():
// - the reason-2 loss: the stub stays "connected" (and its raw status
//   WL_CONNECTED) and its address becomes 0.0.0.0;
// - when the component asks the radio to leave or to join again
//   (disconnect() or connect()), the status leaves "connected", as the
//   core's does when it starts over;
// - a connect() made while the network is up joins it one second later:
//   "connected" and the address 192.168.1.50 again. One made while the
//   network is off joins nothing.
//
// The stub's address is set with HAL::WiFiImpl::setLocalIPForTest(): the
// stub answers 0.0.0.0 for every station today, and the component cannot
// be given a "connected" status with no address beside one with an
// address without it.
//
// The HAL itself must keep saying "connected" after the loss, as the core
// does: loseWithReason2() asserts it, so the connected decision sits in
// the component, not in the stub.

#include <unity.h>
#include <DomoticsCore/Core.h>
#include <DomoticsCore/Logger.h>
#include <DomoticsCore/Wifi.h>
#include <ArduinoJson.h>

#include <memory>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

static const char* const ADDRESS = "192.168.1.50";
static constexpr uint32_t RESCUE_DELAY = 120000;   // 2 minutes

static Core* testCore = nullptr;
static WifiComponent* wifiPtr = nullptr;

// The stub radio's model, on from the loss.
static bool modelOn = false;
static bool networkUp = false;
static unsigned seenConnects = 0;
static unsigned seenDisconnects = 0;
static long joinAt = -1;   // ms; -1: no join coming

void setUp(void) {
    HAL::Platform::setMillisForTest(0);
    HAL::Platform::resetFreeHeapForTest();
    HAL::Platform::resetRestartCountForTest();
    HAL::WiFiImpl::resetWifiStateForTest();
    HAL::WiFiImpl::setStartAPResultForTest(true);  // an AP asked for comes up
    modelOn = false;
    networkUp = false;
    seenConnects = 0;
    seenDisconnects = 0;
    joinAt = -1;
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

// A device with SSID "Net"/"pw", the AP set up on it ("Rescue",
// "rescuepw1"), enableAP off, and the given rescue delay (0 = off). On
// return the deferred mode update has run: station mode, t = 1 s.
static void buildDevice(uint32_t rescueDelay) {
    testCore = new Core();
    auto wifi = std::make_unique<WifiComponent>("Net", "pw");
    WifiConfig cfg = wifi->getConfig();
    cfg.ssid = "Net";
    cfg.password = "pw";
    cfg.autoConnect = true;
    cfg.enableAP = false;
    cfg.apSSID = "Rescue";
    cfg.apPassword = "rescuepw1";
    cfg.rescueAPDelay = rescueDelay;
    wifi->setConfig(cfg);
    wifiPtr = wifi.get();
    testCore->addComponent(std::move(wifi));
    testCore->begin();
    HAL::Platform::advanceMillisForTest(1000);
    testCore->loop();
}

// One second of the device, then the stub radio's answer to what the
// component asked of it in that second.
static void step() {
    HAL::Platform::advanceMillisForTest(1000);
    testCore->loop();
    if (!modelOn) return;
    const auto& st = HAL::WiFiImpl::stubWifiState();
    const long now = (long)HAL::Platform::getMillis();
    const bool joinAsked = st.connectCalls != seenConnects;
    const bool leaveAsked = st.disconnectCalls != seenDisconnects;
    if (joinAsked || leaveAsked) {
        seenConnects = st.connectCalls;
        seenDisconnects = st.disconnectCalls;
        HAL::WiFiImpl::setConnectedForTest(false);
        HAL::WiFiImpl::setRawStatusForTest(WL_DISCONNECTED);
        HAL::WiFiImpl::setLocalIPForTest("0.0.0.0");
        joinAt = (joinAsked && networkUp) ? now + 1000 : -1;
    }
    if (joinAt >= 0 && now >= joinAt && networkUp) {
        joinAt = -1;
        HAL::WiFiImpl::setLocalIPForTest(ADDRESS);
        HAL::WiFiImpl::setRawStatusForTest(WL_CONNECTED);
        HAL::WiFiImpl::setConnectedForTest(true);
    }
}

static void runFor(uint32_t ms) {
    for (uint32_t t = 0; t < ms; t += 1000) step();
}

static bool apUp() {
    return HAL::WiFiImpl::stubWifiState().apActive && wifiPtr->isAPMode();
}

// The station joins "Net" and gets its address.
static void connectWithAddress() {
    HAL::WiFiImpl::setLocalIPForTest(ADDRESS);
    HAL::WiFiImpl::setRawStatusForTest(WL_CONNECTED);
    HAL::WiFiImpl::setConnectedForTest(true);
    runFor(3000);
    TEST_ASSERT_TRUE_MESSAGE(wifiPtr->isSTAConnected(), "setup: the station did not connect");
    TEST_ASSERT_EQUAL_STRING(ADDRESS, wifiPtr->getLocalIP().c_str());
}

// The network ends the connection with reason 2 and is off: the core
// keeps "connected", the address is gone. The outage starts now.
// The HAL, as the core, still says "connected" with WL_CONNECTED and
// the address 0.0.0.0: asserted here, so only the component can tell.
static void loseWithReason2() {
    const auto& st = HAL::WiFiImpl::stubWifiState();
    HAL::WiFiImpl::setLocalIPForTest("0.0.0.0");   // status left connected
    TEST_ASSERT_TRUE_MESSAGE(HAL::WiFiHAL::isConnected(),
        "setup: the HAL must still say connected after a reason-2 loss, as the core does");
    TEST_ASSERT_EQUAL_UINT8_MESSAGE(WL_CONNECTED, HAL::WiFiHAL::getRawStatus(),
        "setup: the raw status must stay WL_CONNECTED after a reason-2 loss");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("0.0.0.0", HAL::WiFiHAL::getLocalIP().c_str(),
        "setup: the HAL must answer the address 0.0.0.0 after a reason-2 loss");
    seenConnects = st.connectCalls;
    seenDisconnects = st.disconnectCalls;
    networkUp = false;
    joinAt = -1;
    modelOn = true;
}

// Loss seen
// Given a board connected to Wi-Fi ("Net", address 192.168.1.50)
// When the network ends the connection with reason 2: the core's status
//   stays "connected", the address becomes 0.0.0.0, the network stays off
// Then the board says it is disconnected within seconds.
// Clauses:
// - connected: the setup asserts isSTAConnected() with its address
// - reason 2: loseWithReason2() asserts the HAL still says connected,
//   WL_CONNECTED, with the address 0.0.0.0
// - says disconnected: isSTAConnected() false (what the WiFi page and
//   System read) and getNetworkInfo()'s "sta_connected" false
// - within seconds: by 5 s after the loss (against the 116 s seen)
// Cheapest wrong change: change nothing (trust the core's status) ->
//   isSTAConnected() stays true and the first assertion fails. Making
//   the stub's isConnected() check the address fails the setup's check.
void test_reason_2_loss_is_seen_within_seconds(void) {
    buildDevice(0);
    connectWithAddress();
    loseWithReason2();

    int seenAt = -1;
    for (int s = 1; s <= 5; ++s) {
        step();
        if (!wifiPtr->isSTAConnected()) { seenAt = s; break; }
    }
    TEST_ASSERT_TRUE_MESSAGE(seenAt > 0,
        "the board still says connected 5 s after a loss that left it no address");

    JsonDocument info;
    TEST_ASSERT_FALSE(deserializeJson(info, wifiPtr->getNetworkInfo()));
    TEST_ASSERT_FALSE_MESSAGE(info["sta_connected"].as<bool>(),
        "the network info still says the station is connected");
}

// Network back
// Given that loss (reason 2, the status left "connected", no address)
// When the network is back 5 s after the loss
// Then the board is connected again within 30 s.
// Clauses:
// - that loss: loseWithReason2() asserts the HAL still says connected
// - back after 5 s: the stub's network answers joins from 5 s after the
//   loss on, not before
// - connected again: isSTAConnected() true with the address 192.168.1.50
//   again, which only a connect() made after the network is back gives
// - the board's own attempt: a connect() for "Net" after the network
//   came back
// - within 30 s: of the network being back
// Cheapest wrong change: report disconnected but never try again ->
//   the address stays 0.0.0.0 and the first assertion fails.
void test_reason_2_loss_rejoins_within_30_s_of_the_network_back(void) {
    buildDevice(0);
    connectWithAddress();
    loseWithReason2();
    const auto& st = HAL::WiFiImpl::stubWifiState();

    runFor(5000);
    networkUp = true;
    const unsigned connectsAtBack = st.connectCalls;

    int backAt = -1;
    for (int s = 1; s <= 30; ++s) {
        step();
        if (wifiPtr->isSTAConnected() && wifiPtr->getLocalIP() == String(ADDRESS)) {
            backAt = s;
            break;
        }
    }
    TEST_ASSERT_TRUE_MESSAGE(backAt > 0,
        "the board was not connected with its address within 30 s of the network back");
    TEST_ASSERT_GREATER_THAN_UINT_MESSAGE(connectsAtBack, st.connectCalls,
        "no connection attempt after the network came back");
    TEST_ASSERT_EQUAL_STRING("Net", st.lastConnectSSID.c_str());
}

// Rescue access point
// Given that loss (reason 2, no address) and a network that stays off,
//   with a rescue delay of 2 minutes and the AP "Rescue" set up
// When the rescue delay has passed since the loss
// Then the rescue access point opens.
// Clauses:
// - that loss: loseWithReason2() asserts the HAL still says connected
// - stays off: no connect() ever joins
// - not before the delay: the AP is still closed 5 s before the delay
//   runs out
// - since the loss: the AP is up by 2 min 20 s after the loss (the delay
//   and one attempt's 15 s timeout of slack, as test_wifi_rescue_ap)
// - the rescue AP: "Rescue", with its password, and isRescueAPOpen()
// - the station still lost: isSTAConnected() false
// Cheapest wrong change: fix the connected decision in isSTAConnected()
//   alone and leave the rescue count on the core's status -> no AP.
//   Opening the AP as soon as the address is gone fails the "not
//   before" assertion.
void test_reason_2_loss_opens_the_rescue_ap_after_its_delay(void) {
    buildDevice(RESCUE_DELAY);
    connectWithAddress();
    loseWithReason2();
    const auto& st = HAL::WiFiImpl::stubWifiState();

    runFor(RESCUE_DELAY - 5000);
    TEST_ASSERT_FALSE_MESSAGE(apUp(),
        "the rescue AP opened before the rescue delay had passed since the loss");

    runFor(25000);
    TEST_ASSERT_TRUE_MESSAGE(apUp(),
        "the rescue AP did not open a rescue delay after a loss that left no address");
    TEST_ASSERT_TRUE(wifiPtr->isRescueAPOpen());
    TEST_ASSERT_EQUAL_STRING("Rescue", st.apSSID.c_str());
    TEST_ASSERT_FALSE_MESSAGE(st.lastAPPasswordWasNull, "the rescue AP was opened without its password");
    TEST_ASSERT_FALSE(wifiPtr->isSTAConnected());
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_reason_2_loss_is_seen_within_seconds);
    RUN_TEST(test_reason_2_loss_rejoins_within_30_s_of_the_network_back);
    RUN_TEST(test_reason_2_loss_opens_the_rescue_ap_after_its_delay);
    return UNITY_END();
}

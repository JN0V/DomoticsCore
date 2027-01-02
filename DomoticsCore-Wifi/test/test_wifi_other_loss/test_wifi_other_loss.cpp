// A loss the Arduino core does report: the station's status leaves
// "connected" (here WL_CONNECTION_LOST). The board joins again as fast as
// it does today: this suite guards it while the connected decision
// changes for the loss that leaves the status at "connected".
//
// Driven on the WiFi stub with the stub's clock, one second a loop(), as
// test_wifi_rescue_ap does. Measured on the stub today: an attempt at
// "Net" within the reconnect interval (5 s) of the loss, and the board
// connected at the first loop() after the network answers.

#include <unity.h>
#include <DomoticsCore/Core.h>
#include <DomoticsCore/Logger.h>
#include <DomoticsCore/Wifi.h>

#include <memory>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

static Core* testCore = nullptr;
static WifiComponent* wifiPtr = nullptr;

void setUp(void) {
    HAL::Platform::setMillisForTest(0);
    HAL::Platform::resetFreeHeapForTest();
    HAL::Platform::resetRestartCountForTest();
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
    HAL::WiFiImpl::resetScanForTest();
    HAL::Platform::resetMillisForTest();
    HAL::Platform::resetFreeHeapForTest();
    HAL::Platform::resetRestartCountForTest();
}

static void runFor(uint32_t ms) {
    for (uint32_t t = 0; t < ms; t += 1000) {
        HAL::Platform::advanceMillisForTest(1000);
        testCore->loop();
    }
}

// Other losses as today
// Given a board connected to "Net", which loses it with another reason
//   than 2: the core's status leaves "connected"
// When the network is back, 5 s after the loss
// Then the board joins again as fast as on 2.15.0.
// Clauses:
// - another reason: the stub's status goes to "not connected"
//   (WL_CONNECTION_LOST)
// - it keeps trying as today: a connect() for "Net" within the 5 s of
//   the outage (one reconnect interval)
// - as fast: isSTAConnected() true at the first loop() after the network
//   answers, as on the stub today
// Cheapest wrong change: wait longer before the first attempt after a
//   loss -> no connect() in the 5 s.
void test_other_loss_rejoins_as_today(void) {
    testCore = new Core();
    auto wifi = std::make_unique<WifiComponent>("Net", "pw");
    wifiPtr = wifi.get();
    testCore->addComponent(std::move(wifi));
    testCore->begin();
    HAL::Platform::advanceMillisForTest(1000);
    testCore->loop();

    HAL::WiFiImpl::setRawStatusForTest(WL_CONNECTED);
    HAL::WiFiImpl::setConnectedForTest(true);
    runFor(3000);
    TEST_ASSERT_TRUE_MESSAGE(wifiPtr->isSTAConnected(), "setup: the station did not connect");

    const auto& st = HAL::WiFiImpl::stubWifiState();
    const unsigned connectsAtLoss = st.connectCalls;
    HAL::WiFiImpl::setRawStatusForTest(WL_CONNECTION_LOST);
    HAL::WiFiImpl::setConnectedForTest(false);
    runFor(5000);
    TEST_ASSERT_FALSE(wifiPtr->isSTAConnected());
    TEST_ASSERT_GREATER_THAN_UINT_MESSAGE(connectsAtLoss, st.connectCalls,
        "no attempt within the reconnect interval of the loss");
    TEST_ASSERT_EQUAL_STRING("Net", st.lastConnectSSID.c_str());

    HAL::WiFiImpl::setRawStatusForTest(WL_CONNECTED);
    HAL::WiFiImpl::setConnectedForTest(true);
    runFor(1000);
    TEST_ASSERT_TRUE_MESSAGE(wifiPtr->isSTAConnected(),
        "not connected at the first loop after the network answered");
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_other_loss_rejoins_as_today);
    return UNITY_END();
}

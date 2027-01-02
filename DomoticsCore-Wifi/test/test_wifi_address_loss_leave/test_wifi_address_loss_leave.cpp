// After a reason-2 loss (#621) the core's status stays "connected" with no
// address. The ESP32 core's WiFi.begin() with the same settings returns at
// once on a "connected" status, so an attempt made as it is would join
// nothing on a board: the component must make the station leave first.
// test_wifi_address_loss's stub radio starts over on connect() alone, so it
// cannot see this; here the stub stays "connected" and the order of the
// calls is read.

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

static void runFor(uint32_t ms) {
    for (uint32_t t = 0; t < ms; t += 1000) {
        HAL::Platform::advanceMillisForTest(1000);
        testCore->loop();
    }
}

static void buildConnected() {
    testCore = new Core();
    auto wifi = std::make_unique<WifiComponent>("Net", "pw");
    wifiPtr = wifi.get();
    testCore->addComponent(std::move(wifi));
    testCore->begin();
    runFor(1000);
    HAL::WiFiImpl::setLocalIPForTest("192.168.1.50");
    HAL::WiFiImpl::setRawStatusForTest(WL_CONNECTED);
    HAL::WiFiImpl::setConnectedForTest(true);
    runFor(3000);
    TEST_ASSERT_TRUE_MESSAGE(wifiPtr->isSTAConnected(), "setup: the station did not connect");
}

// The address gone, the status left "connected": within one reconnect
// interval a disconnect() comes with the connect() for "Net".
void test_the_station_leaves_before_it_joins_again(void) {
    buildConnected();
    const auto& st = HAL::WiFiImpl::stubWifiState();
    const unsigned connects = st.connectCalls;
    const unsigned disconnects = st.disconnectCalls;

    HAL::WiFiImpl::setLocalIPForTest("0.0.0.0");   // status left connected
    runFor(6000);

    TEST_ASSERT_FALSE(wifiPtr->isSTAConnected());
    TEST_ASSERT_GREATER_THAN_UINT_MESSAGE(connects, st.connectCalls,
        "no attempt within the reconnect interval of the loss");
    TEST_ASSERT_GREATER_THAN_UINT_MESSAGE(disconnects, st.disconnectCalls,
        "the station was not made to leave before the attempt: the core's begin() would do nothing");
    TEST_ASSERT_EQUAL_STRING("Net", st.lastConnectSSID.c_str());
}

// The address back (the same connection answered again): connected, and
// the count of the loss is over.
void test_an_address_back_is_connected_again(void) {
    buildConnected();
    HAL::WiFiImpl::setLocalIPForTest("0.0.0.0");
    runFor(2000);
    TEST_ASSERT_FALSE(wifiPtr->isSTAConnected());

    HAL::WiFiImpl::setLocalIPForTest("192.168.1.50");
    runFor(1000);
    TEST_ASSERT_TRUE(wifiPtr->isSTAConnected());
    TEST_ASSERT_EQUAL_STRING("192.168.1.50", wifiPtr->getLocalIP().c_str());
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_the_station_leaves_before_it_joins_again);
    RUN_TEST(test_an_address_back_is_connected_again);
    return UNITY_END();
}

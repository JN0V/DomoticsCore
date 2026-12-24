/**
 * @file test_wifi_page_network_boot.cpp
 * @brief Beside wifi_page_network: what the stub hides there.
 *
 * - The boot where the page's network wins: begin() has already started an
 *   attempt on the firmware's network; the device must drop it, not stay on
 *   that network while it is up.
 * - "Joined" is a connection after an attempt on the saved network: a
 *   station still on the network it was on at the save is not it.
 *
 * A real System with WiFi, Storage, SystemInfo and WebUI on the stubs; a
 * reboot is a new System on the storage the last one left.
 */

#include <unity.h>
#include <DomoticsCore/System.h>

#include <cstring>
#include <memory>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

namespace {

const char* const kNamespace = "wifiboot";

SystemConfig firmware(const char* ssid, const char* password) {
    SystemConfig cfg;
    cfg.deviceName = "Panel";
    cfg.wifiSSID = ssid;
    cfg.wifiPassword = password;
    cfg.enableLED = false;
    cfg.enableConsole = false;
    cfg.enableStorage = true;
    cfg.storageNamespace = kNamespace;
    cfg.enableWebUI = true;
    cfg.enableSystemInfo = true;
    cfg.loopWatchdogSeconds = 0;
    return cfg;
}

std::unique_ptr<System> g_sys;

System& boot(const SystemConfig& cfg) {
    g_sys.reset();
    g_sys.reset(new System(cfg));
    TEST_ASSERT_TRUE_MESSAGE(g_sys->begin(), "the System did not start");
    return *g_sys;
}

void run(System& sys, unsigned seconds) {
    for (unsigned i = 0; i < seconds * 10; ++i) {
        HAL::Platform::advanceMillisForTest(100);
        sys.loop();
    }
}

bool post(const char* field, const char* value) {
    RecordedRoute* tokenRoute = AsyncWebServer::findRouteAnywhere("/api/ui/token");
    TEST_ASSERT_NOT_NULL(tokenRoute);
    AsyncWebServerRequest tokenReq;
    tokenRoute->handler(&tokenReq);
    JsonDocument tok;
    deserializeJson(tok, tokenReq.sentBody.c_str());
    const char* token = tok["token"] | "";

    RecordedRoute* action = AsyncWebServer::findRouteAnywhere("/api/ui/action");
    TEST_ASSERT_NOT_NULL(action);
    AsyncWebServerRequest req;
    req.setUrl("/api/ui/action");
    req.setMethod(HTTP_POST);
    req.addHeader("X-DC-Token", String(token));
    req.addParam("contextId", "wifi_settings");
    req.addParam("field", field);
    req.addParam("value", value);
    action->handler(&req);
    return strstr(req.sentBody.c_str(), "\"success\":true") != nullptr;
}

void save(const char* ssid, const char* password) {
    TEST_ASSERT_TRUE(post("ssid", ssid));
    TEST_ASSERT_TRUE(post("sta_password", password));
    TEST_ASSERT_TRUE(post("wifi_enabled", "true"));
}

}  // namespace

void setUp() {
    g_sys.reset();
    HAL::RAMOnlyStorage::forgetPersistedForTest();
    HAL::RAMOnlyStorage::persistAcrossInstancesForTest = true;
    HAL::Platform::setMillisForTest(1000);
    HAL::WiFiImpl::resetWifiStateForTest();
}

void tearDown() {
    g_sys.reset();
    HAL::RAMOnlyStorage::persistAcrossInstancesForTest = false;
    HAL::RAMOnlyStorage::forgetPersistedForTest();
    HAL::WiFiImpl::resetWifiStateForTest();
    HAL::Platform::resetMillisForTest();
    HAL::Platform::resetFreeHeapForTest();
}

// Cafe saved and joined; at the reboot Net is still up. The attempt begin()
// made on Net is dropped and the station is sent to Cafe before begin()
// returns: on the stub the station never leaves "connected", so without the
// drop no attempt on Cafe would follow at all.
void test_the_firmware_attempt_is_dropped_when_the_joined_network_wins() {
    HAL::WiFiImpl::setConnectedForTest(true);
    System& first = boot(firmware("Net", "net-pass"));
    run(first, 3);
    HAL::WiFiImpl::setConnectedForTest(false);
    save("Cafe", "cafe-pass");
    for (int i = 0; i < 40 && HAL::WiFiImpl::stubWifiState().lastConnectSSID != String("Cafe"); ++i) run(first, 1);
    TEST_ASSERT_EQUAL_STRING("Cafe", HAL::WiFiImpl::stubWifiState().lastConnectSSID.c_str());
    HAL::WiFiImpl::setConnectedForTest(true);
    run(first, 5);

    HAL::WiFiImpl::setConnectedForTest(true);   // Net up, as Cafe
    const auto& s = HAL::WiFiImpl::stubWifiState();
    const unsigned disconnectsBefore = s.disconnectCalls;
    const unsigned connectsBefore = s.connectCalls;
    System& d = boot(firmware("Net", "net-pass"));
    TEST_ASSERT_EQUAL_UINT_MESSAGE(connectsBefore + 2, s.connectCalls,
                                   "begin(): one attempt on Net, then one on Cafe");
    TEST_ASSERT_TRUE_MESSAGE(s.disconnectCalls > disconnectsBefore, "the attempt on Net was not dropped");
    TEST_ASSERT_EQUAL_STRING("Cafe", s.lastConnectSSID.c_str());
    TEST_ASSERT_EQUAL_STRING("cafe-pass", s.lastConnectPassword.c_str());
    run(d, 30);
    TEST_ASSERT_EQUAL_STRING("Cafe", d.getWiFi()->getConfiguredSSID().c_str());
    TEST_ASSERT_TRUE(d.getWiFi()->getConfig().autoConnect);
}

// Cafe saved while Net stays up: the station says connected, but no attempt
// went to Cafe. That is not joining it: the next boot is on Net.
void test_a_station_left_on_the_old_network_has_not_joined_the_saved_one() {
    HAL::WiFiImpl::setConnectedForTest(true);
    System& first = boot(firmware("Net", "net-pass"));
    run(first, 3);
    const unsigned connectsBefore = HAL::WiFiImpl::stubWifiState().connectCalls;
    save("Cafe", "cafe-pass");
    run(first, 300);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(connectsBefore, HAL::WiFiImpl::stubWifiState().connectCalls,
                                   "the fixture: an attempt went to Cafe");
    TEST_ASSERT_EQUAL_STRING("Cafe", first.getWiFi()->getConfiguredSSID().c_str());

    HAL::WiFiImpl::setConnectedForTest(false);
    System& d = boot(firmware("Net", "net-pass"));
    run(d, 10);
    TEST_ASSERT_EQUAL_STRING("Net", d.getWiFi()->getConfiguredSSID().c_str());
    TEST_ASSERT_EQUAL_STRING("Net", HAL::WiFiImpl::stubWifiState().lastConnectSSID.c_str());
}

// The same with "Enable Access Point" ticked and the heap of an ESP8266:
// the mode update stops the AP and arms the STA fallback timer without an
// attempt, and that timer reports the station still on Net as connected.
// No attempt went to Cafe: not joined, the next boot is on Net.
void test_a_station_left_on_the_old_network_beside_the_ap_has_not_joined_the_saved_one() {
    HAL::WiFiImpl::setConnectedForTest(true);
    System& first = boot(firmware("Net", "net-pass"));
    run(first, 3);
    HAL::Platform::setFreeHeapForTest(8000);   // under 10 KB: the STA fallback path
    TEST_ASSERT_TRUE(post("ap_enabled", "true"));
    run(first, 3);
    const unsigned connectsBefore = HAL::WiFiImpl::stubWifiState().connectCalls;
    save("Cafe", "cafe-pass");
    run(first, 60);
    HAL::Platform::resetFreeHeapForTest();
    TEST_ASSERT_EQUAL_UINT_MESSAGE(connectsBefore, HAL::WiFiImpl::stubWifiState().connectCalls,
                                   "the fixture: an attempt went to Cafe");
    TEST_ASSERT_EQUAL_STRING("Cafe", first.getWiFi()->getConfiguredSSID().c_str());
    TEST_ASSERT_TRUE(first.getWiFi()->isWifiEnabled());

    HAL::WiFiImpl::setConnectedForTest(false);
    System& d = boot(firmware("Net", "net-pass"));
    run(d, 10);
    TEST_ASSERT_EQUAL_STRING("Net", d.getWiFi()->getConfiguredSSID().c_str());
    TEST_ASSERT_EQUAL_STRING("Net", HAL::WiFiImpl::stubWifiState().lastConnectSSID.c_str());
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_the_firmware_attempt_is_dropped_when_the_joined_network_wins);
    RUN_TEST(test_a_station_left_on_the_old_network_has_not_joined_the_saved_one);
    RUN_TEST(test_a_station_left_on_the_old_network_beside_the_ap_has_not_joined_the_saved_one);
    return UNITY_END();
}

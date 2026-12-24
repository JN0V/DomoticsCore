// The rescue access point seen from the WiFi page, and with a phone on it.
//
// test_wifi_rescue_ap holds one test per scenario of the issue; this suite
// covers what those leave open: the delay set from the settings card, the
// automatic attempts waiting while a phone is on the rescue AP, the new
// settings saved from that phone tried at once without cutting it off, and
// the rescue AP closed when its delay is turned off. Same stub, same clock:
// one second a loop().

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

using HAL::WiFiHAL::Mode;

static constexpr uint32_t TEN_MINUTES = 600000;

static Core* testCore = nullptr;
static WifiComponent* wifiPtr = nullptr;
static std::vector<WifiConfig> saves;

static void captureSave(const WifiConfig& cfg) { saves.push_back(cfg); }

void setUp(void) {
    HAL::Platform::setMillisForTest(0);
    HAL::Platform::resetFreeHeapForTest();
    HAL::Platform::resetRestartCountForTest();
    HAL::WiFiImpl::resetWifiStateForTest();
    HAL::WiFiImpl::setStartAPResultForTest(true);
    saves.clear();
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

static void buildDevice(uint32_t rescueDelay) {
    testCore = new Core();
    auto wifi = std::make_unique<WifiComponent>("Net", "pw");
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

static String post(WifiWebUI& page, const String& field, const String& value) {
    std::map<String, String> params;
    params["field"] = field;
    params["value"] = value;
    return page.handleWebUIRequest("wifi_settings", "/api/wifi", "POST", params);
}

// The settings card sets the delay in minutes; the save carries it in ms,
// and the page reads it back in minutes. A value past a day is refused.
void test_the_card_sets_the_rescue_delay(void) {
    buildDevice(0);
    WifiWebUI page(wifiPtr);

    String r = post(page, "rescue_delay", "10");
    TEST_ASSERT_TRUE_MESSAGE(r.indexOf("\"success\":true") >= 0, r.c_str());
    TEST_ASSERT_EQUAL_UINT32(TEN_MINUTES, wifiPtr->getRescueAPDelay());
    TEST_ASSERT_TRUE(page.getWebUIData("wifi_settings").indexOf("\"rescue_delay\":10") >= 0);

    runFor(1000);
    TEST_ASSERT_FALSE(saves.empty());
    TEST_ASSERT_EQUAL_UINT32(TEN_MINUTES, saves.back().rescueAPDelay);

    r = post(page, "rescue_delay", "1441");
    TEST_ASSERT_TRUE(r.indexOf("\"success\":false") >= 0);
    r = post(page, "rescue_delay", "ten");
    TEST_ASSERT_TRUE(r.indexOf("\"success\":false") >= 0);
    TEST_ASSERT_EQUAL_UINT32(TEN_MINUTES, wifiPtr->getRescueAPDelay());

    // Set from the card, it opens the rescue AP as the config field does.
    runFor(TEN_MINUTES + 20000);
    TEST_ASSERT_TRUE(apUp());
    TEST_ASSERT_TRUE(page.getWebUIData("wifi_status").indexOf("dc-wifi-ap") >= 0);
}

// Without an AP password, or one under 8 characters, the card refuses a
// delay, says why, and keeps the delay off; 0 stays accepted.
void test_the_card_refuses_a_delay_without_a_valid_ap_password(void) {
    const char* passwords[] = {"", "short12"};
    for (const char* pw : passwords) {
        buildDevice(0);
        wifiPtr->setAPCredentials("Rescue", pw);
        WifiWebUI page(wifiPtr);

        String r = post(page, "rescue_delay", "5");
        TEST_ASSERT_TRUE_MESSAGE(r.indexOf("\"success\":false") >= 0, r.c_str());
        TEST_ASSERT_TRUE_MESSAGE(r.indexOf("8 characters") >= 0, r.c_str());
        TEST_ASSERT_EQUAL_UINT32(0, wifiPtr->getRescueAPDelay());
        TEST_ASSERT_TRUE(page.getWebUIData("wifi_settings").indexOf("\"rescue_delay\":0") >= 0);

        r = post(page, "rescue_delay", "0");
        TEST_ASSERT_TRUE_MESSAGE(r.indexOf("\"success\":true") >= 0, r.c_str());

        runFor(6 * 60000);
        TEST_ASSERT_FALSE(apUp());
        tearDown();
        setUp();
    }
}

// With a phone on the rescue AP the automatic attempts wait; the settings
// it saves are tried at once, beside the AP, which stays up until the
// station connects.
void test_new_settings_from_a_phone_on_the_rescue_ap(void) {
    buildDevice(TEN_MINUTES);
    runFor(TEN_MINUTES + 20000);
    TEST_ASSERT_TRUE(apUp());
    const auto& st = HAL::WiFiImpl::stubWifiState();

    HAL::WiFiImpl::setAPStationCountForTest(1);
    runFor(20000);                                  // the attempt under way ends
    const unsigned connectBefore = st.connectCalls;
    runFor(120000);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(connectBefore, st.connectCalls,
                                   "an automatic attempt ran with a phone on the rescue AP");

    WifiWebUI page(wifiPtr);
    // One Save of the card, as the page sends it (#465)
    post(page, "save", "{\"ssid\":\"NewNet\",\"sta_password\":\"newpass12\",\"wifi_enabled\":true}");
    const unsigned stopBefore = st.stopAPCalls;
    runFor(2000);
    TEST_ASSERT_EQUAL_UINT(connectBefore + 1, st.connectCalls);
    TEST_ASSERT_EQUAL_STRING("NewNet", st.lastConnectSSID.c_str());
    TEST_ASSERT_TRUE_MESSAGE(apUp(), "saving the settings cut the phone off");
    TEST_ASSERT_EQUAL_UINT(stopBefore, st.stopAPCalls);
    TEST_ASSERT_FALSE(saves.empty());
    TEST_ASSERT_FALSE(saves.back().enableAP);

    HAL::WiFiImpl::setConnectedForTest(true);
    runFor(2000);
    TEST_ASSERT_FALSE(apUp());
    TEST_ASSERT_EQUAL_INT((int)Mode::Station, (int)HAL::WiFiHAL::getMode());
}

// A phone left on the rescue AP holds the automatic attempts one rescue
// delay at most: past it the station tries again, and when its network is
// back it connects and the rescue AP closes, phone or not.
void test_a_phone_left_on_the_rescue_ap_holds_attempts_one_delay_at_most(void) {
    buildDevice(TEN_MINUTES);
    runFor(TEN_MINUTES + 20000);
    TEST_ASSERT_TRUE(apUp());
    const auto& st = HAL::WiFiImpl::stubWifiState();

    HAL::WiFiImpl::setAPStationCountForTest(1);
    runFor(20000);                                  // the attempt under way ends
    const unsigned connectBefore = st.connectCalls;
    runFor(TEN_MINUTES - 60000);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(connectBefore, st.connectCalls,
                                   "the phone was not given its rescue delay");

    runFor(60000);
    TEST_ASSERT_GREATER_THAN_UINT_MESSAGE(connectBefore, st.connectCalls,
                                          "a phone left on the rescue AP held the attempts past the delay");
    TEST_ASSERT_EQUAL_STRING("Net", st.lastConnectSSID.c_str());

    HAL::WiFiImpl::setConnectedForTest(true);
    runFor(TEN_MINUTES + 20000);
    TEST_ASSERT_TRUE(wifiPtr->isSTAConnected());
    TEST_ASSERT_FALSE_MESSAGE(apUp(), "the rescue AP stayed open with the network back");
}

// The delay turned off while the rescue AP is open closes it; the station
// keeps trying.
void test_turning_the_delay_off_closes_the_rescue_ap(void) {
    buildDevice(TEN_MINUTES);
    runFor(TEN_MINUTES + 20000);
    TEST_ASSERT_TRUE(apUp());
    TEST_ASSERT_TRUE(wifiPtr->isRescueAPOpen());

    wifiPtr->setRescueAPDelay(0);
    runFor(1000);
    TEST_ASSERT_FALSE(apUp());
    TEST_ASSERT_FALSE(wifiPtr->isRescueAPOpen());
    const unsigned connectBefore = HAL::WiFiImpl::stubWifiState().connectCalls;
    runFor(60000);
    TEST_ASSERT_GREATER_THAN_UINT(connectBefore, HAL::WiFiImpl::stubWifiState().connectCalls);
}

// The permanent AP turned on from the page while the rescue AP is open
// takes it over: it is the permanent one from then on, and is saved so.
void test_the_permanent_ap_takes_the_rescue_ap_over(void) {
    buildDevice(TEN_MINUTES);
    runFor(TEN_MINUTES + 20000);
    TEST_ASSERT_TRUE(wifiPtr->isRescueAPOpen());

    WifiWebUI page(wifiPtr);
    post(page, "ap_enabled", "true");
    runFor(1000);
    TEST_ASSERT_FALSE(wifiPtr->isRescueAPOpen());
    TEST_ASSERT_TRUE(wifiPtr->isAPEnabled());
    TEST_ASSERT_TRUE(apUp());

    HAL::WiFiImpl::setConnectedForTest(true);
    runFor(30000);
    TEST_ASSERT_TRUE_MESSAGE(apUp(), "the rescue logic closed the AP made permanent");
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_the_card_sets_the_rescue_delay);
    RUN_TEST(test_the_card_refuses_a_delay_without_a_valid_ap_password);
    RUN_TEST(test_new_settings_from_a_phone_on_the_rescue_ap);
    RUN_TEST(test_a_phone_left_on_the_rescue_ap_holds_attempts_one_delay_at_most);
    RUN_TEST(test_turning_the_delay_off_closes_the_rescue_ap);
    RUN_TEST(test_the_permanent_ap_takes_the_rescue_ap_over);
    return UNITY_END();
}

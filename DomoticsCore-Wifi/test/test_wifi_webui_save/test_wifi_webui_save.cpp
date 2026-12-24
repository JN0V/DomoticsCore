// One Save of the WiFi card is one request (#465): field "save", a JSON
// object of the fields the person changed. The device takes them together,
// or refuses them all; nothing waits for a field that may follow.
//
// As test_wifi_webui_apply: requests go through handleWebUIRequest(), the
// loop runs on the stub clock, 100 ms a loop; attempts are read from the
// WiFi stub's record of connect() after each loop, and what is stored is
// what the save callback is handed.

#include <unity.h>
#include <DomoticsCore/Core.h>
#include <DomoticsCore/Wifi.h>
#include <DomoticsCore/WifiWebUI.h>
#include <DomoticsCore/WebUI/StreamingContextSerializer.h>

#include <map>
#include <memory>
#include <vector>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;
using namespace DomoticsCore::Components::WebUI;

struct Attempt {
    String ssid;
    String password;
};

static Core* testCore = nullptr;
static WifiComponent* wifiPtr = nullptr;
static WifiWebUI* page = nullptr;
static std::vector<WifiConfig> saves;
static std::vector<Attempt> attempts;
static unsigned int seenCalls = 0;

static void captureSave(const WifiConfig& cfg) { saves.push_back(cfg); }

void setUp(void) {
    HAL::Platform::setMillisForTest(0);
    HAL::Platform::resetFreeHeapForTest();
    HAL::WiFiImpl::resetWifiStateForTest();
    saves.clear();
    attempts.clear();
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
}

// A device set to Home / home-pass, connected, one loop run; the page on it.
static void buildDevice() {
    HAL::WiFiImpl::setConnectedForTest(true);
    testCore = new Core();
    auto wifi = std::make_unique<WifiComponent>("Home", "home-pass");
    wifi->setConfigSaveCallback(captureSave);
    wifiPtr = wifi.get();
    testCore->addComponent(std::move(wifi));
    testCore->begin();
    HAL::Platform::advanceMillisForTest(1000);
    testCore->loop();
    page = new WifiWebUI(wifiPtr);
    seenCalls = HAL::WiFiImpl::stubWifiState().connectCalls;
    saves.clear();
    attempts.clear();
}

static void runFor(uint32_t ms) {
    const auto& st = HAL::WiFiImpl::stubWifiState();
    for (uint32_t t = 0; t < ms; t += 100) {
        HAL::Platform::advanceMillisForTest(100);
        testCore->loop();
        if (st.connectCalls != seenCalls) {
            seenCalls = st.connectCalls;
            attempts.push_back({st.lastConnectSSID, st.lastConnectPassword});
        }
    }
}

static String post(const String& field, const String& value) {
    std::map<String, String> params;
    params["field"] = field;
    params["value"] = value;
    return page->handleWebUIRequest("wifi_settings", "/api/wifi", "POST", params);
}

static String save(const String& json) { return post("save", json); }

static bool accepted(const String& r) { return r.indexOf("\"success\":true") >= 0; }

// The card declares the save of one request: the page reads it in the schema.
void test_the_card_asks_the_page_for_one_request_a_save(void) {
    buildDevice();
    bool found = false;
    page->forEachContext([&](const WebUIContext& ctx) {
        if (String(ctx.getContextIdCStr()) == "wifi_settings") {
            found = true;
            TEST_ASSERT_TRUE_MESSAGE(ctx.saveTogether, "the WiFi card does not ask for one request a save");
            // As the schema route writes it for the page.
            std::string json;
            TEST_ASSERT_TRUE(StreamingContextSerializer::serializeTo(ctx,
                [&json](const uint8_t* b, size_t n) { json.append(reinterpret_cast<const char*>(b), n); return true; }));
            TEST_ASSERT_TRUE_MESSAGE(json.find("\"saveTogether\":true") != std::string::npos, json.c_str());
        } else {
            TEST_ASSERT_FALSE(ctx.saveTogether);
        }
        return true;
    });
    TEST_ASSERT_TRUE(found);
}

// Slow link: the save holds the name and the password; whatever the time
// between the save and the loops, Cafe is never tried nor stored without it.
void test_a_save_never_tries_nor_stores_the_name_without_its_password(void) {
    buildDevice();
    HAL::WiFiImpl::setConnectedForTest(false);
    TEST_ASSERT_TRUE(accepted(save("{\"sta_password\":\"cafe-pass\",\"ssid\":\"Cafe\"}")));
    runFor(20000);

    TEST_ASSERT_FALSE_MESSAGE(attempts.empty(), "Cafe was never tried");
    for (const auto& a : attempts) {
        TEST_ASSERT_EQUAL_STRING("Cafe", a.ssid.c_str());
        TEST_ASSERT_EQUAL_STRING("cafe-pass", a.password.c_str());
    }
    TEST_ASSERT_FALSE(saves.empty());
    for (const auto& s : saves) {
        TEST_ASSERT_FALSE_MESSAGE(s.ssid == "Cafe" && s.password != "cafe-pass",
                                  "Cafe was stored without its password");
    }
    TEST_ASSERT_EQUAL_STRING("Cafe", saves.back().ssid.c_str());
    TEST_ASSERT_EQUAL_STRING("cafe-pass", saves.back().password.c_str());
}

// Two saves in a row, 1.5 s apart: Library with library-pass only is tried
// and stored once the second is taken; cafe-pass never goes with Library.
void test_two_saves_in_a_row_end_on_the_second_alone(void) {
    buildDevice();
    HAL::WiFiImpl::setConnectedForTest(false);
    TEST_ASSERT_TRUE(accepted(save("{\"ssid\":\"Cafe\",\"sta_password\":\"cafe-pass\"}")));
    runFor(1500);
    const size_t secondAt = attempts.size();
    const size_t savesAt = saves.size();
    TEST_ASSERT_TRUE(accepted(save("{\"ssid\":\"Library\",\"sta_password\":\"library-pass\"}")));
    runFor(20000);

    for (const auto& a : attempts) {
        TEST_ASSERT_FALSE_MESSAGE(a.ssid == "Library" && a.password != "library-pass",
                                  "Library was tried with another password");
    }
    TEST_ASSERT_TRUE_MESSAGE(attempts.size() > secondAt, "Library was never tried");
    for (size_t i = secondAt; i < attempts.size(); ++i) {
        TEST_ASSERT_EQUAL_STRING("Library", attempts[i].ssid.c_str());
        TEST_ASSERT_EQUAL_STRING("library-pass", attempts[i].password.c_str());
    }
    TEST_ASSERT_TRUE(saves.size() > savesAt);
    for (size_t i = savesAt; i < saves.size(); ++i) {
        TEST_ASSERT_EQUAL_STRING("Library", saves[i].ssid.c_str());
        TEST_ASSERT_EQUAL_STRING("library-pass", saves[i].password.c_str());
    }
}

// Empty name: the name emptied and a password typed, in one save: refused,
// the reason named on the name, nothing of it taken; Home and home-pass kept.
void test_an_emptied_name_refuses_the_whole_save(void) {
    buildDevice();
    const unsigned disconnects = HAL::WiFiImpl::stubWifiState().disconnectCalls;
    String r = save("{\"ssid\":\"\",\"sta_password\":\"typed-pass\"}");
    runFor(15000);

    TEST_ASSERT_TRUE_MESSAGE(r.indexOf("\"success\":false") >= 0, r.c_str());
    TEST_ASSERT_TRUE_MESSAGE(r.indexOf("SSID required") >= 0, r.c_str());
    TEST_ASSERT_TRUE_MESSAGE(r.indexOf("\"field\":\"ssid\"") >= 0, r.c_str());
    TEST_ASSERT_TRUE(attempts.empty());
    TEST_ASSERT_TRUE(saves.empty());
    TEST_ASSERT_EQUAL_UINT(disconnects, HAL::WiFiImpl::stubWifiState().disconnectCalls);
    TEST_ASSERT_EQUAL_STRING("Home", wifiPtr->getConfiguredSSID().c_str());
    TEST_ASSERT_EQUAL_STRING("home-pass", wifiPtr->getConfig().password.c_str());
}

// A refused field refuses the ticks of its save too: nothing is half taken.
void test_a_refused_save_takes_no_tick(void) {
    buildDevice();
    String r = save("{\"ssid\":\"\",\"wifi_enabled\":false}");
    runFor(2000);
    TEST_ASSERT_TRUE_MESSAGE(r.indexOf("\"success\":false") >= 0, r.c_str());
    TEST_ASSERT_TRUE(wifiPtr->isWifiEnabled());
    TEST_ASSERT_TRUE(saves.empty());
}

// No password typed: the same name keeps its password; a new name is an
// open network, as today.
void test_no_password_typed_keeps_it_for_the_same_name_only(void) {
    buildDevice();
    TEST_ASSERT_TRUE(accepted(save("{\"ssid\":\"Home\"}")));
    runFor(2000);
    TEST_ASSERT_EQUAL_STRING("home-pass", wifiPtr->getConfig().password.c_str());
    TEST_ASSERT_FALSE(saves.empty());
    TEST_ASSERT_EQUAL_STRING("home-pass", saves.back().password.c_str());

    TEST_ASSERT_TRUE(accepted(save("{\"ssid\":\"Library\"}")));
    runFor(2000);
    TEST_ASSERT_EQUAL_STRING("Library", saves.back().ssid.c_str());
    TEST_ASSERT_EQUAL_STRING("", saves.back().password.c_str());
    TEST_ASSERT_FALSE(attempts.empty());
    TEST_ASSERT_EQUAL_STRING("Library", attempts.back().ssid.c_str());
    TEST_ASSERT_EQUAL_STRING("", attempts.back().password.c_str());
}

// A save that does not touch the name or the password leaves the station
// alone, as a tick saved alone did.
void test_a_save_of_other_fields_leaves_the_station_alone(void) {
    buildDevice();
    const unsigned disconnects = HAL::WiFiImpl::stubWifiState().disconnectCalls;
    TEST_ASSERT_TRUE(accepted(save("{\"ap_ssid\":\"Panel-AP\"}")));
    runFor(10000);
    TEST_ASSERT_TRUE(attempts.empty());
    TEST_ASSERT_EQUAL_UINT(disconnects, HAL::WiFiImpl::stubWifiState().disconnectCalls);
}

// Stored at the next loop, not seconds later: a restart 1 s after the save
// finds it stored.
void test_the_save_is_stored_at_the_next_loop(void) {
    buildDevice();
    TEST_ASSERT_TRUE(accepted(save("{\"ssid\":\"Cafe\",\"sta_password\":\"cafe-pass\"}")));
    runFor(100);
    TEST_ASSERT_FALSE(saves.empty());
    TEST_ASSERT_EQUAL_STRING("Cafe", saves.back().ssid.c_str());
    TEST_ASSERT_EQUAL_STRING("cafe-pass", saves.back().password.c_str());
}

// A save that is not a JSON object, or holds a field the card does not:
// refused whole.
void test_a_malformed_save_is_refused(void) {
    buildDevice();
    TEST_ASSERT_TRUE(save("ssid=Cafe").indexOf("Invalid request") >= 0);
    TEST_ASSERT_TRUE(save("[\"Cafe\"]").indexOf("Invalid request") >= 0);
    TEST_ASSERT_TRUE(save("{\"ssid\":\"Cafe\",\"channel\":6}").indexOf("Unknown field") >= 0);
    runFor(2000);
    TEST_ASSERT_EQUAL_STRING("Home", wifiPtr->getConfiguredSSID().c_str());
    TEST_ASSERT_TRUE(saves.empty());
}

// Half a save, from a page opened before #465 or a script: the name or the
// password sent alone is refused with a message under its field, so the
// device neither leaves its network nor stores half a save.
void test_a_name_or_password_sent_alone_is_refused(void) {
    buildDevice();
    const unsigned disconnects = HAL::WiFiImpl::stubWifiState().disconnectCalls;
    String byName = post("ssid", "Cafe");
    runFor(400);
    String byPassword = post("sta_password", "cafe-pass");
    runFor(10000);

    TEST_ASSERT_TRUE_MESSAGE(byName.indexOf("\"success\":false") >= 0, byName.c_str());
    TEST_ASSERT_TRUE_MESSAGE(byName.indexOf("\"field\":\"ssid\"") >= 0, byName.c_str());
    TEST_ASSERT_TRUE_MESSAGE(byName.indexOf("reload the page") >= 0, byName.c_str());
    TEST_ASSERT_TRUE_MESSAGE(byPassword.indexOf("\"success\":false") >= 0, byPassword.c_str());
    TEST_ASSERT_TRUE_MESSAGE(byPassword.indexOf("\"field\":\"sta_password\"") >= 0, byPassword.c_str());
    TEST_ASSERT_TRUE(attempts.empty());
    TEST_ASSERT_TRUE(saves.empty());
    TEST_ASSERT_EQUAL_UINT(disconnects, HAL::WiFiImpl::stubWifiState().disconnectCalls);
    TEST_ASSERT_EQUAL_STRING("Home", wifiPtr->getConfiguredSSID().c_str());
    TEST_ASSERT_EQUAL_STRING("home-pass", wifiPtr->getConfig().password.c_str());

}

// The rest of that half save: the ticks such a client sends after its name
// and password are refused with them, so they never close the AP nor turn
// the station on without the network they went with. A whole save ends it.
void test_the_ticks_after_a_name_sent_alone_are_refused_until_a_whole_save(void) {
    buildDevice();
    TEST_ASSERT_TRUE(accepted(save("{\"ap_enabled\":true}")));
    runFor(200);
    TEST_ASSERT_TRUE(wifiPtr->isAPEnabled());
    TEST_ASSERT_TRUE(wifiPtr->isWifiEnabled());
    saves.clear();

    post("ssid", "Cafe");
    runFor(400);
    post("sta_password", "cafe-pass");
    runFor(400);
    String connect = post("wifi_enabled", "false");
    runFor(400);
    String ap = post("ap_enabled", "false");
    runFor(400);
    String delay = post("rescue_delay", "0");
    runFor(2000);

    TEST_ASSERT_TRUE_MESSAGE(connect.indexOf("\"success\":false") >= 0, connect.c_str());
    TEST_ASSERT_TRUE_MESSAGE(connect.indexOf("\"field\":\"wifi_enabled\"") >= 0, connect.c_str());
    TEST_ASSERT_TRUE_MESSAGE(connect.indexOf("reload the page") >= 0, connect.c_str());
    TEST_ASSERT_TRUE_MESSAGE(ap.indexOf("\"success\":false") >= 0, ap.c_str());
    TEST_ASSERT_TRUE_MESSAGE(ap.indexOf("\"field\":\"ap_enabled\"") >= 0, ap.c_str());
    TEST_ASSERT_TRUE_MESSAGE(delay.indexOf("\"success\":false") >= 0, delay.c_str());
    TEST_ASSERT_TRUE(wifiPtr->isAPEnabled());
    TEST_ASSERT_TRUE(wifiPtr->isWifiEnabled());
    TEST_ASSERT_TRUE(saves.empty());
    // An unknown field stays unknown.
    TEST_ASSERT_TRUE(post("nonsense", "1").indexOf("Unknown field") >= 0);

    // A whole save, from a reloaded page: taken, and a tick alone after it is
    // a save of that tick again, as an API script sends it.
    TEST_ASSERT_TRUE(accepted(save("{\"ssid\":\"Home\"}")));
    runFor(200);
    TEST_ASSERT_TRUE(accepted(post("wifi_enabled", "false")));
    runFor(200);
    TEST_ASSERT_FALSE(wifiPtr->isWifiEnabled());
}

// With no half save before it, a tick alone is a save of that tick, as an
// API script sends it, as before #465.
void test_a_tick_alone_is_taken(void) {
    buildDevice();
    TEST_ASSERT_TRUE(accepted(post("wifi_enabled", "false")));
    runFor(200);
    TEST_ASSERT_FALSE(wifiPtr->isWifiEnabled());
    TEST_ASSERT_TRUE(accepted(post("ap_enabled", "true")));
    runFor(200);
    TEST_ASSERT_TRUE(wifiPtr->isAPEnabled());
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_the_card_asks_the_page_for_one_request_a_save);
    RUN_TEST(test_a_save_never_tries_nor_stores_the_name_without_its_password);
    RUN_TEST(test_two_saves_in_a_row_end_on_the_second_alone);
    RUN_TEST(test_an_emptied_name_refuses_the_whole_save);
    RUN_TEST(test_a_refused_save_takes_no_tick);
    RUN_TEST(test_no_password_typed_keeps_it_for_the_same_name_only);
    RUN_TEST(test_a_save_of_other_fields_leaves_the_station_alone);
    RUN_TEST(test_the_save_is_stored_at_the_next_loop);
    RUN_TEST(test_a_malformed_save_is_refused);
    RUN_TEST(test_a_name_or_password_sent_alone_is_refused);
    RUN_TEST(test_the_ticks_after_a_name_sent_alone_are_refused_until_a_whole_save);
    RUN_TEST(test_a_tick_alone_is_taken);
    return UNITY_END();
}

/**
 * @file test_wifi_page_network.cpp
 * @brief A network saved from the WiFi page on a device whose firmware holds one.
 *
 * A real System, built with WiFi, Storage, SystemInfo and WebUI, on the
 * WiFi stub and the stub clock. The WiFi card is reached through the
 * WebUI's own routes (the action route with its CSRF token, and the
 * card's declared API "/api/wifi"), as the browser reaches it. The
 * storage stub keeps what one System wrote for the next one: that is the
 * reboot.
 *
 * Every station attempt is read from the WiFi stub (the name and password
 * of each connect call) after begin() and after each 100 ms loop step.
 * "Joined": the stub answers connected after an attempt on the saved name
 * and password. The stub keeps a station connected until told otherwise,
 * so the network the device was on is taken away at each save.
 *
 * Each device lives on the heap and is destroyed at the next boot and in
 * tearDown(): a failed assertion leaves its test by a long jump, which
 * skips the destructors of the test's locals, and a System left alive
 * keeps its web server registered, so the next test's posts would reach it.
 */

#include <unity.h>
#include <DomoticsCore/System.h>

#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

namespace {

const char* const kNamespace = "wifijoin";

/// What the firmware was built with: its network, and its AP password if any.
SystemConfig firmware(const char* ssid, const char* password, const char* apPassword = "") {
    SystemConfig cfg;
    cfg.deviceName = "Panel";
    cfg.wifiSSID = ssid;
    cfg.wifiPassword = password;
    cfg.wifiAPPassword = apPassword;
    cfg.enableLED = false;
    cfg.enableConsole = false;
    cfg.enableStorage = true;
    cfg.storageNamespace = kNamespace;
    cfg.enableWebUI = true;
    cfg.enableSystemInfo = true;
    cfg.loopWatchdogSeconds = 0;
    return cfg;
}

/// One station attempt as the stub saw it; calls > 1 when several fell in one step.
struct Attempt {
    String ssid;
    String password;
    unsigned calls;
};
std::vector<Attempt> g_attempts;
unsigned g_seenCalls = 0;

void recordAttempts() {
    const auto& s = HAL::WiFiImpl::stubWifiState();
    if (s.connectCalls > g_seenCalls) {
        g_attempts.push_back({s.lastConnectSSID, s.lastConnectPassword, s.connectCalls - g_seenCalls});
        g_seenCalls = s.connectCalls;
    }
}

bool triedSince(size_t from, const char* ssid, const char* password) {
    for (size_t i = from; i < g_attempts.size(); ++i) {
        if (g_attempts[i].ssid == String(ssid) && g_attempts[i].password == String(password)) return true;
    }
    return false;
}

/// Every attempt from `from` on is `ssid` with `password`, and there is one at least.
void assertTriesOnly(size_t from, const char* ssid, const char* password, const char* when) {
    char msg[256];
    bool any = false;
    for (size_t i = from; i < g_attempts.size(); ++i) {
        const Attempt& a = g_attempts[i];
        snprintf(msg, sizeof(msg), "%s: the device tried '%s' with '%s', where it must try '%s' with '%s' only",
                 when, a.ssid.c_str(), a.password.c_str(), ssid, password);
        TEST_ASSERT_TRUE_MESSAGE(a.ssid == String(ssid) && a.password == String(password), msg);
        snprintf(msg, sizeof(msg), "%s: %u attempts in one 100 ms step, the last on '%s': the others cannot be told",
                 when, a.calls, a.ssid.c_str());
        TEST_ASSERT_EQUAL_UINT_MESSAGE(1, a.calls, msg);
        any = true;
    }
    snprintf(msg, sizeof(msg), "%s: the device tried no network at all", when);
    TEST_ASSERT_TRUE_MESSAGE(any, msg);
}

bool succeeded(const String& response) {
    return strstr(response.c_str(), "\"success\":true") != nullptr;
}

/// One boot of the device.
struct Device {
    System sys;
    size_t startedAt = 0;    // the first attempt of this boot, begin() included
    size_t afterBegin = 0;   // the first attempt after begin() returned

    explicit Device(const SystemConfig& cfg) : sys(cfg) {}

    void start() {
        startedAt = g_attempts.size();
        TEST_ASSERT_TRUE_MESSAGE(sys.begin(), "the System did not start");
        recordAttempts();
        afterBegin = g_attempts.size();
    }

    void step() {
        HAL::Platform::advanceMillisForTest(100);
        sys.loop();
        recordAttempts();
    }
    void run(unsigned seconds) {
        for (unsigned i = 0; i < seconds * 10; ++i) step();
    }

    /// A field of the WiFi card posted as the page does: the CSRF token, then
    /// the action; the device's answer.
    String postFor(const char* field, const char* value) {
        RecordedRoute* tokenRoute = AsyncWebServer::findRouteAnywhere("/api/ui/token");
        TEST_ASSERT_NOT_NULL_MESSAGE(tokenRoute, "the page's token route is missing");
        AsyncWebServerRequest tokenReq;
        tokenRoute->handler(&tokenReq);
        JsonDocument tok;
        deserializeJson(tok, tokenReq.sentBody.c_str());
        const char* token = tok["token"] | "";

        RecordedRoute* action = AsyncWebServer::findRouteAnywhere("/api/ui/action");
        TEST_ASSERT_NOT_NULL_MESSAGE(action, "the page's action route is missing");
        AsyncWebServerRequest req;
        req.setUrl("/api/ui/action");
        req.setMethod(HTTP_POST);
        req.addHeader("X-DC-Token", String(token));
        req.addParam("contextId", "wifi_settings");
        req.addParam("field", field);
        req.addParam("value", value);
        action->handler(&req);
        return req.sentBody;
    }
    bool post(const char* field, const char* value) { return succeeded(postFor(field, value)); }

    /// One Save of the WiFi card as the page sends it (#465): one request,
    /// the fields the person changed. `tick` < 0 leaves Connect untouched.
    String saveFor(const char* ssid, const char* password, int tick = -1) {
        JsonDocument doc;
        if (ssid) doc["ssid"] = ssid;
        if (password) doc["sta_password"] = password;
        if (tick >= 0) doc["wifi_enabled"] = tick > 0;
        String json;
        serializeJson(doc, json);
        return postFor("save", json.c_str());
    }

    /// What the WiFi card shows, from its declared API.
    JsonDocument card() {
        AsyncWebServerRequest req;
        req.setUrl("/api/wifi");
        req.setMethod(HTTP_GET);
        bool served = false;
        for (auto* server : AsyncWebServer::instances()) {
            if (server->dispatch(req)) { served = true; break; }
        }
        TEST_ASSERT_TRUE_MESSAGE(served, "the WiFi card's settings are not served");
        TEST_ASSERT_EQUAL_INT_MESSAGE(200, req.sentCode, "the WiFi card's settings were refused");
        JsonDocument doc;
        TEST_ASSERT_EQUAL_MESSAGE(DeserializationError::Ok,
                                  deserializeJson(doc, req.sentBody.c_str()).code(),
                                  "the WiFi card's settings are not JSON");
        TEST_ASSERT_TRUE_MESSAGE(doc["wifi_settings"].is<JsonObject>(), "the WiFi card is missing from its API");
        return doc;
    }
    String cardSays(const char* field) {
        JsonDocument doc = card();
        return doc["wifi_settings"][field].as<String>();
    }
};

/// The device that runs now; none between tests.
std::vector<std::unique_ptr<Device>> g_devices;

/// A boot: the device before it switched off (its System destroyed), then
/// a new System built from `cfg` on the same storage, started.
Device& boot(const SystemConfig& cfg) {
    g_devices.clear();
    g_devices.push_back(std::unique_ptr<Device>(new Device(cfg)));
    Device& d = *g_devices.back();
    d.start();
    return d;
}

/// A network saved from the WiFi card with the name, the password and the
/// tick in one save, the network the device was on taken away. Once the device tried
/// that name with that password, the stub answers connected when `joins`.
void saveFromThePage(Device& d, const char* ssid, const char* password, bool joins) {
    HAL::WiFiImpl::setConnectedForTest(false);
    const size_t from = g_attempts.size();
    TEST_ASSERT_TRUE_MESSAGE(succeeded(d.saveFor(ssid, password, 1)), "the page refused the save");
    for (int i = 0; i < 400 && !triedSince(from, ssid, password); ++i) d.step();
    TEST_ASSERT_TRUE_MESSAGE(triedSince(from, ssid, password),
                             "the fixture: the device never tried the network saved from the page");
    if (joins) HAL::WiFiImpl::setConnectedForTest(true);
    d.run(5);
}

/// What the storage holds now under `key`, read as the next boot reads it.
String stored(const char* key) {
    Core core;
    StorageConfig sc;
    sc.namespace_name = kNamespace;
    auto s = std::make_unique<StorageComponent>(sc);
    StorageComponent* storage = s.get();
    core.addComponent(std::move(s));
    core.begin();
    String value = storage->getString(key, "<none>");
    core.shutdown();
    return value;
}

/// Storage as today's version leaves it after a save of the WiFi card:
/// the seven WiFi keys, written in the device's namespace, and nothing else.
void storeAsTodaysVersion(const char* ssid, const char* password) {
    Core core;
    StorageConfig sc;
    sc.namespace_name = kNamespace;
    auto s = std::make_unique<StorageComponent>(sc);
    StorageComponent* storage = s.get();
    core.addComponent(std::move(s));
    core.begin();
    storage->putString("wifi_ssid", ssid);
    storage->putString("wifi_pass", password);
    storage->putBool("wifi_autocon", true);
    storage->putBool("wifi_ap_en", false);
    storage->putString("wifi_ap_ssid", "");
    storage->putString("wifi_ap_pass", "");
    storage->putInt("wifi_rescue", 0);
    core.shutdown();
}

}  // namespace

void setUp() {
    g_devices.clear();
    HAL::RAMOnlyStorage::forgetPersistedForTest();
    HAL::RAMOnlyStorage::persistAcrossInstancesForTest = true;
    HAL::Platform::setMillisForTest(1000);
    HAL::WiFiImpl::resetWifiStateForTest();
    g_attempts.clear();
    g_seenCalls = 0;
}

void tearDown() {
    g_devices.clear();
    HAL::RAMOnlyStorage::persistAcrossInstancesForTest = false;
    HAL::RAMOnlyStorage::forgetPersistedForTest();
    HAL::WiFiImpl::resetWifiStateForTest();
    HAL::Platform::resetMillisForTest();
}

// Joined, then rebooted.
// Given a firmware that holds Net, and Cafe with cafe-pass saved from the
//       page and joined,
// When the device reboots twice with the router of Cafe off, then starts a
//      firmware that holds Net2,
// Then each time it tries Cafe with cafe-pass, and the card shows Cafe.
//
// Clauses:
// - firmware holds Net (Given): firmware("Net", "net-pass"), on Net at
//   start (stub connected).
// - Cafe saved from the page and joined (Given): name, password and tick
//   posted through the action route, Net taken away; the stub answers
//   connected once Cafe with cafe-pass was tried.
// - router of Cafe off (When): the stub never connected after each reboot,
//   so the device keeps trying for 60 s.
// - twice, then Net2 (When): three Systems on the same storage, the third
//   built with Net2 and net2-pass.
// - tries Cafe with cafe-pass, each time (Then): every attempt after
//   begin() is Cafe with cafe-pass, and there is one at least. The attempt
//   begin() makes on the firmware's network before the stored settings are
//   read is left out: the issue allows it.
// - the card shows Cafe (Then): "/api/wifi", wifi_settings.ssid, each time.
// Cheapest wrong change: the stored network read on the first reboot only,
// or only while the firmware's network is the same: the second reboot or
// the Net2 start fails.
void test_a_joined_network_wins_at_every_reboot_and_over_a_new_firmware_network() {
    HAL::WiFiImpl::setConnectedForTest(true);
    Device& first = boot(firmware("Net", "net-pass"));
    first.run(3);
    saveFromThePage(first, "Cafe", "cafe-pass", true);

    const char* const whens[] = {"after the first reboot", "after the second reboot",
                                 "after a firmware holding Net2 started"};
    for (int n = 0; n < 3; ++n) {
        HAL::WiFiImpl::setConnectedForTest(false);
        Device& d = boot(n < 2 ? firmware("Net", "net-pass") : firmware("Net2", "net2-pass"));
        d.run(60);
        assertTriesOnly(d.afterBegin, "Cafe", "cafe-pass", whens[n]);
        TEST_ASSERT_EQUAL_STRING_MESSAGE("Cafe", d.cardSays("ssid").c_str(), whens[n]);
    }
}

// Never joined: Cafe with a wrong password.
// Given a firmware that holds Net, and Cafe saved from the page with a
//       wrong password, never joined,
// When the device reboots,
// Then it tries Net with net-pass only, the card shows Net, and the same
//      after a second reboot.
//
// Clauses:
// - firmware holds Net, on it at start (Given): firmware("Net", "net-pass").
// - Cafe saved, never joined (Given): posted with "wrong-pass"; the device
//   tried it (asserted), the stub never answered connected.
// - reboot, twice (When): two Systems on the same storage, 60 s each.
// - Net with net-pass only (Then): every attempt of the boot, begin()'s
//   included, is Net with net-pass, and there is one at least.
// - the card shows Net (Then): wifi_settings.ssid, after each reboot.
// Cheapest wrong change: the page's network always winning over the
// firmware's; the first attempt on Cafe fails this.
void test_a_network_never_joined_is_forgotten_at_the_reboot() {
    HAL::WiFiImpl::setConnectedForTest(true);
    Device& first = boot(firmware("Net", "net-pass"));
    first.run(3);
    saveFromThePage(first, "Cafe", "wrong-pass", false);

    const char* const whens[] = {"after the first reboot", "after the second reboot"};
    for (int n = 0; n < 2; ++n) {
        HAL::WiFiImpl::setConnectedForTest(false);
        Device& d = boot(firmware("Net", "net-pass"));
        d.run(60);
        assertTriesOnly(d.startedAt, "Net", "net-pass", whens[n]);
        TEST_ASSERT_EQUAL_STRING_MESSAGE("Net", d.cardSays("ssid").c_str(), whens[n]);
    }
}

// Never joined: Net with the wrong password.
// Given a firmware that holds Net, joined, and Net saved from the page
//       with the wrong password typo-pass, never joined,
// When the device reboots,
// Then it tries Net with net-pass only, the card shows Net, and the same
//      after a second reboot.
//
// Clauses:
// - Net joined before (Given): on Net at start, 3 s of loop.
// - Net with typo-pass saved, never joined (Given): posted; the device
//   tried Net with typo-pass (asserted), the stub never connected.
// - two reboots (When), 60 s each.
// - Net with net-pass only (Then): no attempt with typo-pass, begin()'s
//   included; one attempt at least.
// - the card shows Net (Then).
// Cheapest wrong change: "joined" read from the name alone, so a name the
// device once joined keeps the typed password; this fails on typo-pass.
void test_a_wrong_password_for_the_firmware_network_is_forgotten_at_the_reboot() {
    HAL::WiFiImpl::setConnectedForTest(true);
    Device& first = boot(firmware("Net", "net-pass"));
    first.run(3);
    saveFromThePage(first, "Net", "typo-pass", false);

    const char* const whens[] = {"after the first reboot", "after the second reboot"};
    for (int n = 0; n < 2; ++n) {
        HAL::WiFiImpl::setConnectedForTest(false);
        Device& d = boot(firmware("Net", "net-pass"));
        d.run(60);
        assertTriesOnly(d.startedAt, "Net", "net-pass", whens[n]);
        TEST_ASSERT_EQUAL_STRING_MESSAGE("Net", d.cardSays("ssid").c_str(), whens[n]);
    }
}

// Joined, then a mistyped one.
// Given a firmware that holds Net, Cafe saved and joined, then Libary
//       saved and never joined,
// When the device reboots,
// Then it tries Net with net-pass only: neither Libary nor Cafe.
//
// Clauses:
// - Cafe saved and joined (Given): as in the joined test.
// - then Libary saved, never joined (Given): Cafe taken away, Libary with
//   lib-pass posted and tried (asserted), never connected.
// - reboot (When): a second System, 60 s, nothing connected.
// - Net with net-pass only (Then): every attempt of the boot, begin()'s
//   included; neither Libary nor Cafe is tried.
// Cheapest wrong change: remembering the last joined network beside the
// saved one; the first attempt on Cafe fails this.
void test_a_mistyped_network_after_a_joined_one_brings_back_the_firmware_network() {
    HAL::WiFiImpl::setConnectedForTest(true);
    Device& first = boot(firmware("Net", "net-pass"));
    first.run(3);
    saveFromThePage(first, "Cafe", "cafe-pass", true);
    saveFromThePage(first, "Libary", "lib-pass", false);

    HAL::WiFiImpl::setConnectedForTest(false);
    Device& d = boot(firmware("Net", "net-pass"));
    d.run(60);
    assertTriesOnly(d.startedAt, "Net", "net-pass", "after the reboot");
}

// Firmware's network stored by a save.
// Given a firmware that holds Net, joined, and only the rescue delay saved
//       from the page, at 15 minutes,
// When a firmware that holds Net2 starts on it,
// Then it tries Net2 with net2-pass only, and the delay is still 15
//      minutes, as today.
//
// Clauses:
// - Net joined (Given): on Net at start, 3 s of loop.
// - only the rescue delay saved, 15 min (Given): "rescue_delay" 15 posted
//   alone, success asserted (the firmware's AP password lets it), 2 s of
//   loop for the deferred save, which stores Net too.
// - Net2 starts (When): a System built with Net2 and net2-pass, 60 s,
//   nothing connected.
// - Net2 with net2-pass only (Then): every attempt, begin()'s included.
// - delay still 15 min (Then): the card's rescue_delay is 15, and the
//   component's delay 900000 ms.
// Cheapest wrong change: any stored name read as the page's network, so
// the Net a delay save stored wins over Net2; the first attempt fails.
void test_a_delay_saved_alone_leaves_a_new_firmware_network_in_charge() {
    HAL::WiFiImpl::setConnectedForTest(true);
    Device& first = boot(firmware("Net", "net-pass", "ap-secret-1"));
    first.run(3);
    TEST_ASSERT_TRUE_MESSAGE(first.post("rescue_delay", "15"), "the page refused the rescue delay");
    first.run(2);

    HAL::WiFiImpl::setConnectedForTest(false);
    Device& d = boot(firmware("Net2", "net2-pass", "ap-secret-1"));
    d.run(60);
    assertTriesOnly(d.startedAt, "Net2", "net2-pass", "after a firmware holding Net2 started");
    JsonDocument card = d.card();
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(15, card["wifi_settings"]["rescue_delay"].as<unsigned long>(),
                                     "the card's rescue delay is no longer 15 minutes");
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(15UL * 60000UL, d.sys.getWiFi()->getRescueAPDelay(),
                                     "the rescue delay is no longer 15 minutes");
}

// Stored by an earlier version: Cafe.
// Given storage as today's version leaves it, holding Cafe and cafe-pass,
// When the device starts with a firmware that holds Net,
// Then it tries the firmware's network only, as today.
//
// Clauses:
// - storage as today's version leaves it (Given): the seven WiFi keys a
//   save writes today, written straight into the namespace, nothing else.
// - starts (When): a System built with Net, 60 s, nothing connected.
// - the firmware's network only (Then): every attempt, begin()'s included,
//   is Net with net-pass.
// Cheapest wrong change: a stored name read as joined when no other key
// says it; this fails on the first Cafe attempt.
void test_a_network_stored_by_an_earlier_version_is_not_tried() {
    storeAsTodaysVersion("Cafe", "cafe-pass");
    HAL::WiFiImpl::setConnectedForTest(false);
    Device& d = boot(firmware("Net", "net-pass"));
    d.run(60);
    assertTriesOnly(d.startedAt, "Net", "net-pass", "after the start");
}

// Stored by an earlier version: the old firmware's Net under Net2.
// Given storage as today's version leaves it, holding Net and net-pass,
//       under a firmware that now holds Net2,
// When the device starts,
// Then it tries the firmware's network only, as today.
//
// Clauses: as above, the seven keys holding Net and net-pass, the System
// built with Net2 and net2-pass; every attempt is Net2 with net2-pass.
// Cheapest wrong change: a stored name other than the firmware's read as
// the page's; this fails on the first Net attempt.
void test_the_old_firmware_network_stored_by_an_earlier_version_gives_way() {
    storeAsTodaysVersion("Net", "net-pass");
    HAL::WiFiImpl::setConnectedForTest(false);
    Device& d = boot(firmware("Net2", "net2-pass"));
    d.run(60);
    assertTriesOnly(d.startedAt, "Net2", "net2-pass", "after the start");
}

// No network in the firmware: a wrong password.
// Given a device set up from the page on Home, then a wrong password saved
//       and never joined,
// When it reboots,
// Then it tries what was saved, as today.
//
// Clauses:
// - no network in the firmware (Given): firmware("", ""), the device on
//   its AP at start.
// - set up on Home (Given): Home with home-pass saved and joined.
// - then a wrong password, never joined (Given): Home with wrong-pass
//   posted, tried (asserted), never connected.
// - reboot (When): 60 s, nothing connected.
// - tries what was saved (Then): every attempt is Home with wrong-pass.
// Cheapest wrong change: the "never joined is forgotten" rule applied
// without a firmware network, falling back to the last joined password;
// this fails on home-pass.
void test_without_a_firmware_network_a_saved_wrong_password_is_tried() {
    HAL::WiFiImpl::setConnectedForTest(false);
    Device& first = boot(firmware("", ""));
    first.run(3);
    saveFromThePage(first, "Home", "home-pass", true);
    saveFromThePage(first, "Home", "wrong-pass", false);

    HAL::WiFiImpl::setConnectedForTest(false);
    Device& d = boot(firmware("", ""));
    d.run(60);
    assertTriesOnly(d.startedAt, "Home", "wrong-pass", "after the reboot");
}

// No network in the firmware: another network never joined.
// Given a device set up from the page on Home, then the network Cafe saved
//       and never joined,
// When it reboots,
// Then it tries what was saved, as today.
//
// Clauses: as above, with Cafe and cafe-pass saved second; every attempt
// after the reboot is Cafe with cafe-pass.
// Cheapest wrong change: falling back to the last joined network; this
// fails on Home.
void test_without_a_firmware_network_a_saved_network_never_joined_is_tried() {
    HAL::WiFiImpl::setConnectedForTest(false);
    Device& first = boot(firmware("", ""));
    first.run(3);
    saveFromThePage(first, "Home", "home-pass", true);
    saveFromThePage(first, "Cafe", "cafe-pass", false);

    HAL::WiFiImpl::setConnectedForTest(false);
    Device& d = boot(firmware("", ""));
    d.run(60);
    assertTriesOnly(d.startedAt, "Cafe", "cafe-pass", "after the reboot");
}

// Other settings keep their rule.
// Given a firmware that holds Net and an AP password, Cafe saved and
//       joined, then "Enable Access Point" ticked, the access point renamed
//       MyAP and "Connect to Network" unticked,
// When the device reboots,
// Then the access point is off under the firmware's name and password,
//      "Connect to Network" is ticked, as today, and the device tries Cafe.
//
// Clauses:
// - firmware with Net and an AP password (Given): firmware("Net",
//   "net-pass", "ap-secret-1"); the AP name it gets is read before any
//   change, and is not MyAP.
// - Cafe saved and joined (Given): as in the joined test.
// - AP ticked, renamed MyAP, Connect unticked (Given): three posts, each
//   answered success; before the reboot the card shows the AP on as MyAP
//   and Connect unticked.
// - reboot (When): 60 s, nothing connected.
// - AP off (Then): the card's ap_enabled is "false", the component's AP off.
// - under the firmware's name and password (Then): the component's AP name
//   is the one read before, its password ap-secret-1.
// - Connect ticked (Then): the card's wifi_enabled is "true".
// - tries Cafe (Then): every attempt after begin() is Cafe with cafe-pass.
// Cheapest wrong change: reading every stored WiFi key once the network
// was joined; the AP comes back on as MyAP and this fails.
void test_after_a_joined_network_the_other_wifi_settings_stay_the_firmware_s() {
    HAL::WiFiImpl::setConnectedForTest(true);
    Device& first = boot(firmware("Net", "net-pass", "ap-secret-1"));
    first.run(3);
    String firmwareApName = first.sys.getWiFi()->getAPSSID();
    TEST_ASSERT_FALSE_MESSAGE(firmwareApName.isEmpty(), "the fixture: the firmware gives the AP no name");
    TEST_ASSERT_FALSE_MESSAGE(firmwareApName == String("MyAP"), "the fixture: the firmware's AP name is MyAP");
    saveFromThePage(first, "Cafe", "cafe-pass", true);
    TEST_ASSERT_TRUE_MESSAGE(first.post("ap_enabled", "true"), "the page refused to enable the AP");
    TEST_ASSERT_TRUE_MESSAGE(first.post("ap_ssid", "MyAP"), "the page refused the AP name");
    TEST_ASSERT_TRUE_MESSAGE(first.post("wifi_enabled", "false"), "the page refused to untick Connect");
    first.run(3);
    TEST_ASSERT_EQUAL_STRING_MESSAGE("true", first.cardSays("ap_enabled").c_str(),
                                     "the fixture: the AP is not on before the reboot");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("MyAP", first.cardSays("ap_ssid").c_str(),
                                     "the fixture: the AP is not MyAP before the reboot");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("false", first.cardSays("wifi_enabled").c_str(),
                                     "the fixture: Connect to Network is still ticked before the reboot");

    HAL::WiFiImpl::setConnectedForTest(false);
    Device& d = boot(firmware("Net", "net-pass", "ap-secret-1"));
    d.run(60);

    TEST_ASSERT_EQUAL_STRING_MESSAGE("false", d.cardSays("ap_enabled").c_str(),
                                     "after the reboot the card shows the access point on");
    TEST_ASSERT_FALSE_MESSAGE(d.sys.getWiFi()->isAPEnabled(), "after the reboot the access point is on");
    TEST_ASSERT_EQUAL_STRING_MESSAGE(firmwareApName.c_str(), d.sys.getWiFi()->getConfig().apSSID.c_str(),
                                     "after the reboot the access point's name is not the firmware's");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("ap-secret-1", d.sys.getWiFi()->getConfig().apPassword.c_str(),
                                     "after the reboot the access point's password is not the firmware's");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("true", d.cardSays("wifi_enabled").c_str(),
                                     "after the reboot Connect to Network is not ticked");
    assertTriesOnly(d.afterBegin, "Cafe", "cafe-pass", "after the reboot");
}

// ---------------------------------------------------------------------------
// One save, one request (#465): the name, the password and the ticks of a
// save are taken together, stored at the next loop, never one by one.
// ---------------------------------------------------------------------------

/// A save of `ssid` / `password`, ticks untouched, the network the device
/// was on taken away right after; the stub answers connected 2 s after the
/// device first tried them.
void saveAndJoinLater(Device& d, const char* ssid, const char* password) {
    TEST_ASSERT_TRUE_MESSAGE(succeeded(d.saveFor(ssid, password)), "the page refused the save");
    HAL::WiFiImpl::setConnectedForTest(false);
    const size_t from = g_attempts.size();
    for (int i = 0; i < 400 && !triedSince(from, ssid, password); ++i) d.step();
    TEST_ASSERT_TRUE_MESSAGE(triedSince(from, ssid, password), "the device never tried the network saved");
    d.run(2);
    HAL::WiFiImpl::setConnectedForTest(true);
    d.run(5);
}

// Kept after a restart.
// Given a device connected to its firmware's Net,
// When a person saves Cafe with the ticks untouched, Net goes away right
//      after and the device joins Cafe (2 s after its attempt),
// Then after a restart, the router of Cafe off, it looks for Cafe and the
//      card shows Cafe.
void test_a_network_saved_with_the_ticks_untouched_and_joined_is_kept_after_a_restart() {
    HAL::WiFiImpl::setConnectedForTest(true);
    Device& first = boot(firmware("Net", "net-pass"));
    first.run(10);   // on Net for a while: its reconnect wait long over
    saveAndJoinLater(first, "Cafe", "cafe-pass");
    TEST_ASSERT_TRUE_MESSAGE(HAL::WiFiImpl::stubbedConnected, "the fixture: the device is not on Cafe");

    HAL::WiFiImpl::setConnectedForTest(false);
    Device& d = boot(firmware("Net", "net-pass"));
    d.run(120);
    assertTriesOnly(d.afterBegin, "Cafe", "cafe-pass", "after the restart");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("Cafe", d.cardSays("ssid").c_str(), "after the restart");
}

// Slow link.
// Given a page on a slow link,
// When a person saves Cafe and its password,
// Then the device never tries nor stores Cafe without that password.
// The page sends the save in one request: however long the link takes, the
// device gets the name and the password together. Every attempt and every
// storage read along the way is Cafe with cafe-pass once Cafe appears.
void test_a_save_never_tries_nor_stores_the_name_without_its_password() {
    HAL::WiFiImpl::setConnectedForTest(true);
    Device& d = boot(firmware("Net", "net-pass"));
    d.run(3);
    const size_t from = g_attempts.size();
    TEST_ASSERT_TRUE_MESSAGE(succeeded(d.saveFor("Cafe", "cafe-pass")), "the page refused the save");
    HAL::WiFiImpl::setConnectedForTest(false);
    for (int i = 0; i < 300; ++i) {
        d.step();
        const String ssid = d.sys.getWiFi()->getConfiguredSSID();
        TEST_ASSERT_FALSE_MESSAGE(ssid == "Cafe" && d.sys.getWiFi()->getConfig().password != "cafe-pass",
                                  "the device holds Cafe without its password");
    }
    for (size_t i = from; i < g_attempts.size(); ++i) {
        TEST_ASSERT_FALSE_MESSAGE(g_attempts[i].ssid == "Cafe" && g_attempts[i].password != "cafe-pass",
                                  "the device tried Cafe without its password");
    }
    assertTriesOnly(from, "Cafe", "cafe-pass", "after the save");
    g_devices.clear();
    TEST_ASSERT_EQUAL_STRING("Cafe", stored("wifi_ssid").c_str());
    TEST_ASSERT_EQUAL_STRING("cafe-pass", stored("wifi_pass").c_str());
}

// Two saves in a row.
// Given a person who saves Cafe with cafe-pass,
// When they save Library with library-pass 1.5 s later,
// Then the device tries and stores Library with library-pass only.
void test_two_saves_in_a_row_end_on_the_second_alone() {
    HAL::WiFiImpl::setConnectedForTest(true);
    Device& d = boot(firmware("Net", "net-pass"));
    d.run(3);
    TEST_ASSERT_TRUE_MESSAGE(succeeded(d.saveFor("Cafe", "cafe-pass")), "the page refused the first save");
    HAL::WiFiImpl::setConnectedForTest(false);
    for (int i = 0; i < 15; ++i) d.step();
    const size_t second = g_attempts.size();
    TEST_ASSERT_TRUE_MESSAGE(succeeded(d.saveFor("Library", "library-pass")), "the page refused the second save");
    for (int i = 0; i < 600; ++i) {
        d.step();
        TEST_ASSERT_FALSE_MESSAGE(d.sys.getWiFi()->getConfiguredSSID() == "Library" &&
                                      d.sys.getWiFi()->getConfig().password != "library-pass",
                                  "the device holds Library with another password");
    }
    assertTriesOnly(second, "Library", "library-pass", "after the second save");
    TEST_ASSERT_EQUAL_STRING("Library", d.cardSays("ssid").c_str());
    g_devices.clear();
    TEST_ASSERT_EQUAL_STRING("Library", stored("wifi_ssid").c_str());
    TEST_ASSERT_EQUAL_STRING("library-pass", stored("wifi_pass").c_str());
}

// Empty name.
// Given a device connected to Home,
// When a person empties the name, types a password and saves,
// Then the save is refused with a message in the card, and the device
//      stays on Home with its stored password.
void test_an_emptied_name_refuses_the_save_and_the_device_stays_on_its_network() {
    HAL::WiFiImpl::setConnectedForTest(false);
    Device& first = boot(firmware("", ""));
    first.run(3);
    saveFromThePage(first, "Home", "home-pass", true);
    TEST_ASSERT_EQUAL_STRING("home-pass", stored("wifi_pass").c_str());

    const auto& st = HAL::WiFiImpl::stubWifiState();
    const unsigned disconnects = st.disconnectCalls + st.disconnectAndOffCalls;
    const size_t from = g_attempts.size();
    String r = first.saveFor("", "typed-pass");
    first.run(30);

    TEST_ASSERT_TRUE_MESSAGE(strstr(r.c_str(), "\"success\":false") != nullptr, r.c_str());
    TEST_ASSERT_TRUE_MESSAGE(strstr(r.c_str(), "SSID required") != nullptr, "the refusal gives the card no message");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(disconnects, st.disconnectCalls + st.disconnectAndOffCalls, "the device left Home");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(from, g_attempts.size(), "the device tried a network after the refused save");
    TEST_ASSERT_TRUE(HAL::WiFiImpl::stubbedConnected);
    TEST_ASSERT_EQUAL_STRING("Home", first.cardSays("ssid").c_str());
    TEST_ASSERT_EQUAL_STRING("home-pass", first.sys.getWiFi()->getConfig().password.c_str());
    g_devices.clear();
    TEST_ASSERT_EQUAL_STRING("Home", stored("wifi_ssid").c_str());
    TEST_ASSERT_EQUAL_STRING("home-pass", stored("wifi_pass").c_str());
}

// Restart just after.
// Given a save of Cafe the page shows as accepted,
// When the device restarts 1 s later,
// Then Cafe and its password are what is stored.
void test_a_save_accepted_is_stored_by_a_restart_one_second_later() {
    HAL::WiFiImpl::setConnectedForTest(true);
    Device& d = boot(firmware("Home", "home-pass"));
    d.run(3);
    TEST_ASSERT_TRUE_MESSAGE(succeeded(d.saveFor("Cafe", "cafe-pass")), "the page did not accept the save");
    TEST_ASSERT_EQUAL_STRING("Cafe", d.cardSays("ssid").c_str());
    d.run(1);
    g_devices.clear();   // the restart
    TEST_ASSERT_EQUAL_STRING("Cafe", stored("wifi_ssid").c_str());
    TEST_ASSERT_EQUAL_STRING("cafe-pass", stored("wifi_pass").c_str());
}

// A tick in the same save.
// Given a page reached through the network the device is about to leave,
// When a person changes the network and a tick in one save,
// Then both are taken.
// Net answers until the save, then is gone, so no request can follow it.
void test_a_tick_in_the_same_save_as_the_network_is_taken() {
    HAL::WiFiImpl::setConnectedForTest(true);
    Device& d = boot(firmware("Net", "net-pass", "ap-secret-1"));
    d.run(3);
    TEST_ASSERT_EQUAL_STRING("false", d.cardSays("ap_enabled").c_str());
    const size_t from = g_attempts.size();
    TEST_ASSERT_TRUE_MESSAGE(succeeded(d.postFor("save",
                                 "{\"ssid\":\"Cafe\",\"sta_password\":\"cafe-pass\",\"ap_enabled\":true}")),
                             "the page refused the save");
    HAL::WiFiImpl::setConnectedForTest(false);
    d.run(20);
    TEST_ASSERT_TRUE_MESSAGE(triedSince(from, "Cafe", "cafe-pass"), "the network of the save was not taken");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("true", d.cardSays("ap_enabled").c_str(), "the tick of the save was not taken");
    TEST_ASSERT_TRUE(d.sys.getWiFi()->isAPEnabled());
    g_devices.clear();
    TEST_ASSERT_EQUAL_STRING("Cafe", stored("wifi_ssid").c_str());
}

// No password typed.
// Given a stored network with a password,
// When a person saves the card without typing a password,
// Then the stored password stays if the name is the same, and a new name is
//      taken as an open network, as today.
void test_a_save_with_no_password_typed_keeps_it_for_the_same_name_only() {
    HAL::WiFiImpl::setConnectedForTest(false);
    Device& d = boot(firmware("", ""));
    d.run(3);
    saveFromThePage(d, "Home", "home-pass", true);

    TEST_ASSERT_TRUE(succeeded(d.saveFor("Home", nullptr, 1)));
    d.run(3);
    TEST_ASSERT_EQUAL_STRING("home-pass", stored("wifi_pass").c_str());

    const size_t from = g_attempts.size();
    TEST_ASSERT_TRUE(succeeded(d.saveFor("Library", nullptr)));
    HAL::WiFiImpl::setConnectedForTest(false);
    d.run(3);
    assertTriesOnly(from, "Library", "", "after a new name saved with no password");
    TEST_ASSERT_EQUAL_STRING("Library", stored("wifi_ssid").c_str());
    TEST_ASSERT_EQUAL_STRING("", stored("wifi_pass").c_str());
}

// Half a save, from a page opened before the update or a script.
// Given a device on Home with home-pass,
// When the name Cafe is sent alone, the loop runs 400 ms, then the password
//      cafe-pass is sent alone, as the fields of a page opened before #465,
// Then each is refused with a message for the card, the device stays on
//      Home, half a save is neither tried nor stored, and after a restart
//      it still looks for Home with home-pass.
// And in the other order, cafe-pass sent alone is not stored as Home's.
void test_a_name_or_password_sent_alone_is_refused_and_the_device_stays_on_its_network() {
    HAL::WiFiImpl::setConnectedForTest(false);
    Device& first = boot(firmware("", ""));
    first.run(3);
    saveFromThePage(first, "Home", "home-pass", true);

    const auto& st = HAL::WiFiImpl::stubWifiState();
    const unsigned disconnects = st.disconnectCalls + st.disconnectAndOffCalls;
    const size_t from = g_attempts.size();
    const String byName = first.postFor("ssid", "Cafe");
    for (int i = 0; i < 4; ++i) {
        first.step();
        TEST_ASSERT_EQUAL_UINT_MESSAGE(disconnects, st.disconnectCalls + st.disconnectAndOffCalls,
                                       "the device left Home at the name sent alone");
    }
    const String byPassword = first.postFor("sta_password", "cafe-pass");
    first.run(30);

    TEST_ASSERT_TRUE_MESSAGE(strstr(byName.c_str(), "\"success\":false") != nullptr, byName.c_str());
    TEST_ASSERT_TRUE_MESSAGE(strstr(byName.c_str(), "\"field\":\"ssid\"") != nullptr, byName.c_str());
    TEST_ASSERT_TRUE_MESSAGE(strstr(byName.c_str(), "saved together") != nullptr,
                             "the refusal gives the card no message");
    TEST_ASSERT_TRUE_MESSAGE(strstr(byPassword.c_str(), "\"success\":false") != nullptr, byPassword.c_str());
    TEST_ASSERT_TRUE_MESSAGE(strstr(byPassword.c_str(), "\"field\":\"sta_password\"") != nullptr,
                             byPassword.c_str());
    TEST_ASSERT_EQUAL_UINT_MESSAGE(disconnects, st.disconnectCalls + st.disconnectAndOffCalls, "the device left Home");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(from, g_attempts.size(), "the device tried a network after half a save");
    TEST_ASSERT_TRUE(HAL::WiFiImpl::stubbedConnected);
    TEST_ASSERT_EQUAL_STRING("Home", first.cardSays("ssid").c_str());
    TEST_ASSERT_EQUAL_STRING("home-pass", first.sys.getWiFi()->getConfig().password.c_str());
    TEST_ASSERT_EQUAL_STRING("Home", stored("wifi_ssid").c_str());
    TEST_ASSERT_EQUAL_STRING("home-pass", stored("wifi_pass").c_str());

    // The other order: the password alone first.
    const String passwordFirst = first.postFor("sta_password", "cafe-pass");
    first.run(30);
    TEST_ASSERT_TRUE_MESSAGE(strstr(passwordFirst.c_str(), "\"success\":false") != nullptr, passwordFirst.c_str());
    TEST_ASSERT_EQUAL_UINT_MESSAGE(from, g_attempts.size(), "the device tried a network after a password sent alone");
    TEST_ASSERT_EQUAL_STRING("home-pass", first.sys.getWiFi()->getConfig().password.c_str());
    TEST_ASSERT_EQUAL_STRING("home-pass", stored("wifi_pass").c_str());

    HAL::WiFiImpl::setConnectedForTest(false);
    Device& d = boot(firmware("", ""));
    d.run(60);
    assertTriesOnly(d.startedAt, "Home", "home-pass", "after the restart");
    TEST_ASSERT_EQUAL_STRING("Home", d.cardSays("ssid").c_str());
}

// ---------------------------------------------------------------------------
// A page opened before the update (#465): it sends a save one field a
// request, text first, ticks last, 400 ms apart. Its name and password are
// refused; the ticks of that same save must not be taken without them.
// ---------------------------------------------------------------------------

/// The device can be reached: its access point up, or its station on a network.
bool reachable(Device& d) {
    const auto& s = HAL::WiFiImpl::stubWifiState();
    const bool apUp = s.apActive && d.sys.getWiFi()->isAPEnabled() &&
                      (s.mode == HAL::WiFiHAL::Mode::AccessPoint || s.mode == HAL::WiFiHAL::Mode::StationAndAP);
    return apUp || (HAL::WiFiImpl::stubbedConnected && d.sys.getWiFi()->isSTAConnected());
}

/// Cafe with cafe-pass, Connect ticked and the AP unticked, sent as a page
/// opened before the update sends them; the device's answers, in order.
std::vector<String> saveFromAnOldPage(Device& d) {
    const char* const fields[][2] = {{"ssid", "Cafe"}, {"sta_password", "cafe-pass"},
                                     {"wifi_enabled", "true"}, {"ap_enabled", "false"}};
    std::vector<String> answers;
    for (const auto& f : fields) {
        answers.push_back(d.postFor(f[0], f[1]));
        for (int i = 0; i < 4; ++i) d.step();
    }
    return answers;
}

/// The old page's save left the device reachable now and after a restart;
/// every part of it refused, with a message naming its field.
void assertOldPageSaveRefusedAndReachable(Device& first, const SystemConfig& fw) {
    const std::vector<String> answers = saveFromAnOldPage(first);
    const char* const names[] = {"ssid", "sta_password", "wifi_enabled", "ap_enabled"};
    for (size_t i = 0; i < answers.size(); ++i) {
        TEST_ASSERT_TRUE_MESSAGE(strstr(answers[i].c_str(), "\"success\":false") != nullptr, answers[i].c_str());
        TEST_ASSERT_TRUE_MESSAGE(strstr(answers[i].c_str(), "reload the page") != nullptr, answers[i].c_str());
        const String named = String("\"field\":\"") + names[i] + "\"";
        TEST_ASSERT_TRUE_MESSAGE(strstr(answers[i].c_str(), named.c_str()) != nullptr, answers[i].c_str());
    }
    first.run(60);
    TEST_ASSERT_TRUE_MESSAGE(reachable(first), "after the old page's save the device cannot be reached");
    TEST_ASSERT_TRUE_MESSAGE(first.sys.getWiFi()->isAPEnabled(), "the old page's save closed the access point");

    Device& d = boot(fw);
    d.run(60);
    TEST_ASSERT_TRUE_MESSAGE(reachable(d), "after a restart the device cannot be reached");
}

// No network stored, the access point on.
// Given a device with no network and its access point on,
// When a page opened before the update saves Cafe with cafe-pass, Connect
//      ticked and the access point unticked, one request each,
// Then each request is refused, and after the last one, and after a
//      restart, the device can still be reached through its access point.
void test_an_old_page_s_save_leaves_a_device_with_no_network_reachable() {
    HAL::WiFiImpl::setStartAPResultForTest(true);
    HAL::WiFiImpl::setConnectedForTest(false);
    Device& first = boot(firmware("", ""));
    first.run(3);
    TEST_ASSERT_TRUE_MESSAGE(reachable(first), "the fixture: the device's access point is not up");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("", first.sys.getWiFi()->getConfiguredSSID().c_str(),
                                     "the fixture: the device holds a network");
    assertOldPageSaveRefusedAndReachable(first, firmware("", ""));
}

// An unreachable network Old stored, the station off, the access point on.
// Given a device that holds Old with the station off and its access point on,
// When a page opened before the update sends the same four requests,
// Then each is refused, and after the last one, and after a restart, the
//      device can still be reached through its access point.
void test_an_old_page_s_save_leaves_a_device_with_a_network_off_reachable() {
    HAL::WiFiImpl::setStartAPResultForTest(true);
    HAL::WiFiImpl::setConnectedForTest(false);
    Device& first = boot(firmware("", ""));
    first.run(3);
    TEST_ASSERT_TRUE_MESSAGE(succeeded(first.saveFor("Old", "old-pass", 0)), "the fixture: the save of Old was refused");
    first.run(5);
    TEST_ASSERT_EQUAL_STRING_MESSAGE("Old", first.sys.getWiFi()->getConfiguredSSID().c_str(), "the fixture");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("false", first.cardSays("wifi_enabled").c_str(),
                                     "the fixture: the station is on");
    TEST_ASSERT_TRUE_MESSAGE(reachable(first), "the fixture: the device's access point is not up");
    assertOldPageSaveRefusedAndReachable(first, firmware("", ""));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_a_joined_network_wins_at_every_reboot_and_over_a_new_firmware_network);
    RUN_TEST(test_a_network_never_joined_is_forgotten_at_the_reboot);
    RUN_TEST(test_a_wrong_password_for_the_firmware_network_is_forgotten_at_the_reboot);
    RUN_TEST(test_a_mistyped_network_after_a_joined_one_brings_back_the_firmware_network);
    RUN_TEST(test_a_delay_saved_alone_leaves_a_new_firmware_network_in_charge);
    RUN_TEST(test_a_network_stored_by_an_earlier_version_is_not_tried);
    RUN_TEST(test_the_old_firmware_network_stored_by_an_earlier_version_gives_way);
    RUN_TEST(test_without_a_firmware_network_a_saved_wrong_password_is_tried);
    RUN_TEST(test_without_a_firmware_network_a_saved_network_never_joined_is_tried);
    RUN_TEST(test_after_a_joined_network_the_other_wifi_settings_stay_the_firmware_s);
    RUN_TEST(test_a_network_saved_with_the_ticks_untouched_and_joined_is_kept_after_a_restart);
    RUN_TEST(test_a_save_never_tries_nor_stores_the_name_without_its_password);
    RUN_TEST(test_two_saves_in_a_row_end_on_the_second_alone);
    RUN_TEST(test_an_emptied_name_refuses_the_save_and_the_device_stays_on_its_network);
    RUN_TEST(test_a_save_accepted_is_stored_by_a_restart_one_second_later);
    RUN_TEST(test_a_tick_in_the_same_save_as_the_network_is_taken);
    RUN_TEST(test_a_save_with_no_password_typed_keeps_it_for_the_same_name_only);
    RUN_TEST(test_a_name_or_password_sent_alone_is_refused_and_the_device_stays_on_its_network);
    RUN_TEST(test_an_old_page_s_save_leaves_a_device_with_no_network_reachable);
    RUN_TEST(test_an_old_page_s_save_leaves_a_device_with_a_network_off_reachable);
    return UNITY_END();
}

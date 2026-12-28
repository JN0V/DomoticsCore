/**
 * @file test_system_rescue_ap.cpp
 * @brief The rescue AP's settings through System: the `wifi_rescue` key,
 *        the SystemConfig field, and the AP name the loader leaves to it.
 */

#include <unity.h>
#include <DomoticsCore/System.h>

using namespace DomoticsCore;
using namespace DomoticsCore::SystemHelpers;

void setUp(void) {}
void tearDown(void) {
    HAL::WiFiImpl::resetWifiStateForTest();
    HAL::Platform::resetMillisForTest();
}

struct Fixture {
    Core core;
    Components::WifiComponent* wifi = nullptr;
    Components::StorageComponent* storage = nullptr;

    explicit Fixture(Components::WifiComponent* w = nullptr) {
        std::unique_ptr<Components::WifiComponent> wifiPtr(
            w ? w : new Components::WifiComponent(String(""), String("")));
        wifi = wifiPtr.get();
        core.addComponent(std::move(wifiPtr));
        Components::StorageConfig sc;
        sc.namespace_name = "rescuens";
        auto sPtr = std::make_unique<Components::StorageComponent>(sc);
        storage = sPtr.get();
        core.addComponent(std::move(sPtr));
        core.begin();
    }
};

static SystemConfig storageEnabled() {
    SystemConfig config;
    config.enableStorage = true;
    return config;
}

void test_the_stored_delay_is_loaded(void) {
    Fixture f;
    f.storage->putString("wifi_ssid", "Net");
    f.storage->putInt("wifi_rescue", 600000);

    SystemConfig config = storageEnabled();
    loadAllConfigs(f.core, config, f.wifi);

    TEST_ASSERT_EQUAL_UINT32(600000, f.wifi->getConfig().rescueAPDelay);
}

void test_an_absent_delay_keeps_the_component_s(void) {
    Fixture f;
    f.storage->putString("wifi_ssid", "Net");
    f.wifi->setRescueAPDelay(300000);

    SystemConfig config = storageEnabled();
    loadAllConfigs(f.core, config, f.wifi);

    TEST_ASSERT_EQUAL_UINT32(300000, f.wifi->getConfig().rescueAPDelay);
}

void test_the_key_is_registered(void) {
    Fixture f;
    SystemConfig config = storageEnabled();
    registerStorageKeys(f.core, config);
    f.storage->putInt("wifi_rescue", 60000);
    TEST_ASSERT_TRUE(f.storage->dumpContents().indexOf("wifi_rescue") >= 0);
}

// An AP name set on the component, none stored, the AP off: kept, not
// replaced by the one made from the device name.
void test_a_set_ap_name_is_kept_for_the_rescue_ap(void) {
    auto* w = new Components::WifiComponent(String("Net"), String("pw"));
    Components::WifiConfig wc = w->getConfig();
    wc.apSSID = "MyRescue";
    w->setConfig(wc);
    Fixture f(w);
    f.storage->putString("wifi_ssid", "Net");

    SystemConfig config = storageEnabled();
    config.deviceName = "Kitchen";
    loadAllConfigs(f.core, config, f.wifi);

    TEST_ASSERT_EQUAL_STRING("MyRescue", f.wifi->getConfig().apSSID.c_str());
}

// A System built with an SSID and a rescue delay hands the component the
// delay, the AP password and the name made from the device name, with the
// AP left off.
void test_system_config_reaches_the_component(void) {
    SystemConfig cfg = SystemConfig::minimal();
    cfg.deviceName = "Kitchen";
    cfg.wifiSSID = "Net";
    cfg.wifiPassword = "pw";
    cfg.wifiAPPassword = "rescuepw1";
    cfg.wifiRescueAPDelay = 600000;
    System sys(cfg);
    TEST_ASSERT_TRUE(sys.begin());

    Components::WifiConfig wc = sys.getWiFi()->getConfig();
    TEST_ASSERT_EQUAL_UINT32(600000, wc.rescueAPDelay);
    TEST_ASSERT_EQUAL_STRING(defaultApSsid("Kitchen").c_str(), wc.apSSID.c_str());
    TEST_ASSERT_EQUAL_STRING("rescuepw1", wc.apPassword.c_str());
    TEST_ASSERT_FALSE(wc.enableAP);
    TEST_ASSERT_EQUAL_STRING("Net", wc.ssid.c_str());
}

void test_the_system_default_is_off(void) {
    SystemConfig cfg;
    TEST_ASSERT_EQUAL_UINT32(0, cfg.wifiRescueAPDelay);
    SystemConfig minimal = SystemConfig::minimal();
    minimal.wifiSSID = "Net";
    System sys(minimal);
    TEST_ASSERT_TRUE(sys.begin());
    TEST_ASSERT_EQUAL_UINT32(0, sys.getWiFi()->getRescueAPDelay());
}

static SystemConfig networkInCode(const char* apPassword) {
    SystemConfig cfg = SystemConfig::minimal();
    cfg.deviceName = "Kitchen";
    cfg.wifiSSID = "Net";
    cfg.wifiPassword = "pw";
    cfg.wifiAPPassword = apPassword;
    cfg.enableStorage = true;
    cfg.storageNamespace = "rescuesys";
    return cfg;
}

// The network and the AP password in the code, the delay left at 0: the
// delay set later (as the page does) opens the rescue AP with that password.
void test_a_delay_set_later_finds_the_code_s_ap_password(void) {
    HAL::Platform::setMillisForTest(0);
    HAL::WiFiImpl::setStartAPResultForTest(true);
    System sys(networkInCode("rescuepw1"));
    TEST_ASSERT_TRUE(sys.begin());
    Components::WifiConfig wc = sys.getWiFi()->getConfig();
    TEST_ASSERT_EQUAL_UINT32(0, wc.rescueAPDelay);
    TEST_ASSERT_EQUAL_STRING("rescuepw1", wc.apPassword.c_str());
    TEST_ASSERT_EQUAL_STRING(defaultApSsid("Kitchen").c_str(), wc.apSSID.c_str());
    TEST_ASSERT_FALSE(wc.enableAP);

    sys.getWiFi()->setRescueAPDelay(5 * 60000UL);
    for (int s = 0; s < 6 * 60; ++s) {
        HAL::Platform::advanceMillisForTest(1000);
        sys.loop();
    }
    TEST_ASSERT_TRUE(sys.getWiFi()->isRescueAPOpen());
    TEST_ASSERT_TRUE(HAL::WiFiImpl::stubWifiState().apActive);
    TEST_ASSERT_FALSE(HAL::WiFiImpl::stubWifiState().lastAPPasswordWasNull);
    TEST_ASSERT_EQUAL_STRING(defaultApSsid("Kitchen").c_str(),
                             HAL::WiFiImpl::stubWifiState().apSSID.c_str());
}

// Without an AP password and the delay at 0, the component is left as it was.
void test_no_ap_password_leaves_the_component_alone(void) {
    System sys(networkInCode(""));
    TEST_ASSERT_TRUE(sys.begin());
    Components::WifiConfig wc = sys.getWiFi()->getConfig();
    TEST_ASSERT_TRUE(wc.apSSID.isEmpty());
    TEST_ASSERT_TRUE(wc.apPassword.isEmpty());
}

// The network in the code: the stored delay is read at boot all the same;
// the other stored WiFi settings are not.
void test_a_stored_delay_outlives_a_reboot_with_the_network_in_code(void) {
    HAL::RAMOnlyStorage::persistAcrossInstancesForTest = true;
    HAL::RAMOnlyStorage::forgetPersistedForTest();
    {
        System first(networkInCode("rescuepw1"));
        TEST_ASSERT_TRUE(first.begin());
        auto* storage = first.getCore().getComponent<Components::StorageComponent>("Storage");
        TEST_ASSERT_NOT_NULL(storage);
        storage->putInt("wifi_rescue", 5 * 60000);
        storage->putString("wifi_ssid", "Stored");
    }
    {
        System second(networkInCode("rescuepw1"));
        TEST_ASSERT_TRUE(second.begin());
        TEST_ASSERT_EQUAL_UINT32(5 * 60000UL, second.getWiFi()->getRescueAPDelay());
        TEST_ASSERT_EQUAL_STRING("Net", second.getWiFi()->getConfig().ssid.c_str());
    }
    HAL::RAMOnlyStorage::forgetPersistedForTest();
    HAL::RAMOnlyStorage::persistAcrossInstancesForTest = false;
}

// A device already installed: the WiFi card saved from the page before the
// update, in the namespace the System below opens. The network, the station
// on, the AP off, its name and password saved empty; no delay stored.
static void storeInstalledWifiCard(const char* ns, const char* apPassword) {
    Core core;
    Components::StorageConfig sc;
    sc.namespace_name = ns;
    auto sPtr = std::make_unique<Components::StorageComponent>(sc);
    Components::StorageComponent* storage = sPtr.get();
    core.addComponent(std::move(sPtr));
    core.begin();
    storage->putString("wifi_ssid", "Net");
    storage->putString("wifi_pass", "pw");
    storage->putBool("wifi_autocon", true);
    storage->putBool("wifi_ap_en", false);
    storage->putString("wifi_ap_ssid", "");
    storage->putString("wifi_ap_pass", apPassword);
}

// The updated firmware: no network in the code, the AP password given,
// and a rescue delay of 5 minutes.
static SystemConfig updatedFirmware(const char* apPassword) {
    SystemConfig cfg = SystemConfig::minimal();
    cfg.deviceName = "Kitchen";
    cfg.wifiAPPassword = apPassword;
    cfg.wifiRescueAPDelay = 5 * 60000UL;
    cfg.enableStorage = true;
    cfg.storageNamespace = "rescueupd";
    return cfg;
}

// Installed device
// Given a stored WiFi card (network "Net") whose AP password was saved
//   empty, and a firmware with the AP password "rescuepw1" and a rescue
//   delay of 5 minutes
// When the device boots and the WiFi stays lost for 6 minutes
// Then the rescue AP opens, with the password "rescuepw1".
// Clauses:
// - the stored card, AP password empty: storeInstalledWifiCard(ns, "")
//   before the boot, the key present and empty
// - the firmware's password and delay: updatedFirmware("rescuepw1")
// - the WiFi lost: the stub never connects (resetWifiStateForTest)
// - the rescue AP opens: isRescueAPOpen() and the stub's AP up
// - with "rescuepw1": the component's AP password is "rescuepw1", and the
//   AP was not started open (lastAPPasswordWasNull false)
// - the stored network is the one booted: ssid "Net"
// Cheapest wrong change: open the AP with no password -> the password
//   assertions fail; leave the stored empty password -> no AP opens.
void test_an_installed_device_opens_the_rescue_ap_with_the_firmware_s_password(void) {
    HAL::RAMOnlyStorage::persistAcrossInstancesForTest = true;
    HAL::RAMOnlyStorage::forgetPersistedForTest();
    storeInstalledWifiCard("rescueupd", "");

    HAL::Platform::setMillisForTest(0);
    HAL::WiFiImpl::setStartAPResultForTest(true);
    {
        System sys(updatedFirmware("rescuepw1"));
        TEST_ASSERT_TRUE(sys.begin());
        for (int s = 0; s < 6 * 60; ++s) {
            HAL::Platform::advanceMillisForTest(1000);
            sys.loop();
        }
        const bool open = sys.getWiFi()->isRescueAPOpen();
        const bool active = HAL::WiFiImpl::stubWifiState().apActive;
        const bool openNetwork = HAL::WiFiImpl::stubWifiState().lastAPPasswordWasNull;
        const String apPassword = sys.getWiFi()->getConfig().apPassword;
        const String ssid = sys.getWiFi()->getConfig().ssid;
        HAL::RAMOnlyStorage::forgetPersistedForTest();
        HAL::RAMOnlyStorage::persistAcrossInstancesForTest = false;

        TEST_ASSERT_TRUE_MESSAGE(open, "no rescue AP after the WiFi was lost past the delay");
        TEST_ASSERT_TRUE(active);
        TEST_ASSERT_EQUAL_STRING("rescuepw1", apPassword.c_str());
        TEST_ASSERT_FALSE(openNetwork);
        TEST_ASSERT_EQUAL_STRING("Net", ssid.c_str());
    }
}

// No password anywhere (kept as today)
// Given a stored WiFi card whose AP password was saved empty, and a
//   firmware with no AP password and a rescue delay of 5 minutes
// When the device boots and the WiFi stays lost for 6 minutes
// Then the rescue AP stays closed.
// Clauses:
// - empty stored password: storeInstalledWifiCard(ns, "")
// - none in the firmware: updatedFirmware("")
// - the WiFi lost past the delay: 6 minutes of loop, never connected
// - stays closed: isRescueAPOpen() false and the stub's AP down
// Cheapest wrong change: open the rescue AP as an open network when no
//   password is set -> both assertions fail.
void test_no_ap_password_anywhere_keeps_the_rescue_ap_closed(void) {
    HAL::RAMOnlyStorage::persistAcrossInstancesForTest = true;
    HAL::RAMOnlyStorage::forgetPersistedForTest();
    storeInstalledWifiCard("rescueupd", "");

    HAL::Platform::setMillisForTest(0);
    HAL::WiFiImpl::setStartAPResultForTest(true);
    {
        System sys(updatedFirmware(""));
        TEST_ASSERT_TRUE(sys.begin());
        for (int s = 0; s < 6 * 60; ++s) {
            HAL::Platform::advanceMillisForTest(1000);
            sys.loop();
        }
        const bool open = sys.getWiFi()->isRescueAPOpen();
        const bool active = HAL::WiFiImpl::stubWifiState().apActive;
        const String ssid = sys.getWiFi()->getConfig().ssid;
        HAL::RAMOnlyStorage::forgetPersistedForTest();
        HAL::RAMOnlyStorage::persistAcrossInstancesForTest = false;

        TEST_ASSERT_FALSE_MESSAGE(open, "a rescue AP opened with no password anywhere");
        TEST_ASSERT_FALSE(active);
        TEST_ASSERT_EQUAL_STRING("Net", ssid.c_str());
    }
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_the_stored_delay_is_loaded);
    RUN_TEST(test_an_absent_delay_keeps_the_component_s);
    RUN_TEST(test_the_key_is_registered);
    RUN_TEST(test_a_set_ap_name_is_kept_for_the_rescue_ap);
    RUN_TEST(test_system_config_reaches_the_component);
    RUN_TEST(test_the_system_default_is_off);
    RUN_TEST(test_a_delay_set_later_finds_the_code_s_ap_password);
    RUN_TEST(test_no_ap_password_leaves_the_component_alone);
    RUN_TEST(test_a_stored_delay_outlives_a_reboot_with_the_network_in_code);
    RUN_TEST(test_an_installed_device_opens_the_rescue_ap_with_the_firmware_s_password);
    RUN_TEST(test_no_ap_password_anywhere_keeps_the_rescue_ap_closed);
    return UNITY_END();
}

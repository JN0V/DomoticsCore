/**
 * @file test_ota_manifest_version.cpp
 * @brief A System built with OTA compares a manifest with the firmware
 * version its sketch gives in SystemConfig, with nothing more in the sketch.
 *
 * A real System on the WiFi stub and the stub clock. The sketch gives the
 * OTA component what any sketch with a manifest gives it: the manifest's
 * address (its config read, changed, set back) and the fetcher and
 * downloader, here fakes counting their calls. Writes are counted by
 * HAL::OTAUpdate::s_stubBeginCalls, the commit by s_stubEndCalls.
 *
 * The System lives on the heap and tearDown() destroys it, even after a
 * failed assertion leaves the test early.
 */

#include <unity.h>
#include <DomoticsCore/System.h>
#include <DomoticsCore/Update_HAL.h>
#include <DomoticsCore/InstallRecord_HAL.h>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

namespace {

const unsigned long HOUR = 3600000UL;
const unsigned long MINUTE = 60000UL;

unsigned int fetchCalls = 0;
unsigned int downloadCalls = 0;

SystemConfig deviceConfig(const String& firmwareVersion) {
    SystemConfig cfg;
    cfg.deviceName = "Panel";
    cfg.firmwareVersion = firmwareVersion;
    cfg.wifiSSID = "Net";
    cfg.wifiPassword = "pw";
    cfg.enableLED = false;
    cfg.enableConsole = false;
    cfg.enableStorage = false;
    cfg.enableWebUI = false;
    cfg.enableOTA = true;
    cfg.loopWatchdogSeconds = 0;
    return cfg;
}

System* g_system = nullptr;

// Boots a System onto the firmware `firmwareVersion`: the sketch's own
// lines only, the manifest's address, the fetcher (serving 1.5.0) and
// the downloader.
void bootSystem(const String& firmwareVersion) {
    delete g_system;
    g_system = new System(deviceConfig(firmwareVersion));
    TEST_ASSERT_TRUE_MESSAGE(g_system->begin(), "the System did not start");
    auto* ota = g_system->getCore().getComponent<OTAComponent>("OTA");
    TEST_ASSERT_NOT_NULL_MESSAGE(ota, "the System has no OTA component");

    OTAConfig cfg = ota->getConfig();
    cfg.manifestUrl = "http://example.invalid/manifest.json";
    ota->setConfig(cfg);
    ota->setManifestFetcher([](const String&, String& outJson) {
        ++fetchCalls;
        outJson = "{\"version\":\"1.5.0\",\"url\":\"http://example.invalid/fw.bin\"}";
        return true;
    });
    ota->setDownloader([](const String&, size_t& totalSize, OTAComponent::DownloadCallback onChunk) {
        ++downloadCalls;
        const uint8_t firmware[8] = {0xE9, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08};
        totalSize = sizeof(firmware);
        return onChunk(firmware, sizeof(firmware));
    });
}

// Loops the System each minute until `fetches` manifest fetches in all.
void runUntilFetched(unsigned int fetches) {
    for (unsigned long elapsed = 0; fetchCalls < fetches && elapsed < 2 * HOUR; elapsed += MINUTE) {
        HAL::Platform::advanceMillisForTest(MINUTE);
        g_system->loop();
    }
    TEST_ASSERT_EQUAL_UINT_MESSAGE(fetches, fetchCalls, "precondition: the hourly check did not fetch the manifest");
}

}  // namespace

void setUp() {
    HAL::Platform::setMillisForTest(1000);
    HAL::Platform::resetRestartCountForTest();
    HAL::WiFiImpl::setConnectedForTest(true);
    HAL::OTAUpdate::s_stubBeginCalls = 0;
    HAL::OTAUpdate::s_stubEndCalls = 0;
    HAL::OTAUpdate::s_stubAbortCalls = 0;
    HAL::OTAUpdate::s_stubBytesWritten = 0;
    HAL::InstallRecord::s_stubUrl = "";
    HAL::InstallRecord::s_stubFingerprint = "";
    HAL::InstallRecord::s_stubCannotKeep = false;
    HAL::InstallRecord::s_stubCapacity = 0;
    fetchCalls = 0;
    downloadCalls = 0;
}

void tearDown() {
    delete g_system;
    g_system = nullptr;
    HAL::WiFiImpl::resetWifiStateForTest();
    HAL::Platform::resetMillisForTest();
    HAL::Platform::resetRestartCountForTest();
}

// A System device needs nothing new.
// Given a sketch built on `System` with `firmwareVersion = "1.4.2"` and OTA
// enabled,
// When a manifest saying 1.5.0 is checked,
// Then it is installed once, with no other line added to the sketch.
//
// Clauses:
// - built on System, firmwareVersion 1.4.2, OTA on (Given): SystemConfig
//   with those, begun; its OTA component found in the Core.
// - no other line (Given): the sketch never names the OTA firmware
//   version; it sets only the manifest's address on the config it reads
//   back, and the fetcher and downloader any manifest needs.
// - a manifest saying 1.5.0 (When): the fetcher serves 1.5.0, older than
//   the library's own 1.11.2, which the base compares with; the System
//   loops each minute until its hourly check fetched it once.
// - installed (Then): one download, one write, committed.
// - once (Then): the device then restarts onto the firmware installed,
//   the same sketch with firmwareVersion "1.5.0"; its hourly check of the
//   same manifest downloads and writes nothing, status "No update
//   needed". This also tells the sketch's version from a constant the
//   System could pass instead: a constant below 1.5.0 (such as
//   SystemConfig's default 1.0.0) installs again here, one at 1.5.0 or
//   above never installs the first time.
// Cheapest wrong change: a fixed version in registerOTAComponent(); the
//   second boot fails on it.
void test_system_firmware_version_reaches_the_manifest_check() {
    bootSystem("1.4.2");
    runUntilFetched(1);

    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, downloadCalls, "the manifest 1.5.0 was not downloaded once over 1.4.2");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubBeginCalls, "the manifest 1.5.0 was not written once");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubEndCalls, "the manifest 1.5.0 was not committed");

    // The device restarts onto the firmware installed, which says 1.5.0.
    bootSystem("1.5.0");
    runUntilFetched(2);

    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, downloadCalls, "the manifest 1.5.0 was downloaded again on a firmware 1.5.0");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubBeginCalls, "the manifest 1.5.0 was written again on a firmware 1.5.0");
    auto* ota = g_system->getCore().getComponent<OTAComponent>("OTA");
    TEST_ASSERT_NOT_NULL(ota);
    TEST_ASSERT_EQUAL_STRING("No update needed", ota->getLastResult().c_str());
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_system_firmware_version_reaches_the_manifest_check);
    return UNITY_END();
}

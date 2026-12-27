/**
 * @file test_ota_firmware_version_prefix.cpp
 * @brief #524: one leading `v` or `V` is skipped on the firmware's side too,
 *        not only on the manifest's.
 */

#include <unity.h>
#include <DomoticsCore/Core.h>
#include <DomoticsCore/OTA.h>
#include <DomoticsCore/Update_HAL.h>
#include <DomoticsCore/InstallRecord_HAL.h>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

namespace {
const unsigned long HOUR = 3600000UL;
unsigned int downloadCalls = 0;
const char* manifestJson = "";

void checkOnce(const char* firmwareVersion) {
    OTAConfig config;
    config.manifestUrl = "http://example.invalid/manifest.json";
    config.checkIntervalMs = HOUR;
    config.firmwareVersion = firmwareVersion;
    OTAComponent ota(config);
    ota.begin();
    ota.setManifestFetcher([](const String&, String& out) { out = manifestJson; return true; });
    ota.setDownloader([](const String&, size_t& total, OTAComponent::DownloadCallback cb) {
        ++downloadCalls;
        const uint8_t fw[8] = {0xE9, 2, 3, 4, 5, 6, 7, 8};
        total = sizeof(fw);
        return cb(fw, sizeof(fw));
    });
    HAL::Platform::advanceMillisForTest(HOUR);
    ota.loop();
    if (downloadCalls == 0) TEST_ASSERT_EQUAL_STRING("No update needed", ota.getLastResult().c_str());
}
}  // namespace

void setUp() {
    HAL::Platform::setMillisForTest(1000);
    HAL::Platform::resetRestartCountForTest();
    HAL::InstallRecord::s_stubUrl = "";
    HAL::InstallRecord::s_stubFingerprint = "";
    downloadCalls = 0;
}
void tearDown() { HAL::Platform::resetMillisForTest(); }

// Firmware "v2.0.0" and a manifest at 2.0.0: the same version, nothing installed.
void test_firmware_v_prefix_same_version_not_installed() {
    manifestJson = "{\"version\":\"2.0.0\",\"url\":\"http://example.invalid/fw.bin\"}";
    checkOnce("v2.0.0");
    TEST_ASSERT_EQUAL_UINT(0, downloadCalls);
}

// Firmware "V1.0.0" and a manifest at V1.2.0: newer, installed.
void test_firmware_v_prefix_newer_version_installed() {
    manifestJson = "{\"version\":\"V1.2.0\",\"url\":\"http://example.invalid/fw.bin\"}";
    checkOnce("V1.0.0");
    TEST_ASSERT_EQUAL_UINT(1, downloadCalls);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_firmware_v_prefix_same_version_not_installed);
    RUN_TEST(test_firmware_v_prefix_newer_version_installed);
    return UNITY_END();
}

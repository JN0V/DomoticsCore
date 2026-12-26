/**
 * @file test_ota_manifest_firmware_version.cpp
 * @brief Native tests: a manifest's version is compared with the version
 *        the firmware gives the component (OTAConfig::firmwareVersion), not
 *        with the OTA library's own release. A newer firmware is installed
 *        once, the same one is not installed again, an older one only when
 *        downgrades are allowed, a leading `v` is skipped, a missing
 *        firmware version refuses, and a check asked by hand still installs.
 *
 * The clock is the stub clock (HAL::Platform::setMillisForTest), reset in
 * tearDown. A restart the code asks for (HAL::Platform::restartCountForTest
 * goes up) is followed by a new boot: the component is destroyed and a new
 * one is configured and begun, running the firmware just installed, which
 * gives the version `nextVersion` says. Each check fetches the manifest
 * once (counted by the fake fetcher), downloads are counted by a fake
 * downloader, writes by HAL::OTAUpdate::s_stubBeginCalls (each write opens
 * an update first) and the commit by HAL::OTAUpdate::s_stubEndCalls.
 */

#include <unity.h>
#include <memory>
#include <DomoticsCore/Core.h>
#include <DomoticsCore/OTA.h>
#include <DomoticsCore/Update_HAL.h>
#include <DomoticsCore/InstallRecord_HAL.h>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

namespace {

const unsigned long HOUR = 3600000UL;
const unsigned long MINUTE = 60000UL;
const char* const MANIFEST_URL = "http://example.invalid/manifest.json";
const char* const FIRMWARE_URL = "http://example.invalid/fw.bin";
const char* const NO_UPDATE = "No update needed";
const char* const VERSION_NOT_SET = "Firmware version not set";

// What the manifest says, the version the firmware it points at gives
// once it runs, and whether downgrades are allowed on the device.
String manifestVersion;
String nextVersion;
bool allowDowngrades = false;
unsigned int fetchCalls = 0;
unsigned int downloadCalls = 0;

// The device's settings on each boot: the manifest, the hourly check,
// automatic reboot on, and the firmware version the running firmware
// gives (none at all when `version` is empty: the field is left as is).
void configure(OTAComponent& ota, const String& version) {
    OTAConfig config;
    config.manifestUrl = MANIFEST_URL;
    config.checkIntervalMs = HOUR;
    config.autoReboot = true;
    config.allowDowngrades = allowDowngrades;
    config.requireDownloadHash = false;
    config.requireUploadHash = false;
    if (!version.isEmpty()) config.firmwareVersion = version;
    ota.setConfig(config);
    ota.begin();
    ota.setManifestFetcher([](const String&, String& outJson) {
        ++fetchCalls;
        outJson = String("{\"version\":\"") + manifestVersion + "\",\"url\":\"" + FIRMWARE_URL + "\"}";
        return true;
    });
    ota.setDownloader([](const String&, size_t& totalSize, OTAComponent::DownloadCallback onChunk) {
        ++downloadCalls;
        const uint8_t firmware[8] = {0xE9, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08};
        totalSize = sizeof(firmware);
        return onChunk(firmware, sizeof(firmware));
    });
}

// A device: a restart the code asks for is followed by a new boot onto
// the firmware installed, which gives `nextVersion`.
struct Device {
    std::unique_ptr<OTAComponent> ota;
    String runningVersion;
    unsigned int boots = 0;
    unsigned int restartsSeen = 0;

    void boot(const String& version) {
        runningVersion = version;
        ota.reset();
        ota.reset(new OTAComponent());
        configure(*ota, runningVersion);
        ++boots;
    }

    void loopOnce() {
        ota->loop();
        if (HAL::Platform::restartCountForTest > restartsSeen) {
            restartsSeen = HAL::Platform::restartCountForTest;
            boot(nextVersion);
        }
    }

    // Loops once a minute until `checks` hourly checks have run (each
    // fetches the manifest once), ten hours at most.
    void runChecks(unsigned int checks) {
        for (unsigned long elapsed = 0; fetchCalls < checks && elapsed < 10 * HOUR; elapsed += MINUTE) {
            HAL::Platform::advanceMillisForTest(MINUTE);
            loopOnce();
        }
        TEST_ASSERT_EQUAL_UINT_MESSAGE(checks, fetchCalls, "precondition: the hourly checks did not run");
    }
};

}  // namespace

void setUp() {
    HAL::Platform::setMillisForTest(1000);
    HAL::Platform::resetRestartCountForTest();
    HAL::OTAUpdate::s_stubBeginCalls = 0;
    HAL::OTAUpdate::s_stubEndCalls = 0;
    HAL::OTAUpdate::s_stubAbortCalls = 0;
    HAL::OTAUpdate::s_stubBytesWritten = 0;
    HAL::InstallRecord::s_stubUrl = "";
    HAL::InstallRecord::s_stubFingerprint = "";
    HAL::InstallRecord::s_stubCannotKeep = false;
    HAL::InstallRecord::s_stubCapacity = 0;
    manifestVersion = "";
    nextVersion = "";
    allowDowngrades = false;
    fetchCalls = 0;
    downloadCalls = 0;
}

void tearDown() {
    HAL::Platform::resetMillisForTest();
    HAL::Platform::resetRestartCountForTest();
}

// Scenario: Newer firmware.
// Given a device whose firmware says it is 1.0.0, and a manifest saying 1.2.0,
// When five hourly checks run,
// Then the firmware is downloaded and installed once.
//
// Clauses:
// - firmware says 1.0.0 (Given): OTAConfig::firmwareVersion "1.0.0" on the
//   first boot; the firmware installed gives 1.2.0 once it runs.
// - manifest saying 1.2.0 (Given): the fetcher serves version 1.2.0, a
//   version older than the library's own 1.11.2.
// - five hourly checks (When): the hourly interval asserted, five
//   manifest fetches counted.
// - downloaded once (Then): downloadCalls is 1 (0 on the base, which
//   compares 1.2.0 with 1.11.2).
// - installed once (Then): one write (s_stubBeginCalls 1), committed
//   (s_stubEndCalls 1), one restart onto it, two boots.
// Cheapest wrong change: comparing with nothing and installing at every
// check; the restarted device then installs again and this fails.
void test_newer_firmware_is_installed_once() {
    manifestVersion = "1.2.0";
    nextVersion = "1.2.0";
    Device device;
    device.boot("1.0.0");
    TEST_ASSERT_EQUAL_UINT32(HOUR, device.ota->getConfig().checkIntervalMs);

    device.runChecks(5);

    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, downloadCalls, "the newer firmware was not downloaded once");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubBeginCalls, "the newer firmware was not written once");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubEndCalls, "the newer firmware was not committed");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::Platform::restartCountForTest, "the device did not restart once onto it");
    TEST_ASSERT_EQUAL_UINT(2, device.boots);
}

// Scenario: Same firmware.
// Given a device restarted onto a firmware that says it is 2.0.0, and a
// manifest still saying 2.0.0,
// When five hourly checks run,
// Then nothing is downloaded, the device does not restart and the status
// is `No update needed`.
//
// Clauses:
// - firmware says 2.0.0 (Given): firmwareVersion "2.0.0" on the boot.
// - manifest still 2.0.0 (Given): the fetcher serves 2.0.0, newer than
//   the library's 1.11.2, so the base installs it every hour.
// - five hourly checks (When): five manifest fetches counted.
// - nothing downloaded (Then): downloadCalls 0.
// - no restart (Then): restartCountForTest 0, one boot.
// - the status (Then): getLastResult() is exactly "No update needed".
// Cheapest wrong change: never checking at all; the precondition on the
// five fetches and the status fail on it.
void test_same_firmware_is_not_installed_again() {
    manifestVersion = "2.0.0";
    nextVersion = "2.0.0";
    Device device;
    device.boot("2.0.0");

    device.runChecks(5);

    TEST_ASSERT_EQUAL_UINT_MESSAGE(0, downloadCalls, "the same firmware was downloaded");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(0, HAL::OTAUpdate::s_stubBeginCalls, "the same firmware was written");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(0, HAL::Platform::restartCountForTest, "the device restarted for the same firmware");
    TEST_ASSERT_EQUAL_UINT(1, device.boots);
    TEST_ASSERT_EQUAL_STRING(NO_UPDATE, device.ota->getLastResult().c_str());
}

// Scenario: Older firmware offered, downgrades not allowed.
// Given a firmware 2.0.0 and a manifest saying 1.9.0,
// When the hourly check runs,
// Then nothing is downloaded.
//
// Clauses:
// - firmware 2.0.0 (Given): firmwareVersion "2.0.0"; allowDowngrades off.
// - manifest 1.9.0 (Given): the fetcher serves 1.9.0.
// - the hourly check (When): one manifest fetch counted.
// - nothing downloaded (Then): downloadCalls 0, nothing written.
// Cheapest wrong change: refusing every manifest; the newer firmware and
// the downgrade test below fail on it.
void test_older_firmware_is_not_downloaded() {
    manifestVersion = "1.9.0";
    nextVersion = "1.9.0";
    Device device;
    device.boot("2.0.0");
    TEST_ASSERT_FALSE(device.ota->getConfig().allowDowngrades);

    device.runChecks(1);

    TEST_ASSERT_EQUAL_UINT_MESSAGE(0, downloadCalls, "the older firmware was downloaded");
    TEST_ASSERT_EQUAL_UINT(0, HAL::OTAUpdate::s_stubBeginCalls);
}

// Scenario: Older firmware offered, downgrades allowed.
// Given a firmware 2.0.0, a manifest saying 1.9.0, downgrades allowed,
// When the hourly check runs,
// Then the older firmware is downloaded and installed.
//
// Clauses:
// - downgrades allowed (Given): allowDowngrades on, asserted.
// - the hourly check (When): one manifest fetch counted.
// - downloaded and installed (Then): one download, one write, committed.
// Cheapest wrong change: none that also refuses it without the setting.
void test_older_firmware_is_installed_when_downgrades_are_allowed() {
    manifestVersion = "1.9.0";
    nextVersion = "1.9.0";
    allowDowngrades = true;
    Device device;
    device.boot("2.0.0");
    TEST_ASSERT_TRUE(device.ota->getConfig().allowDowngrades);

    device.runChecks(1);

    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, downloadCalls, "the older firmware was not downloaded with downgrades allowed");
    TEST_ASSERT_EQUAL_UINT(1, HAL::OTAUpdate::s_stubBeginCalls);
    TEST_ASSERT_EQUAL_UINT(1, HAL::OTAUpdate::s_stubEndCalls);
}

// Scenario: A `v` in front.
// Given a firmware 1.0.0 and a manifest saying `v1.2.0`,
// When the hourly check runs,
// Then the firmware is installed once.
//
// Clauses:
// - firmware 1.0.0 (Given): firmwareVersion "1.0.0"; once installed, the
//   new firmware gives 1.2.0.
// - manifest `v1.2.0` (Given): the fetcher serves "v1.2.0" (the base
//   reads it as 0.2.0).
// - the hourly check (When): the first check installs; the check after
//   the restart runs too, to tell "once" from "every time".
// - installed once (Then): one download, one write, committed, one restart.
// Cheapest wrong change: installing whatever the manifest says; the check
// after the restart then installs it again and this fails.
void test_leading_v_in_the_manifest_is_installed_once() {
    manifestVersion = "v1.2.0";
    nextVersion = "1.2.0";
    Device device;
    device.boot("1.0.0");

    device.runChecks(2);

    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, downloadCalls, "the firmware of the manifest v1.2.0 was not downloaded once");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubBeginCalls, "the firmware of the manifest v1.2.0 was not written once");
    TEST_ASSERT_EQUAL_UINT(1, HAL::OTAUpdate::s_stubEndCalls);
    TEST_ASSERT_EQUAL_UINT(1, HAL::Platform::restartCountForTest);
}

// Scenario: No firmware version given.
// Given a sketch that gives the OTA component no firmware version, and a
// manifest that carries one,
// When the hourly check runs,
// Then nothing is downloaded and the status is `Firmware version not set`.
//
// Clauses:
// - no firmware version (Given): the field is left at its default, which
//   is asserted empty.
// - a manifest that carries one (Given): 2.0.0, newer than the library's
//   1.11.2, so the base downloads it.
// - the hourly check (When): one manifest fetch counted.
// - nothing downloaded (Then): downloadCalls 0, nothing written.
// - the status (Then): getLastResult() is exactly "Firmware version not set".
// Cheapest wrong change: treating an empty version as 0.0.0; it installs
// and this fails.
void test_no_firmware_version_refuses_the_manifest() {
    manifestVersion = "2.0.0";
    nextVersion = "2.0.0";
    Device device;
    device.boot("");
    TEST_ASSERT_TRUE(device.ota->getConfig().firmwareVersion.isEmpty());

    device.runChecks(1);

    TEST_ASSERT_EQUAL_UINT_MESSAGE(0, downloadCalls, "a manifest was downloaded with no firmware version set");
    TEST_ASSERT_EQUAL_UINT(0, HAL::OTAUpdate::s_stubBeginCalls);
    TEST_ASSERT_EQUAL_STRING(VERSION_NOT_SET, device.ota->getLastResult().c_str());
}

// Scenario: A check asked by hand.
// Given any of the cases above,
// When the person presses Check for Updates on the page,
// Then the manifest's firmware is installed as today.
//
// Clauses:
// - any of the cases (Given): the same firmware (2.0.0 / 2.0.0), an older
//   one (2.0.0 / 1.9.0, downgrades off), no firmware version (none / 2.0.0),
//   a newer one (1.0.0 / 1.2.0) and a `v` (1.0.0 / v1.2.0), each its own
//   device, before any hourly check.
// - Check for Updates (When): what the page's button and POST
//   /api/ota/check ask, triggerImmediateCheck(true), then one loop.
// - installed (Then): for each case, one download, one write, committed.
// Cheapest wrong change: applying the version comparison to a forced
// check; the same and older cases fail on it.
void test_check_by_hand_installs_the_manifest_firmware() {
    struct Case { const char* running; const char* manifest; };
    const Case cases[] = {
        {"2.0.0", "2.0.0"},
        {"2.0.0", "1.9.0"},
        {"", "2.0.0"},
        {"1.0.0", "1.2.0"},
        {"1.0.0", "v1.2.0"},
    };
    for (const Case& c : cases) {
        setUp();
        manifestVersion = c.manifest;
        nextVersion = c.manifest;
        Device device;
        device.boot(c.running);
        HAL::Platform::advanceMillisForTest(MINUTE);

        TEST_ASSERT_TRUE(device.ota->triggerImmediateCheck(true));
        device.ota->loop();

        TEST_ASSERT_EQUAL_UINT_MESSAGE(1, downloadCalls, c.manifest);
        TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubBeginCalls, c.manifest);
        TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubEndCalls, c.manifest);
    }
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_newer_firmware_is_installed_once);
    RUN_TEST(test_same_firmware_is_not_installed_again);
    RUN_TEST(test_older_firmware_is_not_downloaded);
    RUN_TEST(test_older_firmware_is_installed_when_downgrades_are_allowed);
    RUN_TEST(test_leading_v_in_the_manifest_is_installed_once);
    RUN_TEST(test_no_firmware_version_refuses_the_manifest);
    RUN_TEST(test_check_by_hand_installs_the_manifest_firmware);
    return UNITY_END();
}

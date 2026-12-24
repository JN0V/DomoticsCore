/**
 * @file test_ota_url_record_not_kept_new_firmware.cpp
 * @brief Native tests (#472): a device that cannot keep the record of what it
 *        installed still gets a new firmware from the update address.
 *
 * The install whose record was not kept waits a person's restart, so the same
 * firmware is not written at every check. That wait skipped every check from
 * the update address: a firmware B served after A was never installed, by
 * the hourly check or by hand, until a person restarted the device. A check
 * now compares what the address serves with the firmware waiting.
 *
 * As in test_ota_url_record_not_kept: the stub clock, a restart the code asks
 * for followed by a new boot, writes counted by HAL::OTAUpdate::s_stubBeginCalls,
 * HAL::InstallRecord::s_stubCannotKeep for a store that keeps nothing.
 */

#include <unity.h>
#include <memory>
#include <DomoticsCore/OTA.h>
#include <DomoticsCore/Update_HAL.h>
#include <DomoticsCore/InstallRecord_HAL.h>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

namespace {

const unsigned long HOUR = 3600000UL;
const unsigned long MINUTE = 60000UL;
const unsigned long DAY = 24UL * HOUR;

const uint8_t FIRMWARE_A[8] = {0xE9, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48};
const uint8_t FIRMWARE_B[9] = {0xE9, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69};

const uint8_t* served = FIRMWARE_A;
size_t servedSize = sizeof(FIRMWARE_A);
bool autoReboot = true;

void serve(const uint8_t* firmware, size_t size) {
    served = firmware;
    servedSize = size;
}

void configure(OTAComponent& ota, const String& url) {
    OTAConfig config;
    config.updateUrl = url;
    config.checkIntervalMs = HOUR;
    config.autoReboot = autoReboot;
    config.requireDownloadHash = false;
    config.requireUploadHash = false;
    ota.setConfig(config);
    ota.begin();
    ota.setDownloader([](const String&, size_t& totalSize, OTAComponent::DownloadCallback onChunk) {
        totalSize = servedSize;
        return onChunk(served, servedSize);
    });
}

struct Device {
    std::unique_ptr<OTAComponent> ota;
    String url;
    unsigned int restartsSeen = 0;

    void boot() {
        ota.reset();
        ota.reset(new OTAComponent());
        configure(*ota, url);
    }

    void runFor(unsigned long duration) {
        for (unsigned long elapsed = 0; elapsed < duration; elapsed += MINUTE) {
            HAL::Platform::advanceMillisForTest(MINUTE);
            ota->loop();
            if (HAL::Platform::restartCountForTest > restartsSeen) {
                restartsSeen = HAL::Platform::restartCountForTest;
                boot();
            }
        }
    }
};

}  // namespace

void setUp() {
    HAL::Platform::setMillisForTest(1000);
    HAL::Platform::resetRestartCountForTest();
    HAL::OTAUpdate::s_stubBeginCalls = 0;
    HAL::OTAUpdate::s_stubEndCalls = 0;
    HAL::OTAUpdate::s_stubBytesWritten = 0;
    HAL::InstallRecord::s_stubUrl = "";
    HAL::InstallRecord::s_stubFingerprint = "";
    HAL::InstallRecord::s_stubCannotKeep = true;
    serve(FIRMWARE_A, sizeof(FIRMWARE_A));
    autoReboot = true;
}

void tearDown() {
    HAL::InstallRecord::s_stubCannotKeep = false;
    HAL::Platform::resetMillisForTest();
    HAL::Platform::resetRestartCountForTest();
}

// Firmware A installed, waiting a restart; the address then serves B: the
// hourly check installs B once, and A is never written again.
void test_a_new_firmware_is_installed_by_the_hourly_check() {
    Device device;
    device.url = "http://example.invalid/new-firmware-hourly.bin";
    device.boot();

    device.runFor(2 * HOUR);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubBeginCalls, "precondition: firmware A was not installed once");

    serve(FIRMWARE_B, sizeof(FIRMWARE_B));
    device.runFor(7 * DAY);

    TEST_ASSERT_EQUAL_UINT_MESSAGE(2, HAL::OTAUpdate::s_stubBeginCalls, "firmware B was not installed once");
    // The counters of the last install, B's (begin() resets them).
    TEST_ASSERT_EQUAL_UINT(1, HAL::OTAUpdate::s_stubEndCalls);
    TEST_ASSERT_EQUAL_UINT(sizeof(FIRMWARE_B), HAL::OTAUpdate::s_stubBytesWritten);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(0, HAL::Platform::restartCountForTest, "the device restarted by itself");
    const String result = device.ota->getLastResult();
    TEST_ASSERT_TRUE_MESSAGE(result.indexOf("cannot keep the record") >= 0, result.c_str());
}

// A check by hand (forced, as the page and POST /api/ota/check ask) does not
// write the firmware waiting again, and installs a new one.
void test_a_forced_check_installs_a_new_firmware_only() {
    Device device;
    device.url = "http://example.invalid/new-firmware-forced.bin";
    device.boot();
    device.runFor(2 * HOUR);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubBeginCalls, "precondition: firmware A was not installed once");

    device.ota->triggerImmediateCheck(true);
    device.runFor(MINUTE);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubBeginCalls, "a forced check wrote firmware A again");
    const String waiting = device.ota->getLastResult();
    TEST_ASSERT_TRUE_MESSAGE(waiting.indexOf("cannot keep the record") >= 0, waiting.c_str());

    serve(FIRMWARE_B, sizeof(FIRMWARE_B));
    device.ota->triggerImmediateCheck(true);
    device.runFor(MINUTE);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(2, HAL::OTAUpdate::s_stubBeginCalls, "a forced check did not install firmware B");
    TEST_ASSERT_EQUAL_UINT(0, HAL::Platform::restartCountForTest);
}

// Automatic reboot off (#436), unchanged: the install waits a person's
// restart by choice, and the checks skip, whatever the address serves.
void test_with_automatic_reboot_off_checks_still_skip() {
    HAL::InstallRecord::s_stubCannotKeep = false;
    Device device;
    device.url = "http://example.invalid/new-firmware-manual.bin";
    autoReboot = false;
    device.boot();

    device.runFor(2 * HOUR);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubBeginCalls, "precondition: firmware A was not installed once");
    serve(FIRMWARE_B, sizeof(FIRMWARE_B));
    device.runFor(DAY);

    TEST_ASSERT_EQUAL_UINT(1, HAL::OTAUpdate::s_stubBeginCalls);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_a_new_firmware_is_installed_by_the_hourly_check);
    RUN_TEST(test_a_forced_check_installs_a_new_firmware_only);
    RUN_TEST(test_with_automatic_reboot_off_checks_still_skip);
    return UNITY_END();
}

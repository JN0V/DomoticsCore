/**
 * @file test_ota_url_record_not_kept.cpp
 * @brief Native tests (#472): a device that cannot keep the record of what it
 *        installed does not install the same firmware from the update address
 *        at every check. The install is left for a person's restart, the
 *        status says why, and the checks after it write nothing.
 *
 * As in test_ota_url_install_record: the stub clock, a restart the code asks
 * for followed by a new boot with the same settings, writes counted by
 * HAL::OTAUpdate::s_stubBeginCalls. HAL::InstallRecord::s_stubCannotKeep
 * stands for a board whose record store fails (an ESP8266 whose file area
 * holds something else, which is never formatted).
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

const uint8_t FIRMWARE_A[8] = {0xE9, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48};
const uint8_t FIRMWARE_UPLOAD[10] = {0xE9, 0x52, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5A};

String updateUrl;
String otherUrl;

void configure(OTAComponent& ota) {
    OTAConfig config;
    config.updateUrl = updateUrl;
    config.checkIntervalMs = HOUR;
    config.autoReboot = true;
    config.requireDownloadHash = false;
    config.requireUploadHash = false;
    ota.setConfig(config);
    ota.begin();
    ota.setDownloader([](const String&, size_t& totalSize, OTAComponent::DownloadCallback onChunk) {
        totalSize = sizeof(FIRMWARE_A);
        return onChunk(FIRMWARE_A, sizeof(FIRMWARE_A));
    });
}

struct Device {
    std::unique_ptr<OTAComponent> ota;
    unsigned int restartsSeen = 0;

    void boot() {
        ota.reset();
        ota.reset(new OTAComponent());
        configure(*ota);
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
    HAL::InstallRecord::s_stubCannotKeep = false;
    updateUrl = "";
    otherUrl = "";
}

void tearDown() {
    HAL::InstallRecord::s_stubCannotKeep = false;
    HAL::Platform::resetMillisForTest();
    HAL::Platform::resetRestartCountForTest();
}

// Given a device that cannot keep the record, when the same firmware is
// served for 24 hours, then it is written once, the device does not restart
// by itself, and the status says why.
void test_a_record_not_kept_installs_once_and_says_why() {
    updateUrl = "http://example.invalid/not-kept.bin";
    HAL::InstallRecord::s_stubCannotKeep = true;
    Device device;
    device.boot();

    device.runFor(HOUR + MINUTE);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubBeginCalls, "precondition: the first check did not install");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubEndCalls, "precondition: the install was not committed");

    device.runFor(24 * HOUR);

    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubBeginCalls, "the same firmware was installed again");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(0, HAL::Platform::restartCountForTest, "the device restarted by itself");
    const String result = device.ota->getLastResult();
    TEST_ASSERT_TRUE_MESSAGE(result.indexOf("Reboot to finish") >= 0, result.c_str());
    TEST_ASSERT_TRUE_MESSAGE(result.indexOf("cannot keep the record") >= 0, result.c_str());
}

// The record kept, as today: one install, one restart, then nothing more.
void test_a_record_kept_installs_once_and_restarts_once() {
    updateUrl = "http://example.invalid/kept.bin";
    Device device;
    device.boot();

    device.runFor(25 * HOUR);

    TEST_ASSERT_EQUAL_UINT(1, HAL::OTAUpdate::s_stubBeginCalls);
    TEST_ASSERT_EQUAL_UINT(1, HAL::Platform::restartCountForTest);
}

// Only the update address's install waits: an install from another address
// a person gives restarts by itself, as before, the record kept or not.
void test_an_install_from_another_address_still_restarts() {
    updateUrl = "http://example.invalid/not-kept-check.bin";
    otherUrl = "http://example.invalid/not-kept-other.bin";
    HAL::InstallRecord::s_stubCannotKeep = true;
    Device device;
    device.boot();

    TEST_ASSERT_TRUE(device.ota->triggerUpdateFromUrl(otherUrl));
    device.runFor(5 * MINUTE);

    TEST_ASSERT_EQUAL_UINT(1, HAL::OTAUpdate::s_stubBeginCalls);
    TEST_ASSERT_EQUAL_UINT(1, HAL::Platform::restartCountForTest);
}

// An upload restarts by itself, as before, the record kept or not.
void test_an_upload_still_restarts() {
    updateUrl = "http://example.invalid/not-kept-upload.bin";
    HAL::InstallRecord::s_stubCannotKeep = true;
    Device device;
    device.boot();

    TEST_ASSERT_TRUE(device.ota->beginUpload(sizeof(FIRMWARE_UPLOAD)));
    TEST_ASSERT_TRUE(device.ota->acceptUploadChunk(FIRMWARE_UPLOAD, sizeof(FIRMWARE_UPLOAD)));
    TEST_ASSERT_TRUE(device.ota->finalizeUpload());
    device.runFor(5 * MINUTE);

    TEST_ASSERT_EQUAL_UINT(1, HAL::Platform::restartCountForTest);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_a_record_not_kept_installs_once_and_says_why);
    RUN_TEST(test_a_record_kept_installs_once_and_restarts_once);
    RUN_TEST(test_an_install_from_another_address_still_restarts);
    RUN_TEST(test_an_upload_still_restarts);
    return UNITY_END();
}

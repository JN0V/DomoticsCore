/**
 * @file test_ota_url_install_record.cpp
 * @brief Native tests (#454): the record of the firmware running, kept
 *        across a restart, follows every install. Once a person's own
 *        install replaced the firmware from the update address, the next
 *        periodic check installs that address's firmware again, as before
 *        #454. A failed download after the restart is tried again at the
 *        next check, and writes nothing while the firmware is the same.
 *
 * As in test_ota_url_install_after_restart: the stub clock, a restart the
 * code asks for followed by a new boot with the same settings, downloads
 * counted by a fake downloader, writes by HAL::OTAUpdate::s_stubBeginCalls.
 * Each test uses its own update address. The running image's identity is
 * HAL::Platform::sketchMD5ForTest, which a test changes to stand for a
 * firmware flashed over the cable.
 */

#include <unity.h>
#include <memory>
#include <DomoticsCore/OTA.h>
#include <DomoticsCore/Update_HAL.h>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

namespace {

const unsigned long HOUR = 3600000UL;
const unsigned long MINUTE = 60000UL;

const uint8_t FIRMWARE_A[8] = {0xE9, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18};
const uint8_t FIRMWARE_B[8] = {0xE9, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28};
const uint8_t FIRMWARE_UPLOAD[10] = {0xE9, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3A};

String updateUrl;
String otherUrl;
const uint8_t* served = nullptr;
size_t servedSize = 0;
unsigned int downloadCalls = 0;
unsigned int failuresLeft = 0;

void configure(OTAComponent& ota) {
    OTAConfig config;
    config.updateUrl = updateUrl;
    config.checkIntervalMs = HOUR;
    config.autoReboot = true;
    config.requireDownloadHash = false;
    config.requireUploadHash = false;
    ota.setConfig(config);
    ota.begin();
    ota.setDownloader([](const String& url, size_t& totalSize, OTAComponent::DownloadCallback onChunk) {
        ++downloadCalls;
        if (failuresLeft > 0) {
            --failuresLeft;
            return false;
        }
        // Another address serves FIRMWARE_B, the update address what is set.
        const bool other = !otherUrl.isEmpty() && url == otherUrl;
        const uint8_t* data = other ? FIRMWARE_B : served;
        const size_t size = other ? sizeof(FIRMWARE_B) : servedSize;
        totalSize = size;
        return onChunk(data, size);
    });
}

struct Device {
    std::unique_ptr<OTAComponent> ota;
    unsigned int boots = 0;
    unsigned int restartsSeen = 0;
    // The running image after the next restart, when a test sets it.
    String imageAfterRestart;

    void boot() {
        ota.reset();
        ota.reset(new OTAComponent());
        configure(*ota);
        ++boots;
    }

    void loopOnce() {
        ota->loop();
        if (HAL::Platform::restartCountForTest > restartsSeen) {
            restartsSeen = HAL::Platform::restartCountForTest;
            if (!imageAfterRestart.isEmpty()) HAL::Platform::sketchMD5ForTest = imageAfterRestart;
            boot();
        }
    }

    void runFor(unsigned long duration) {
        for (unsigned long elapsed = 0; elapsed < duration; elapsed += MINUTE) {
            HAL::Platform::advanceMillisForTest(MINUTE);
            loopOnce();
        }
    }
};

// The first periodic check installs FIRMWARE_A from the update address and
// the device restarts onto it; a later check then writes nothing.
void installAndRestartOnto(Device& device) {
    served = FIRMWARE_A;
    servedSize = sizeof(FIRMWARE_A);
    device.boot();
    device.runFor(HOUR + MINUTE);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubBeginCalls, "precondition: the first check did not write");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::Platform::restartCountForTest, "precondition: the device did not restart");
    device.runFor(HOUR);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubBeginCalls, "precondition: the same firmware was written again");
}

}  // namespace

void setUp() {
    HAL::Platform::setMillisForTest(1000);
    HAL::Platform::resetRestartCountForTest();
    HAL::OTAUpdate::s_stubBeginCalls = 0;
    HAL::OTAUpdate::s_stubEndCalls = 0;
    HAL::OTAUpdate::s_stubBytesWritten = 0;
    updateUrl = "";
    otherUrl = "";
    served = nullptr;
    servedSize = 0;
    downloadCalls = 0;
    failuresLeft = 0;
    HAL::Platform::sketchMD5ForTest = "";
}

void tearDown() {
    HAL::Platform::sketchMD5ForTest = "";
    HAL::Platform::resetMillisForTest();
    HAL::Platform::resetRestartCountForTest();
}

// The same firmware at the next check: the page says no update is needed,
// and the component is idle, not in error.
void test_the_same_firmware_leaves_the_component_idle() {
    updateUrl = "http://example.invalid/record-idle.bin";
    Device device;
    installAndRestartOnto(device);

    TEST_ASSERT_EQUAL(static_cast<int>(OTAComponent::State::Idle), static_cast<int>(device.ota->getState()));
    TEST_ASSERT_EQUAL_STRING("No update needed", device.ota->getLastResult().c_str());
}

// After an upload replaced the firmware from the update address, the next
// periodic check installs that address's firmware again, as before #454.
void test_after_an_upload_the_address_firmware_is_installed_again() {
    updateUrl = "http://example.invalid/record-upload.bin";
    Device device;
    installAndRestartOnto(device);

    TEST_ASSERT_TRUE(device.ota->beginUpload(sizeof(FIRMWARE_UPLOAD)));
    TEST_ASSERT_TRUE(device.ota->acceptUploadChunk(FIRMWARE_UPLOAD, sizeof(FIRMWARE_UPLOAD)));
    TEST_ASSERT_TRUE(device.ota->finalizeUpload());
    device.runFor(5 * MINUTE);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(2, HAL::Platform::restartCountForTest, "precondition: no restart after the upload");

    device.runFor(HOUR);

    TEST_ASSERT_EQUAL_UINT_MESSAGE(3, HAL::OTAUpdate::s_stubBeginCalls,
                                   "the address's firmware was not installed over the upload");
    TEST_ASSERT_EQUAL_UINT(sizeof(FIRMWARE_A), HAL::OTAUpdate::s_stubBytesWritten);
    TEST_ASSERT_EQUAL_UINT(3, HAL::Platform::restartCountForTest);
}

// After a person's install from another address, the next periodic check
// installs the update address's firmware again, and only once.
void test_after_an_install_from_another_address_the_address_firmware_is_installed_again() {
    updateUrl = "http://example.invalid/record-url.bin";
    otherUrl = "http://example.invalid/record-other.bin";
    Device device;
    installAndRestartOnto(device);

    TEST_ASSERT_TRUE(device.ota->triggerUpdateFromUrl(otherUrl));
    device.runFor(5 * MINUTE);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(2, HAL::OTAUpdate::s_stubBeginCalls, "precondition: the other address was not written");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(2, HAL::Platform::restartCountForTest, "precondition: no restart after it");

    device.runFor(HOUR);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(3, HAL::OTAUpdate::s_stubBeginCalls,
                                   "the address's firmware was not installed over the other one");
    TEST_ASSERT_EQUAL_UINT(3, HAL::Platform::restartCountForTest);

    device.runFor(3 * HOUR);
    TEST_ASSERT_EQUAL_UINT(3, HAL::OTAUpdate::s_stubBeginCalls);
    TEST_ASSERT_EQUAL_UINT(3, HAL::Platform::restartCountForTest);
}

// After the restart, a failed download is tried again at the next check;
// the same firmware is still not written, a new one then is.
void test_a_failed_download_after_the_restart_is_tried_again() {
    updateUrl = "http://example.invalid/record-failed.bin";
    Device device;
    installAndRestartOnto(device);
    const unsigned int downloadsBefore = downloadCalls;

    failuresLeft = 1;
    device.runFor(HOUR);
    TEST_ASSERT_EQUAL_UINT(downloadsBefore + 1, downloadCalls);
    TEST_ASSERT_EQUAL(static_cast<int>(OTAComponent::State::Error), static_cast<int>(device.ota->getState()));

    device.runFor(HOUR);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(downloadsBefore + 2, downloadCalls, "the next check did not try again");
    TEST_ASSERT_EQUAL_UINT(1, HAL::OTAUpdate::s_stubBeginCalls);
    TEST_ASSERT_EQUAL_UINT(1, HAL::Platform::restartCountForTest);

    served = FIRMWARE_B;
    servedSize = sizeof(FIRMWARE_B);
    failuresLeft = 1;
    device.runFor(HOUR);
    TEST_ASSERT_EQUAL_UINT(1, HAL::OTAUpdate::s_stubBeginCalls);
    device.runFor(HOUR + MINUTE);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(2, HAL::OTAUpdate::s_stubBeginCalls, "the new firmware was not installed after the failure");
    TEST_ASSERT_EQUAL_UINT(2, HAL::Platform::restartCountForTest);
}

// A firmware over maxDownloadSize is refused by the comparing download too:
// nothing is written, the component reports the size.
void test_the_comparing_download_keeps_the_size_ceiling() {
    updateUrl = "http://example.invalid/record-ceiling.bin";
    Device device;
    installAndRestartOnto(device);

    OTAConfig config = device.ota->getConfig();
    config.maxDownloadSize = 4;
    device.ota->setConfig(config);
    device.runFor(HOUR);

    TEST_ASSERT_EQUAL_UINT(1, HAL::OTAUpdate::s_stubBeginCalls);
    TEST_ASSERT_EQUAL_STRING("Firmware too large", device.ota->getLastError().c_str());
}

// A firmware flashed over the cable after the install leaves the record (NVS
// or LittleFS) as it was: the next periodic check sees another image runs and
// installs the address's firmware again, once; then the checks are quiet.
void test_after_a_cable_flash_the_address_firmware_is_installed_again() {
    updateUrl = "http://example.invalid/record-cable.bin";
    HAL::Platform::sketchMD5ForTest = "image-from-address";
    Device device;
    installAndRestartOnto(device);

    // A person flashes another build over the cable: same settings, the
    // record untouched, another running image.
    HAL::Platform::sketchMD5ForTest = "image-from-cable";
    device.boot();
    device.imageAfterRestart = "image-from-address-2";
    device.runFor(HOUR + MINUTE);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(2, HAL::OTAUpdate::s_stubBeginCalls,
                                   "the address's firmware was not installed over the cable flash");
    TEST_ASSERT_EQUAL_UINT(sizeof(FIRMWARE_A), HAL::OTAUpdate::s_stubBytesWritten);
    TEST_ASSERT_EQUAL_UINT(2, HAL::Platform::restartCountForTest);

    // The device now runs the address's firmware again: the checks are quiet.
    TEST_ASSERT_EQUAL_STRING("image-from-address-2", HAL::Platform::sketchMD5ForTest.c_str());
    device.runFor(5 * HOUR);
    TEST_ASSERT_EQUAL_UINT(2, HAL::OTAUpdate::s_stubBeginCalls);
    TEST_ASSERT_EQUAL_UINT(2, HAL::Platform::restartCountForTest);
}

// The record is bound to the image at the first start after the install's
// restart, not at the first check: a cable flash within that first hour is
// told from the address's firmware too.
void test_a_cable_flash_before_the_first_check_is_told_apart() {
    updateUrl = "http://example.invalid/record-cable-early.bin";
    served = FIRMWARE_A;
    servedSize = sizeof(FIRMWARE_A);
    HAL::Platform::sketchMD5ForTest = "image-before";
    Device device;
    device.imageAfterRestart = "image-from-address";
    device.boot();
    device.runFor(HOUR + MINUTE);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubBeginCalls, "precondition: the first check did not write");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::Platform::restartCountForTest, "precondition: the device did not restart");

    // Flashed over the cable right after that restart, before any check.
    HAL::Platform::sketchMD5ForTest = "image-from-cable";
    device.imageAfterRestart = "image-from-address-2";
    device.boot();
    device.runFor(HOUR + MINUTE);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(2, HAL::OTAUpdate::s_stubBeginCalls,
                                   "a cable flash before the first check was taken for the address's firmware");
    TEST_ASSERT_EQUAL_UINT(2, HAL::Platform::restartCountForTest);
    device.runFor(3 * HOUR);
    TEST_ASSERT_EQUAL_UINT(2, HAL::OTAUpdate::s_stubBeginCalls);
    TEST_ASSERT_EQUAL_UINT(2, HAL::Platform::restartCountForTest);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_the_same_firmware_leaves_the_component_idle);
    RUN_TEST(test_after_an_upload_the_address_firmware_is_installed_again);
    RUN_TEST(test_after_an_install_from_another_address_the_address_firmware_is_installed_again);
    RUN_TEST(test_a_failed_download_after_the_restart_is_tried_again);
    RUN_TEST(test_the_comparing_download_keeps_the_size_ceiling);
    RUN_TEST(test_after_a_cable_flash_the_address_firmware_is_installed_again);
    RUN_TEST(test_a_cable_flash_before_the_first_check_is_told_apart);
    return UNITY_END();
}

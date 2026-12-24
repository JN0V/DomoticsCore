/**
 * @file test_ota_url_install_after_restart.cpp
 * @brief Native tests: with automatic reboot on, the firmware at the update
 *        address is installed once, the device restarts onto it once, and
 *        later periodic checks install nothing more while the address
 *        serves that same firmware. A new firmware at the address, a
 *        person's own install and a failed download stay as they are today.
 *
 * The clock is the stub clock (HAL::Platform::setMillisForTest), reset in
 * tearDown. A restart the code asks for (HAL::Platform::restartCountForTest
 * goes up) is followed by a new boot with the same settings: the component
 * is destroyed and a new one is configured and begun, as on a board.
 * Downloads are counted by a fake downloader, which also records the
 * address, the firmware and the size it served last; writes are counted
 * by HAL::OTAUpdate::s_stubBeginCalls (each write opens an update first),
 * and the size written last by HAL::OTAUpdate::s_stubBytesWritten.
 *
 * Each test uses its own update address and its own firmware bytes, so
 * nothing a build keeps across a restart in one test can decide another.
 * The new firmware of "New firmware at the address" has the very size of
 * the one running, with other bytes: a build telling firmwares apart by
 * their size alone does not install it.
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

// The firmwares served. FIRMWARE_B has the size of FIRMWARE_D, other bytes.
const uint8_t FIRMWARE_A[8] = {0xE9, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08};
const uint8_t FIRMWARE_B[9] = {0xE9, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28};
const uint8_t FIRMWARE_C[10] = {0xE9, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39};
const uint8_t FIRMWARE_D[9] = {0xE9, 0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48};
const uint8_t FIRMWARE_E[11] = {0xE9, 0x51, 0x52, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5A};
const uint8_t FIRMWARE_F[13] = {0xE9, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6A, 0x6B, 0x6C};
const uint8_t FIRMWARE_G[14] = {0xE9, 0x71, 0x72, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7A, 0x7B, 0x7C, 0x7D};
const uint8_t FIRMWARE_H[15] = {0xE9, 0x81, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x8A, 0x8B, 0x8C, 0x8D, 0x8E};

// What the update address serves now, what another address a person gives
// serves, and how many of the next downloads fail before sending anything.
String updateUrl;
const uint8_t* served = nullptr;
size_t servedSize = 0;
String otherUrl;
const uint8_t* otherServed = nullptr;
size_t otherServedSize = 0;
unsigned int downloadCalls = 0;
unsigned int failuresLeft = 0;
// The address, firmware and size of the last download that sent bytes.
String lastServedUrl;
const uint8_t* lastServed = nullptr;
size_t lastServedSize = 0;

void serve(const uint8_t* data, size_t size) {
    served = data;
    servedSize = size;
}

// The device's settings, the same on every boot: the update address, the
// hourly check, automatic reboot on.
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
        const bool other = !otherUrl.isEmpty() && url == otherUrl;
        const uint8_t* data = other ? otherServed : served;
        const size_t size = other ? otherServedSize : servedSize;
        lastServedUrl = url;
        lastServed = data;
        lastServedSize = size;
        totalSize = size;
        return onChunk(data, size);
    });
}

// A device: a restart the code asks for is followed by a new boot with
// the same settings.
struct Device {
    std::unique_ptr<OTAComponent> ota;
    unsigned int boots = 0;
    unsigned int restartsSeen = 0;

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
            boot();
        }
    }

    // Loops once a minute for the given time.
    void runFor(unsigned long duration) {
        for (unsigned long elapsed = 0; elapsed < duration; elapsed += MINUTE) {
            HAL::Platform::advanceMillisForTest(MINUTE);
            loopOnce();
        }
    }
};

// The first periodic check installs the firmware served at the update
// address, and the device restarts onto it: a second boot.
void installAndRestartOnto(Device& device, size_t firmwareSize) {
    device.boot();
    TEST_ASSERT_EQUAL_UINT32(HOUR, device.ota->getConfig().checkIntervalMs);
    TEST_ASSERT_TRUE(device.ota->getConfig().autoReboot);
    device.runFor(HOUR + MINUTE);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubBeginCalls, "precondition: the first check did not write");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(firmwareSize, HAL::OTAUpdate::s_stubBytesWritten,
                                   "precondition: the first check did not write the firmware served");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubEndCalls, "precondition: the install was not committed");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::Platform::restartCountForTest, "precondition: the device did not restart");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(2, device.boots, "precondition: the device did not boot again");
}

}  // namespace

void setUp() {
    HAL::Platform::setMillisForTest(1000);
    HAL::Platform::resetRestartCountForTest();
    HAL::OTAUpdate::s_stubBeginCalls = 0;
    HAL::OTAUpdate::s_stubEndCalls = 0;
    HAL::OTAUpdate::s_stubAbortCalls = 0;
    HAL::OTAUpdate::s_stubBytesWritten = 0;
    updateUrl = "";
    served = nullptr;
    servedSize = 0;
    otherUrl = "";
    otherServed = nullptr;
    otherServedSize = 0;
    downloadCalls = 0;
    failuresLeft = 0;
    lastServedUrl = "";
    lastServed = nullptr;
    lastServedSize = 0;
}

void tearDown() {
    HAL::Platform::resetMillisForTest();
    HAL::Platform::resetRestartCountForTest();
}

// Scenario: Same firmware for a day.
// Given a device that installed the firmware from its update address and
// restarted onto it, automatic reboot on,
// When the periodic check falls due 24 times in 24 hours and the address
// still serves the same firmware,
// Then nothing is written again and the device does not restart.
//
// Clauses:
// - installed from its update address: config.updateUrl set, the first
//   hourly check writes it (precondition: 1 write of its 8 bytes, committed).
// - restarted onto it: precondition 1 restart, and a second boot with the
//   same settings.
// - automatic reboot on: autoReboot = true on every boot (asserted).
// - falls due 24 times in 24 hours: the hourly interval asserted, a loop
//   each minute for 24 hours after the new boot.
// - the same firmware: the address keeps serving the same 8 bytes.
// - nothing written again: s_stubBeginCalls still 1 (on the base each
//   hourly check writes it again).
// - does not restart: restartCountForTest still 1, the device on its
//   second boot still.
// Downloads are not counted: whether a check downloads to tell the
// firmware is the same is left to the build.
// Cheapest cheat: no periodic check at all once a firmware is installed,
// or a skip by address alone; "New firmware at the address" and "Failed
// download" fail on them.
void test_ota_same_firmware_for_a_day_is_not_installed_again() {
    updateUrl = "http://example.invalid/same-day.bin";
    serve(FIRMWARE_A, sizeof(FIRMWARE_A));
    Device device;
    installAndRestartOnto(device, sizeof(FIRMWARE_A));

    device.runFor(24 * HOUR);

    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubBeginCalls,
                                   "the periodic check wrote the same firmware again");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::Platform::restartCountForTest,
                                   "the device restarted again for the same firmware");
    TEST_ASSERT_EQUAL_UINT(2, device.boots);
}

// Scenario: New firmware at the address (kept as today).
// Given the same device (installed the firmware from its update address,
// restarted onto it, automatic reboot on),
// When a different firmware is put at the address,
// Then at the next periodic check it is installed once and the device
// restarts onto it once.
//
// Clauses:
// - the same device: installAndRestartOnto (preconditions).
// - a different firmware: after the restart the address serves other
//   bytes of the very same size (9 bytes, as the firmware running).
// - at the next periodic check: an hour and a minute after the new boot,
//   the check falls due once and its restart comes.
// - installed once: s_stubBeginCalls 2 (one more), 9 bytes written and
//   committed (s_stubEndCalls 1 since that write's begin), and the last
//   download, the one written, served the new firmware from the update
//   address.
// - restarts onto it once: restartCountForTest 2, a third boot, and still
//   2 half an hour later.
// Cheapest cheat: a skip by address alone, by "installed once" kept
// forever, or by the size of the firmware installed; each writes
// nothing here.
void test_ota_new_firmware_at_the_address_is_installed_once() {
    updateUrl = "http://example.invalid/new-firmware.bin";
    serve(FIRMWARE_D, sizeof(FIRMWARE_D));
    Device device;
    installAndRestartOnto(device, sizeof(FIRMWARE_D));

    serve(FIRMWARE_B, sizeof(FIRMWARE_B));
    device.runFor(HOUR + MINUTE);

    TEST_ASSERT_EQUAL_UINT_MESSAGE(2, HAL::OTAUpdate::s_stubBeginCalls,
                                   "the new firmware was not written once at the next check");
    TEST_ASSERT_EQUAL_UINT(sizeof(FIRMWARE_B), HAL::OTAUpdate::s_stubBytesWritten);
    TEST_ASSERT_TRUE_MESSAGE(lastServed == FIRMWARE_B, "the firmware written is not the new one");
    TEST_ASSERT_EQUAL_UINT(sizeof(FIRMWARE_B), lastServedSize);
    TEST_ASSERT_EQUAL_STRING(updateUrl.c_str(), lastServedUrl.c_str());
    TEST_ASSERT_EQUAL_UINT(1, HAL::OTAUpdate::s_stubEndCalls);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(2, HAL::Platform::restartCountForTest,
                                   "the device did not restart onto the new firmware once");
    TEST_ASSERT_EQUAL_UINT(3, device.boots);

    device.runFor(30 * MINUTE);
    TEST_ASSERT_EQUAL_UINT(2, HAL::OTAUpdate::s_stubBeginCalls);
    TEST_ASSERT_EQUAL_UINT(2, HAL::Platform::restartCountForTest);
}

// Scenario: A person's own install (kept as today), the upload.
// Given the same device (installed from its update address, restarted
// onto it, the address still serving that firmware),
// When a person uploads a firmware,
// Then it is installed and the device restarts.
//
// Clauses:
// - the same device: installAndRestartOnto (preconditions).
// - uploads: beginUpload, one chunk, finalizeUpload, each true.
// - installed: s_stubBeginCalls 2, its 10 bytes written, committed.
// - restarts: restartCountForTest 2 within five minutes, a third boot.
// Cheapest cheat: none; refusing installs after the restart fails here.
void test_ota_person_upload_after_restart_installs_and_restarts() {
    updateUrl = "http://example.invalid/person-upload.bin";
    serve(FIRMWARE_E, sizeof(FIRMWARE_E));
    Device device;
    installAndRestartOnto(device, sizeof(FIRMWARE_E));

    HAL::Platform::advanceMillisForTest(MINUTE);
    TEST_ASSERT_TRUE_MESSAGE(device.ota->beginUpload(sizeof(FIRMWARE_C)), "the upload was refused");
    TEST_ASSERT_TRUE(device.ota->acceptUploadChunk(FIRMWARE_C, sizeof(FIRMWARE_C)));
    TEST_ASSERT_TRUE_MESSAGE(device.ota->finalizeUpload(), "the upload was not installed");
    device.runFor(5 * MINUTE);

    TEST_ASSERT_EQUAL_UINT_MESSAGE(2, HAL::OTAUpdate::s_stubBeginCalls, "the upload was not written");
    TEST_ASSERT_EQUAL_UINT(sizeof(FIRMWARE_C), HAL::OTAUpdate::s_stubBytesWritten);
    TEST_ASSERT_EQUAL_UINT(1, HAL::OTAUpdate::s_stubEndCalls);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(2, HAL::Platform::restartCountForTest, "the device did not restart after the upload");
    TEST_ASSERT_EQUAL_UINT(3, device.boots);
}

// Scenario: A person's own install (kept as today), the forced check.
// Given the same device, the address still serving the same firmware,
// When a person asks a forced check,
// Then it is installed and the device restarts.
//
// Clauses:
// - the same device: installAndRestartOnto (preconditions).
// - a forced check: triggerImmediateCheck(true), a minute after the boot,
//   well before the next periodic check.
// - installed: one more download, s_stubBeginCalls 2, the same 13 bytes
//   written, committed.
// - restarts: restartCountForTest 2 within five minutes, a third boot.
// Cheapest cheat: none; skipping the same firmware on a forced check
// too fails here.
void test_ota_person_forced_check_after_restart_installs_and_restarts() {
    updateUrl = "http://example.invalid/person-forced.bin";
    serve(FIRMWARE_F, sizeof(FIRMWARE_F));
    Device device;
    installAndRestartOnto(device, sizeof(FIRMWARE_F));
    const unsigned int downloadsBefore = downloadCalls;

    HAL::Platform::advanceMillisForTest(MINUTE);
    TEST_ASSERT_TRUE(device.ota->triggerImmediateCheck(true));
    device.runFor(5 * MINUTE);

    TEST_ASSERT_EQUAL_UINT_MESSAGE(2, HAL::OTAUpdate::s_stubBeginCalls, "the forced check did not write");
    TEST_ASSERT_EQUAL_UINT(downloadsBefore + 1, downloadCalls);
    TEST_ASSERT_EQUAL_UINT(sizeof(FIRMWARE_F), HAL::OTAUpdate::s_stubBytesWritten);
    TEST_ASSERT_EQUAL_UINT(1, HAL::OTAUpdate::s_stubEndCalls);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(2, HAL::Platform::restartCountForTest, "the device did not restart after the forced check");
    TEST_ASSERT_EQUAL_UINT(3, device.boots);
}

// Scenario: A person's own install (kept as today), from an address.
// Given the same device, the address still serving the same firmware,
// When a person asks an install from an address they give,
// Then it is installed and the device restarts.
//
// Clauses:
// - the same device: installAndRestartOnto (preconditions).
// - an address they give: first another address serving 15 other bytes,
//   triggerUpdateFromUrl(other); then, after that restart, the update
//   address itself, triggerUpdateFromUrl(update address), serving the
//   very firmware running: a person may give it.
// - installed, each time: one more write (s_stubBeginCalls 2 then 3), the
//   bytes that address serves, committed.
// - restarts, each time: restartCountForTest 2 then 3, a boot each.
// Cheapest cheat: refusing a person's install of the firmware already
// running; the second half fails on it.
void test_ota_person_url_install_after_restart_installs_and_restarts() {
    updateUrl = "http://example.invalid/person-url.bin";
    serve(FIRMWARE_G, sizeof(FIRMWARE_G));
    otherUrl = "http://example.invalid/person-other.bin";
    otherServed = FIRMWARE_H;
    otherServedSize = sizeof(FIRMWARE_H);
    Device device;
    installAndRestartOnto(device, sizeof(FIRMWARE_G));

    HAL::Platform::advanceMillisForTest(MINUTE);
    TEST_ASSERT_TRUE(device.ota->triggerUpdateFromUrl(otherUrl));
    device.runFor(5 * MINUTE);

    TEST_ASSERT_EQUAL_UINT_MESSAGE(2, HAL::OTAUpdate::s_stubBeginCalls, "the address given was not written");
    TEST_ASSERT_EQUAL_UINT(sizeof(FIRMWARE_H), HAL::OTAUpdate::s_stubBytesWritten);
    TEST_ASSERT_EQUAL_UINT(1, HAL::OTAUpdate::s_stubEndCalls);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(2, HAL::Platform::restartCountForTest, "the device did not restart after the address given");
    TEST_ASSERT_EQUAL_UINT(3, device.boots);

    HAL::Platform::advanceMillisForTest(MINUTE);
    TEST_ASSERT_TRUE(device.ota->triggerUpdateFromUrl(updateUrl));
    device.runFor(5 * MINUTE);

    TEST_ASSERT_EQUAL_UINT_MESSAGE(3, HAL::OTAUpdate::s_stubBeginCalls, "the update address given by a person was not written");
    TEST_ASSERT_EQUAL_UINT(sizeof(FIRMWARE_G), HAL::OTAUpdate::s_stubBytesWritten);
    TEST_ASSERT_EQUAL_UINT(1, HAL::OTAUpdate::s_stubEndCalls);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(3, HAL::Platform::restartCountForTest,
                                   "the device did not restart after the update address given by a person");
    TEST_ASSERT_EQUAL_UINT(4, device.boots);
}

// Scenario: Failed download (kept as today).
// Given an update address whose download fails,
// When the next periodic check falls due,
// Then the device tries again.
//
// Clauses:
// - the download fails: the fake downloader fails the first try;
//   precondition 1 download, nothing written, no restart.
// - the next periodic check: one more hour and a minute of loops.
// - tries again: downloadCalls 2; that try succeeds, so the firmware is
//   written once (its 8 bytes) and the device restarts once.
// Cheapest cheat: none; counting a failed try as installed downloads
// nothing more here.
void test_ota_failed_download_is_tried_again_at_the_next_check() {
    updateUrl = "http://example.invalid/failed-download.bin";
    serve(FIRMWARE_A, sizeof(FIRMWARE_A));
    failuresLeft = 1;
    Device device;
    device.boot();

    device.runFor(HOUR);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, downloadCalls, "precondition: the first check did not try");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(0, HAL::OTAUpdate::s_stubBeginCalls, "precondition: the failed try wrote");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(0, HAL::Platform::restartCountForTest, "precondition: the failed try restarted");

    device.runFor(HOUR + MINUTE);

    TEST_ASSERT_EQUAL_UINT_MESSAGE(2, downloadCalls, "the next periodic check did not try again");
    TEST_ASSERT_EQUAL_UINT(1, HAL::OTAUpdate::s_stubBeginCalls);
    TEST_ASSERT_EQUAL_UINT(sizeof(FIRMWARE_A), HAL::OTAUpdate::s_stubBytesWritten);
    TEST_ASSERT_EQUAL_UINT(1, HAL::Platform::restartCountForTest);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_ota_same_firmware_for_a_day_is_not_installed_again);
    RUN_TEST(test_ota_new_firmware_at_the_address_is_installed_once);
    RUN_TEST(test_ota_person_upload_after_restart_installs_and_restarts);
    RUN_TEST(test_ota_person_forced_check_after_restart_installs_and_restarts);
    RUN_TEST(test_ota_person_url_install_after_restart_installs_and_restarts);
    RUN_TEST(test_ota_failed_download_is_tried_again_at_the_next_check);
    return UNITY_END();
}

/**
 * @file test_ota_url_install_once.cpp
 * @brief Native tests: a firmware installed from the update address, with
 *        automatic reboot off, is written once. Until a person restarts the
 *        device, a check (periodic or asked by hand) neither downloads nor
 *        writes it again, and the page keeps asking for the restart. A
 *        failed first try, a person's own install and a restarted device
 *        stay as they are today.
 *
 * The clock is the stub clock (HAL::Platform::setMillisForTest), reset in
 * tearDown. Downloads are counted by a fake downloader, writes by
 * HAL::OTAUpdate::s_stubBeginCalls (each write opens an update first).
 */

#include <unity.h>
#include <cstring>
#include <DomoticsCore/Core.h>
#include <DomoticsCore/OTA.h>
#include <DomoticsCore/Update_HAL.h>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

namespace {

const char* const APPLIED = "Update applied. Reboot to finish.";
const char* const UPDATE_URL = "http://example.invalid/fw.bin";
const char* const OTHER_URL = "http://example.invalid/other.bin";
const unsigned long HOUR = 3600000UL;
const unsigned long MINUTE = 60000UL;

unsigned int downloadCalls = 0;
// How many of the next downloads fail before sending anything.
unsigned int failuresLeft = 0;

// An update address, the hourly check, automatic reboot off, and a fake
// downloader streaming 8 bytes of firmware.
void configure(OTAComponent& ota) {
    OTAConfig config;
    config.updateUrl = UPDATE_URL;
    config.checkIntervalMs = HOUR;
    config.autoReboot = false;
    config.requireDownloadHash = false;
    config.requireUploadHash = false;
    ota.setConfig(config);
    ota.begin();
    ota.setDownloader([](const String&, size_t& totalSize, OTAComponent::DownloadCallback onChunk) {
        ++downloadCalls;
        if (failuresLeft > 0) {
            --failuresLeft;
            return false;
        }
        const uint8_t firmware[8] = {0xE9, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08};
        totalSize = sizeof(firmware);
        return onChunk(firmware, sizeof(firmware));
    });
}

// Loops once a minute for the given time.
void runFor(OTAComponent& ota, unsigned long duration) {
    for (unsigned long elapsed = 0; elapsed < duration; elapsed += MINUTE) {
        HAL::Platform::advanceMillisForTest(MINUTE);
        ota.loop();
    }
}

// The first periodic check installs the firmware from the update address.
void installByFirstPeriodicCheck(OTAComponent& ota) {
    runFor(ota, HOUR);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, downloadCalls, "precondition: the first check did not download");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubBeginCalls, "precondition: the first check did not write");
    TEST_ASSERT_EQUAL_STRING_MESSAGE(APPLIED, ota.getLastResult().c_str(),
                                     "precondition: the install did not complete");
}

}  // namespace

void setUp() {
    HAL::Platform::setMillisForTest(1000);
    HAL::OTAUpdate::s_stubBeginCalls = 0;
    downloadCalls = 0;
    failuresLeft = 0;
}

void tearDown() {
    HAL::Platform::resetMillisForTest();
}

// Scenario: Hourly check.
// Given a firmware installed from the update address, automatic reboot
// off, and no restart yet,
// When the periodic check falls due, 24 times in 24 hours,
// Then nothing more is downloaded nor written, and the page still says
// "Update applied. Reboot to finish."
//
// Clauses:
// - installed from the update address: config.updateUrl set, the first
//   hourly check installs it (precondition: 1 download, 1 write, applied).
// - automatic reboot off: config.autoReboot = false (setup).
// - no restart yet: the same component instance throughout (setup).
// - falls due 24 times: a loop each minute for 24 hours, the hourly
//   interval asserted.
// - nothing more downloaded: downloadCalls still 1 (24 more on the base).
// - nothing more written: s_stubBeginCalls still 1.
// - the page's text: getLastResult() equals the applied text exactly.
// Cheapest cheat: turning the periodic check off altogether; the test
// "Failed first try" and "After the restart" then go red.
void test_ota_url_install_once_hourly_check_installs_nothing_more() {
    OTAComponent ota;
    configure(ota);
    TEST_ASSERT_EQUAL_UINT32(HOUR, ota.getConfig().checkIntervalMs);
    installByFirstPeriodicCheck(ota);

    runFor(ota, 24 * HOUR);

    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, downloadCalls, "the periodic check downloaded the firmware again");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubBeginCalls, "the periodic check wrote the firmware again");
    TEST_ASSERT_EQUAL_STRING(APPLIED, ota.getLastResult().c_str());
}

// Scenario: Check asked by hand.
// Given the same device (installed from the update address, automatic
// reboot off, no restart),
// When a person asks "check now",
// Then nothing is downloaded nor written, and the page still asks for
// the restart.
//
// Clauses:
// - the same device: installed by the first periodic check (precondition).
// - "check now": triggerImmediateCheck() without force, one loop, well
//   before the next periodic check is due.
// - nothing downloaded: downloadCalls still 1 (2 on the base).
// - nothing written: s_stubBeginCalls still 1.
// - still asks for the restart: getLastResult() equals the applied text.
// Cheapest cheat: ignoring every hand check; the existing
// test_ota_hand_check_answers keeps a hand check answering otherwise.
void test_ota_url_install_once_hand_check_installs_nothing() {
    OTAComponent ota;
    configure(ota);
    installByFirstPeriodicCheck(ota);

    HAL::Platform::advanceMillisForTest(MINUTE);
    TEST_ASSERT_TRUE(ota.triggerImmediateCheck());
    ota.loop();

    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, downloadCalls, "the check asked by hand downloaded the firmware again");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubBeginCalls, "the check asked by hand wrote the firmware again");
    TEST_ASSERT_EQUAL_STRING(APPLIED, ota.getLastResult().c_str());
}

// Scenario: Failed first try (kept as today).
// Given an update address whose download failed at the first check,
// When the next periodic check falls due,
// Then the device tries again.
//
// Clauses:
// - the first check's download failed: the fake downloader fails once;
//   precondition 1 download, nothing written, the page not applied.
// - the next periodic check: one more hour of loops each minute.
// - tries again: downloadCalls is 2, the firmware written once
//   (s_stubBeginCalls 1) and the page says the update applied.
// Cheapest cheat: none that also keeps the two scenarios above green
// without telling a failed try from an install.
void test_ota_url_install_once_failed_first_try_is_tried_again() {
    OTAComponent ota;
    configure(ota);
    failuresLeft = 1;

    runFor(ota, HOUR);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, downloadCalls, "precondition: the first check did not try");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(0, HAL::OTAUpdate::s_stubBeginCalls, "precondition: the failed try wrote");
    TEST_ASSERT_NOT_EQUAL(0, strcmp(APPLIED, ota.getLastResult().c_str()));

    runFor(ota, HOUR);

    TEST_ASSERT_EQUAL_UINT_MESSAGE(2, downloadCalls, "the next periodic check did not try again");
    TEST_ASSERT_EQUAL_UINT(1, HAL::OTAUpdate::s_stubBeginCalls);
    TEST_ASSERT_EQUAL_STRING(APPLIED, ota.getLastResult().c_str());
}

// Scenario: A person's own install (kept as today), the upload.
// Given a firmware installed and waiting its restart,
// When a person uploads a firmware,
// Then it is installed.
//
// Clauses:
// - installed and waiting: the first periodic check installed it.
// - uploads: beginUpload, one chunk, finalizeUpload, each returning true.
// - installed: a second update opened (s_stubBeginCalls 2) and
//   committed (s_stubEndCalls 1, counted since that begin), the page
//   applied again.
// Cheapest cheat: none; refusing every install after the first one
// fails here.
void test_ota_url_install_once_person_upload_still_installs() {
    OTAComponent ota;
    configure(ota);
    installByFirstPeriodicCheck(ota);

    HAL::Platform::advanceMillisForTest(MINUTE);
    const uint8_t firmware[8] = {0xE9, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17};
    TEST_ASSERT_TRUE_MESSAGE(ota.beginUpload(sizeof(firmware)), "the upload was refused");
    TEST_ASSERT_TRUE(ota.acceptUploadChunk(firmware, sizeof(firmware)));
    TEST_ASSERT_TRUE_MESSAGE(ota.finalizeUpload(), "the upload was not installed");

    TEST_ASSERT_EQUAL_UINT(2, HAL::OTAUpdate::s_stubBeginCalls);
    TEST_ASSERT_EQUAL_UINT(1, HAL::OTAUpdate::s_stubEndCalls);
    TEST_ASSERT_EQUAL_STRING(APPLIED, ota.getLastResult().c_str());
}

// Scenario: A person's own install (kept as today), from an address.
// Given a firmware installed and waiting its restart,
// When a person asks an install from an address they give,
// Then it is installed.
//
// Clauses:
// - installed and waiting: the first periodic check installed it.
// - an address they give: first another address,
//   triggerUpdateFromUrl(OTHER_URL), one loop; then the update address
//   itself, triggerUpdateFromUrl(UPDATE_URL), one loop: a person may give
//   the very address configured.
// - installed, each time: one more download, one more write, committed
//   (s_stubEndCalls 1, counted since that write's begin), the page
//   applied again.
// Cheapest cheat: refusing an install from the configured address while
// the restart waits; the second half fails on it.
void test_ota_url_install_once_person_url_install_still_installs() {
    OTAComponent ota;
    configure(ota);
    installByFirstPeriodicCheck(ota);

    HAL::Platform::advanceMillisForTest(MINUTE);
    TEST_ASSERT_TRUE(ota.triggerUpdateFromUrl(OTHER_URL));
    ota.loop();

    TEST_ASSERT_EQUAL_UINT_MESSAGE(2, downloadCalls, "the address given was not downloaded");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(2, HAL::OTAUpdate::s_stubBeginCalls, "the address given was not written");
    TEST_ASSERT_EQUAL_UINT(1, HAL::OTAUpdate::s_stubEndCalls);
    TEST_ASSERT_EQUAL_STRING(APPLIED, ota.getLastResult().c_str());

    HAL::Platform::advanceMillisForTest(MINUTE);
    TEST_ASSERT_TRUE(ota.triggerUpdateFromUrl(UPDATE_URL));
    ota.loop();

    TEST_ASSERT_EQUAL_UINT_MESSAGE(3, downloadCalls, "the update address given by a person was not downloaded");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(3, HAL::OTAUpdate::s_stubBeginCalls, "the update address given by a person was not written");
    TEST_ASSERT_EQUAL_UINT(1, HAL::OTAUpdate::s_stubEndCalls);
    TEST_ASSERT_EQUAL_STRING(APPLIED, ota.getLastResult().c_str());
}

// Scenario: After the restart (kept as today).
// Given a device restarted by a person after the install,
// When it starts,
// Then its checks run as on any start.
//
// Clauses:
// - installed, then restarted: a first component installs by its
//   periodic check; the restart is a new component, same config, begun.
// - its checks run: an hour after the start the periodic check downloads
//   and writes from the update address (one more of each), as on any start.
// Cheapest cheat: none; a "written once" kept past the restart (a static)
// fails here.
void test_ota_url_install_once_checks_run_after_restart() {
    {
        OTAComponent before;
        configure(before);
        installByFirstPeriodicCheck(before);
    }

    OTAComponent restarted;
    configure(restarted);
    runFor(restarted, HOUR);

    TEST_ASSERT_EQUAL_UINT_MESSAGE(2, downloadCalls, "the check after the restart did not download");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(2, HAL::OTAUpdate::s_stubBeginCalls, "the check after the restart did not write");
    TEST_ASSERT_EQUAL_STRING(APPLIED, restarted.getLastResult().c_str());
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_ota_url_install_once_hourly_check_installs_nothing_more);
    RUN_TEST(test_ota_url_install_once_hand_check_installs_nothing);
    RUN_TEST(test_ota_url_install_once_failed_first_try_is_tried_again);
    RUN_TEST(test_ota_url_install_once_person_upload_still_installs);
    RUN_TEST(test_ota_url_install_once_person_url_install_still_installs);
    RUN_TEST(test_ota_url_install_once_checks_run_after_restart);
    return UNITY_END();
}

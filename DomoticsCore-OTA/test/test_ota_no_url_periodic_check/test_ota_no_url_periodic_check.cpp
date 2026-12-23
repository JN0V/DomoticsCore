/**
 * @file test_ota_no_url_periodic_check.cpp
 * @brief Native tests: with no update address, the hourly automatic check
 *        must not erase an install's result on every loop.
 *
 * With the default settings (checkIntervalMs = 3600000, no updateUrl, no
 * manifestUrl) the periodic check came due one hour after begin(), found no
 * address, wrote "No update URL configured" and never moved its next due
 * time on. So every later loop ran it again and overwrote whatever the
 * status said, an install's "Update applied. Reboot to finish." included.
 *
 * The component is "running" through the hour: it loops once at the start
 * and once after the hour has passed, before the install. A fix may then
 * skip the check when there is no address, or let it run once and push the
 * next one out by its interval. Both pass these tests.
 *
 * The clock is the stub clock (HAL::Platform::setMillisForTest), reset in
 * tearDown so that a failed assertion cannot leave it installed.
 */

#include <unity.h>
#include <DomoticsCore/Core.h>
#include <DomoticsCore/OTA.h>
#include <DomoticsCore/Update_HAL.h>

#include <stdio.h>
#include <vector>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

namespace {

const char* const APPLIED = "Update applied. Reboot to finish.";
const char* const NO_URL = "No update URL configured";
const char* const SHA_THAT_CANNOT_MATCH =
    "deadbeefdeadbeefdeadbeefdeadbeefdeadbeefdeadbeefdeadbeefdeadbeef";

// The default settings, the reboot left to the person who installs by hand.
OTAConfig defaultsWithoutAutoReboot() {
    OTAConfig cfg;            // checkIntervalMs 3600000, no updateUrl, no manifestUrl
    cfg.autoReboot = false;
    return cfg;
}

// Begins the component at t = 1000 ms, loops once, then lets more than one
// hour pass and loops again: a component that has been running for over an
// hour, its periodic check now due (or already handled, once, by a fix).
void runForMoreThanOneHour(OTAComponent& ota) {
    HAL::Platform::setMillisForTest(1000);
    ota.begin();
    ota.loop();
    HAL::Platform::advanceMillisForTest(3600001);
    ota.loop();
}

// A fake downloader: announces and streams 8 bytes of firmware.
OTAComponent::Downloader eightByteDownloader() {
    return [](const String&, size_t& totalSize, OTAComponent::DownloadCallback onChunk) {
        std::vector<uint8_t> firmware(8, 0xE9);
        totalSize = firmware.size();
        return onChunk(firmware.data(), firmware.size());
    };
}

} // namespace

void setUp() {}

void tearDown() {
    HAL::Platform::resetMillisForTest();
}

// Scenario: an install result survives the next loop.
// Given an OTA component with default settings (no update address, hourly
//   check), running for more than one hour,
// When a firmware is installed (through a fake downloader) with automatic
//   reboot off,
// Then the status reads "Update applied. Reboot to finish." on the
//   following loops.
//
// Clauses:
// - default settings, no address: OTAConfig left at its defaults but
//   autoReboot (setup); the interval is asserted to be the default hour.
// - running for more than one hour: runForMoreThanOneHour, 3600001 ms.
// - installed, reboot off: the install loop ends with the applied text
//   (precondition assertion, so the test is red on its Then, not on setup).
// - on the following loops: 10 ms later, 4 more loops 10 ms apart, then
//   one 5 s after the install and 5 more 1 s apart (about 10 s, well under
//   the hour), each compared to the exact text. A check retried after a
//   second or a few, still writing "No update URL configured", fails here.
//   On the base the first loop already reads that text.
// Cheapest cheat: write the applied text again on every loop; nothing in
// the scenario forbids it, so it is an allowed outcome.
void test_ota_install_result_survives_the_next_loop() {
    OTAComponent ota(defaultsWithoutAutoReboot());
    TEST_ASSERT_EQUAL_UINT32(3600000, ota.getConfig().checkIntervalMs);
    TEST_ASSERT_TRUE(ota.getConfig().updateUrl.isEmpty());
    TEST_ASSERT_TRUE(ota.getConfig().manifestUrl.isEmpty());

    runForMoreThanOneHour(ota);

    ota.setDownloader(eightByteDownloader());
    TEST_ASSERT_TRUE(ota.triggerUpdateFromUrl("http://example.com/fw.bin"));
    ota.loop();
    TEST_ASSERT_EQUAL_STRING_MESSAGE(APPLIED, ota.getLastResult().c_str(),
        "precondition: the install did not complete");

    char msg[112];
    for (int i = 1; i <= 5; ++i) {
        HAL::Platform::advanceMillisForTest(10);
        ota.loop();
        snprintf(msg, sizeof(msg), "the install result was overwritten on loop %d after it", i);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(APPLIED, ota.getLastResult().c_str(), msg);
    }

    // Seconds later, still well under the hour: a short retry must not erase it.
    HAL::Platform::advanceMillisForTest(5000 - 50);
    for (int i = 0; i <= 5; ++i) {
        if (i > 0) HAL::Platform::advanceMillisForTest(1000);
        ota.loop();
        snprintf(msg, sizeof(msg), "the install result was overwritten %d ms after it",
                 5000 + 1000 * i);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(APPLIED, ota.getLastResult().c_str(), msg);
    }
    TEST_ASSERT_EQUAL(OTAComponent::State::Idle, ota.getState());
}

// Scenario: no address means no repeated check.
// Given the same component (default settings, no address), running for
//   more than one hour,
// When the status is set to a known text by an install (a manual upload,
//   reboot off, refused for a wrong SHA-256: "SHA256 mismatch"), then 100
//   loops run within one second (9 ms apart, 900 ms),
// Then the status is the same after each of the 100 loops.
//
// Clauses:
// - same component, more than one hour: as above (setup).
// - known text set by an install: an install outcome other than the
//   first test's, so a fix guarding on the one applied text fails here;
//   asserted equal to "SHA256 mismatch" before the loops start.
// - 100 loops within one second: 100 x 9 ms = 900 ms of stub clock.
// - same after each: compared inside the loop, with the loop's index; the
//   base fails on the first.
// Cheapest cheat: running the check but not writing the status; it would
// be invisible here and harmless to the person installing by hand.
void test_ota_no_address_means_no_repeated_check() {
    OTAComponent ota(defaultsWithoutAutoReboot());
    runForMoreThanOneHour(ota);

    const uint8_t firmware[16] = {0xE9, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08,
                                  0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10};
    TEST_ASSERT_TRUE(ota.beginUpload(sizeof(firmware), String(SHA_THAT_CANNOT_MATCH)));
    TEST_ASSERT_TRUE(ota.acceptUploadChunk(firmware, sizeof(firmware)));
    TEST_ASSERT_FALSE(ota.finalizeUpload());
    const String known = ota.getLastResult();
    TEST_ASSERT_EQUAL_STRING_MESSAGE("SHA256 mismatch", known.c_str(),
        "precondition: the upload did not end on the hash mismatch");

    for (int i = 1; i <= 100; ++i) {
        HAL::Platform::advanceMillisForTest(9);
        ota.loop();
        char msg[96];
        snprintf(msg, sizeof(msg), "the status changed on loop %d of 100", i);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(known.c_str(), ota.getLastResult().c_str(), msg);
    }
}

// Scenario: a manual check still says why it cannot run.
// Given a component with no update address (default settings),
// When a check is asked by hand (triggerImmediateCheck, then one loop),
// Then the status reads "No update URL configured".
// Kept as today: a guard, green on the base, so that a fix silencing the
// automatic check does not silence the manual one too.
//
// Clauses:
// - no address: default OTAConfig, URLs asserted empty (setup).
// - asked by hand: triggerImmediateCheck(false), the loop that runs it, at
//   a time the periodic check is not due (so only the manual ask can
//   produce the text).
// - the exact text: compared after that loop, the status having read
//   "Idle" before it.
void test_ota_manual_check_still_says_why_it_cannot_run() {
    HAL::Platform::setMillisForTest(1000);
    OTAComponent ota;
    TEST_ASSERT_TRUE(ota.getConfig().updateUrl.isEmpty());
    TEST_ASSERT_TRUE(ota.getConfig().manifestUrl.isEmpty());
    ota.begin();
    TEST_ASSERT_EQUAL_STRING("Idle", ota.getLastResult().c_str());

    TEST_ASSERT_TRUE(ota.triggerImmediateCheck());
    HAL::Platform::advanceMillisForTest(10);
    ota.loop();

    TEST_ASSERT_EQUAL_STRING(NO_URL, ota.getLastResult().c_str());
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_ota_install_result_survives_the_next_loop);
    RUN_TEST(test_ota_no_address_means_no_repeated_check);
    RUN_TEST(test_ota_manual_check_still_says_why_it_cannot_run);
    return UNITY_END();
}

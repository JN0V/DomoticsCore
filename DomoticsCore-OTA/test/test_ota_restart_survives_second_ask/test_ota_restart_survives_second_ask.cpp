/**
 * @file test_ota_restart_survives_second_ask.cpp
 * @brief Native test: once a firmware is installed with automatic reboot on
 *        and the restart is waiting its two seconds, neither a second install
 *        nor a periodic check may cancel the restart, move its time, write
 *        the firmware again, or change the page's message.
 *
 * The stub clock (HAL::Platform::setMillisForTest) is moved by the test, and
 * the fake downloader moves it 5 ms, as a real download takes time.
 * HAL::Platform::restartCountForTest counts every restart the code asks for;
 * it is not latched, so each test loops once past the restart time and no more.
 * HAL::OTAUpdate::s_stubBeginCalls counts every update opened for writing.
 */

#include <unity.h>
#include <DomoticsCore/OTA.h>
#include <DomoticsCore/Update_HAL.h>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

namespace {

const char* const GOOD_URL = "http://example.invalid/fw.bin";
const char* const OTHER_GOOD_URL = "http://example.invalid/fw2.bin";
const char* const FAILING_URL = "http://example.invalid/missing.bin";
const char* const REBOOTING = "Update complete - rebooting in 2s";

unsigned int downloadCalls = 0;

// Downloads 8 bytes from GOOD_URL or OTHER_GOOD_URL in 5 ms on the stub
// clock; any other address fails at once, before a byte arrives.
void configure(OTAComponent& ota, uint32_t checkIntervalMs, const char* updateUrl = "") {
    OTAConfig config;
    config.checkIntervalMs = checkIntervalMs;
    config.autoReboot = true;
    config.requireDownloadHash = false;
    config.updateUrl = updateUrl;
    ota.setConfig(config);
    ota.begin();
    ota.setDownloader([](const String& url, size_t& totalSize, OTAComponent::DownloadCallback onChunk) {
        ++downloadCalls;
        if (url != GOOD_URL && url != OTHER_GOOD_URL) {
            return false;
        }
        const uint8_t firmware[8] = {0xE9, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08};
        totalSize = sizeof(firmware);
        HAL::Platform::advanceMillisForTest(5);
        return onChunk(firmware, sizeof(firmware));
    });
}

// Installs from GOOD_URL in one loop and checks the restart is waiting.
// Returns the time the install ended, from which the restart counts 2 s.
unsigned long installFirst(OTAComponent& ota) {
    TEST_ASSERT_TRUE(ota.triggerUpdateFromUrl(GOOD_URL, true));
    ota.loop();
    TEST_ASSERT_EQUAL_MESSAGE(OTAComponent::State::RebootPending, ota.getState(),
                              "precondition: the first install did not succeed");
    TEST_ASSERT_EQUAL_STRING_MESSAGE(REBOOTING, ota.getLastResult().c_str(),
                                     "precondition: the first install did not succeed");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(0, HAL::Platform::restartCountForTest,
                                   "precondition: restarted in the installing loop");
    return HAL::Platform::getMillis();
}

}  // namespace

void setUp() {
    HAL::Platform::setMillisForTest(1000);
    HAL::Platform::resetRestartCountForTest();
    HAL::OTAUpdate::s_stubBeginCalls = 0;
    downloadCalls = 0;
}

void tearDown() {
    HAL::Platform::resetMillisForTest();
    HAL::Platform::resetRestartCountForTest();
}

/*
 * Scenario: a second install does not cancel the restart.
 * Given a firmware just installed, and the restart waiting,
 * When a second install is asked, from an address whose download fails,
 * Then the device restarts once, at the time first set.
 *
 * Clauses:
 * - a firmware just installed, restart waiting: installFirst() asserts
 *   RebootPending, the rebooting-in-2s message and no restart yet (setup).
 * - a second install asked 1 s later, its download failing: triggerUpdateFromUrl
 *   with FAILING_URL, one loop; the fake downloader fails it.
 * - restarts: the count is 1 at 2100 ms after the first install; on the base the
 *   failed download leaves the Error state and the restart never comes (0).
 * - at the time first set: no restart at 1900 ms (not early), one at 2100 ms
 *   (not moved later, as it would be counted from the second ask, 3000 ms).
 * - once: one loop past the time, the count is exactly 1, counted from before
 *   the install, so a restart in an earlier loop makes it more.
 * Cheapest wrong change: ignoring the second ask only when its download fails;
 * the nothing-is-written-twice test fails it.
 */
void test_a_second_install_does_not_cancel_the_restart() {
    OTAComponent ota;
    configure(ota, 0);
    const unsigned long installedAt = installFirst(ota);

    HAL::Platform::setMillisForTest(installedAt + 1000);
    ota.triggerUpdateFromUrl(FAILING_URL, true);
    ota.loop();

    HAL::Platform::setMillisForTest(installedAt + 1900);
    ota.loop();
    TEST_ASSERT_EQUAL_UINT_MESSAGE(0, HAL::Platform::restartCountForTest,
                                   "restarted before the time first set");

    HAL::Platform::setMillisForTest(installedAt + 2100);
    ota.loop();
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::Platform::restartCountForTest,
                                   "the device did not restart once at the time first set");
}

/*
 * Scenario: nothing is written twice.
 * Given a firmware just installed, and the restart waiting,
 * When a second install is asked, from an address that works,
 * Then nothing is downloaded nor written,
 * And the device restarts once, at the time first set.
 *
 * Clauses:
 * - a firmware just installed, restart waiting: installFirst() from GOOD_URL
 *   (setup); the download and update-open counts are asserted 1 after it.
 * - a second install from a working address, 1 s later: triggerUpdateFromUrl
 *   with OTHER_GOOD_URL, another address the fake downloader serves, so a
 *   change that skips only the address just installed still fails; one loop.
 * - nothing downloaded: the fake downloader's call count is still 1.
 * - nothing written: no update opened again, s_stubBeginCalls still 1.
 * - restarts once at the time first set: 0 at 1900 ms, exactly 1 at 2100 ms
 *   after the first install; on the base the second install restamps the
 *   time to 3005 ms, so the count is 0 at 2100 ms.
 * Cheapest wrong change: downloading but not writing; the download count fails.
 */
void test_nothing_is_written_twice() {
    OTAComponent ota;
    configure(ota, 0);
    const unsigned long installedAt = installFirst(ota);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, downloadCalls, "precondition: one download for the first install");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubBeginCalls,
                                   "precondition: one update opened for the first install");

    HAL::Platform::setMillisForTest(installedAt + 1000);
    ota.triggerUpdateFromUrl(OTHER_GOOD_URL, true);
    ota.loop();

    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, downloadCalls, "the second install was downloaded");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubBeginCalls,
                                   "the second install was written");

    HAL::Platform::setMillisForTest(installedAt + 1900);
    ota.loop();
    TEST_ASSERT_EQUAL_UINT_MESSAGE(0, HAL::Platform::restartCountForTest,
                                   "restarted before the time first set");

    HAL::Platform::setMillisForTest(installedAt + 2100);
    ota.loop();
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::Platform::restartCountForTest,
                                   "the device did not restart once at the time first set");
}

/*
 * Scenario: a periodic check leaves the message.
 * Given a firmware just installed, and the restart waiting,
 * When the periodic check falls due,
 * Then the page still says the device is about to restart.
 *
 * Clauses:
 * - a firmware just installed, restart waiting: the default hourly check and no
 *   update address; begin() at 1000 ms sets the check due at 3601000 ms; the
 *   install runs at 3600000 ms and ends 5 ms later; installFirst() asserts it.
 * - the periodic check falls due: the clock moves to 3601000 ms, 995 ms after
 *   the install, before the restart time; one loop runs the check.
 * - the page still says it: getLastResult(), the message the OTA page shows,
 *   equals "Update complete - rebooting in 2s"; on the base the check writes
 *   "No update URL configured" over it.
 * The case with an update address is the next test.
 */
void test_a_periodic_check_leaves_the_message() {
    OTAComponent ota;
    configure(ota, 3600000);
    TEST_ASSERT_TRUE(ota.getConfig().updateUrl.isEmpty());
    TEST_ASSERT_TRUE(ota.getConfig().manifestUrl.isEmpty());

    HAL::Platform::setMillisForTest(3600000);
    installFirst(ota);

    HAL::Platform::setMillisForTest(3601000);
    ota.loop();

    TEST_ASSERT_EQUAL_STRING(REBOOTING, ota.getLastResult().c_str());
}

/*
 * Scenario: a periodic check leaves the message (an update address configured).
 * Given a firmware just installed, and the restart waiting,
 * When the periodic check falls due,
 * Then the page still says the device is about to restart.
 *
 * Clauses:
 * - a firmware just installed, restart waiting: the hourly check with
 *   config.updateUrl = FAILING_URL; begin() at 1000 ms sets the check due at
 *   3601000 ms; the first install goes through triggerUpdateFromUrl(GOOD_URL)
 *   at 3600000 ms; installFirst() asserts it.
 * - the periodic check falls due: the clock moves to 3601000 ms, before the
 *   restart time; one loop runs the check, which would fetch the address.
 * - the page still says it: getLastResult() equals
 *   "Update complete - rebooting in 2s"; on the base the check moves to
 *   Checking, then the failed download writes "Download failed" over it.
 * Cheapest wrong change: keeping the message only when no address is
 *   configured; this test fails it.
 */
void test_a_periodic_check_with_an_address_leaves_the_message() {
    OTAComponent ota;
    configure(ota, 3600000, FAILING_URL);
    TEST_ASSERT_EQUAL_STRING(FAILING_URL, ota.getConfig().updateUrl.c_str());

    HAL::Platform::setMillisForTest(3600000);
    installFirst(ota);

    HAL::Platform::setMillisForTest(3601000);
    ota.loop();

    TEST_ASSERT_EQUAL_STRING(REBOOTING, ota.getLastResult().c_str());
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_a_second_install_does_not_cancel_the_restart);
    RUN_TEST(test_nothing_is_written_twice);
    RUN_TEST(test_a_periodic_check_leaves_the_message);
    RUN_TEST(test_a_periodic_check_with_an_address_leaves_the_message);
    return UNITY_END();
}

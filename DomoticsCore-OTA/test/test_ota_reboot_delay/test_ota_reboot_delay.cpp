/**
 * @file test_ota_reboot_delay.cpp
 * @brief After an install with automatic reboot on, the reboot waits the two
 *        seconds the status promises, then comes exactly once.
 *
 * The stub clock is set before the component is built and moved by the test;
 * the fake downloader moves it 5 ms, as a real download takes time.
 * HAL::Platform::restartCountForTest counts every restart the code asks for.
 */

#include <unity.h>
#include <DomoticsCore/OTA.h>
#include <DomoticsCore/Update_HAL.h>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

namespace {

const char* const FIRMWARE_URL = "http://example.invalid/fw.bin";

void configure(OTAComponent& ota, const String& updateUrl) {
    OTAConfig config;
    config.checkIntervalMs = 0;
    config.autoReboot = true;
    config.requireDownloadHash = false;
    config.updateUrl = updateUrl;
    ota.setConfig(config);
    ota.begin();
    // The download takes 5 ms on the stub clock.
    ota.setDownloader([](const String&, size_t& totalSize, OTAComponent::DownloadCallback onChunk) {
        const uint8_t firmware[8] = {0xE9, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08};
        totalSize = sizeof(firmware);
        HAL::Platform::advanceMillisForTest(5);
        return onChunk(firmware, sizeof(firmware));
    });
}

void assertInstalledAndPending(OTAComponent& ota) {
    TEST_ASSERT_EQUAL_MESSAGE(OTAComponent::State::RebootPending, ota.getState(),
                              "the install did not succeed, so the restart count proves nothing");
    TEST_ASSERT_EQUAL_STRING("Update complete - rebooting in 2s", ota.getLastResult().c_str());
}

}  // namespace

void setUp() {
    HAL::Platform::setMillisForTest(1000);
    HAL::Platform::resetRestartCountForTest();
    HAL::OTAUpdate::s_stubBeginCalls = 0;
    HAL::OTAUpdate::s_stubEndCalls = 0;
    HAL::OTAUpdate::s_stubAbortCalls = 0;
}

void tearDown() {
    HAL::Platform::resetMillisForTest();
    HAL::Platform::resetRestartCountForTest();
}

/*
 * The reboot waits.
 * Given an OTA component with automatic reboot on,
 * When a firmware is installed from an address and the download takes 5 ms,
 * Then no restart happened in the loop that installed it,
 * And no restart happened 1 second later.
 *
 * Clauses:
 * - automatic reboot on: autoReboot = true in configure(), and the state is
 *   RebootPending with its rebooting-in-2s result (assertInstalledAndPending).
 * - installed from an address: triggerUpdateFromUrl, then one loop.
 * - the download takes 5 ms: the fake downloader advances the stub clock 5 ms.
 * - no restart in the installing loop: restart count is 0 right after it.
 * - none 1 second later: the clock moves 1000 ms, one more loop, count still 0.
 * Cheapest wrong change: never restarting at all; the reboot-comes test fails it.
 */
void test_the_reboot_waits_after_an_install_from_an_address() {
    OTAComponent ota;
    configure(ota, String(""));
    TEST_ASSERT_TRUE(ota.triggerUpdateFromUrl(FIRMWARE_URL, true));

    ota.loop();
    TEST_ASSERT_EQUAL_UINT_MESSAGE(0, HAL::Platform::restartCountForTest,
                                   "restarted in the same loop that installed the firmware");
    assertInstalledAndPending(ota);

    HAL::Platform::advanceMillisForTest(1000);
    ota.loop();
    TEST_ASSERT_EQUAL_UINT_MESSAGE(0, HAL::Platform::restartCountForTest,
                                   "restarted 1 second after the install");
}

/*
 * The reboot waits, the same install reached through a check of the
 * configured update address rather than a triggered address.
 * Given an OTA component with automatic reboot on and an update address,
 * When a check installs the firmware from that address and the download takes 5 ms,
 * Then no restart happened in that loop, And none 1 second later.
 *
 * Clauses: as above; the address comes from config.updateUrl and the
 * install from triggerImmediateCheck(true).
 */
void test_the_reboot_waits_after_an_install_from_a_checked_address() {
    OTAComponent ota;
    configure(ota, String(FIRMWARE_URL));
    TEST_ASSERT_TRUE(ota.triggerImmediateCheck(true));

    ota.loop();
    TEST_ASSERT_EQUAL_UINT_MESSAGE(0, HAL::Platform::restartCountForTest,
                                   "restarted in the same loop that installed the firmware");
    assertInstalledAndPending(ota);

    HAL::Platform::advanceMillisForTest(1000);
    ota.loop();
    TEST_ASSERT_EQUAL_UINT_MESSAGE(0, HAL::Platform::restartCountForTest,
                                   "restarted 1 second after the install");
}

/*
 * The reboot comes.
 * Given the same install (automatic reboot on, installed from an address,
 * a 5 ms download),
 * When more than 2 seconds have passed,
 * Then the device restarted exactly once.
 *
 * Clauses:
 * - the same install: configure() and triggerUpdateFromUrl, one loop.
 * - more than 2 seconds: the clock moves 1000 ms then 1100 ms, 2100 ms past
 *   the end of the install, a loop after each; clear of the 2000 ms boundary.
 * - exactly once: the restart count, counted from before the install, is 1,
 *   so a restart in the installing loop or the 1 s loop makes it more.
 * Cheapest wrong change: never restarting; the count is then 0, not 1.
 */
void test_the_reboot_comes_once_after_two_seconds() {
    OTAComponent ota;
    configure(ota, String(""));
    TEST_ASSERT_TRUE(ota.triggerUpdateFromUrl(FIRMWARE_URL, true));

    ota.loop();
    HAL::Platform::advanceMillisForTest(1000);
    ota.loop();
    HAL::Platform::advanceMillisForTest(1100);
    ota.loop();

    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::Platform::restartCountForTest,
                                   "the device did not restart exactly once after 2 seconds");
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_the_reboot_waits_after_an_install_from_an_address);
    RUN_TEST(test_the_reboot_waits_after_an_install_from_a_checked_address);
    RUN_TEST(test_the_reboot_comes_once_after_two_seconds);
    return UNITY_END();
}

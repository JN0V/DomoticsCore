/**
 * @file test_ota_restart_message_outlives_check.cpp
 * @brief Native test: after a firmware is installed by hand (automatic
 *        reboot off) and no update address is configured, the message
 *        asking for the restart must still be there two hours later,
 *        past two hourly automatic checks.
 *
 * The clock is the stub clock (HAL::Platform::setMillisForTest), reset in
 * tearDown so that a failed assertion cannot leave it installed.
 */

#include <unity.h>
#include <DomoticsCore/Core.h>
#include <DomoticsCore/OTA.h>
#include <DomoticsCore/Update_HAL.h>

#include <vector>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

namespace {

const char* const APPLIED = "Update applied. Reboot to finish.";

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

// Scenario: the restart message outlives the hourly check.
// Given a firmware installed with automatic reboot off, no update address,
// When two hours pass,
// Then the status still reads "Update applied. Reboot to finish."
//
// Clauses:
// - no update address: default OTAConfig (hourly check), updateUrl and
//   manifestUrl asserted empty, interval asserted to be the hour (setup).
// - automatic reboot off: cfg.autoReboot = false (setup).
// - a firmware installed: triggerUpdateFromUrl through a fake downloader,
//   one loop; precondition asserted equal to the applied text, so the test
//   is red on its Then, not its setup.
// - two hours pass: the component loops once a second for two hours and
//   one second, so the hourly check comes due twice and every loop runs.
// - still reads, the exact text: getLastResult() compared to the applied
//   text after those two hours. On the base the hourly check writes
//   "No update URL configured" over it.
// Cheapest cheat: writing the applied text again on each loop; it keeps
// the message on the page, which is what the scenario asks.
void test_ota_restart_message_outlives_the_hourly_check() {
    OTAConfig cfg;
    cfg.autoReboot = false;
    OTAComponent ota(cfg);
    TEST_ASSERT_EQUAL_UINT32(3600000, ota.getConfig().checkIntervalMs);
    TEST_ASSERT_TRUE(ota.getConfig().updateUrl.isEmpty());
    TEST_ASSERT_TRUE(ota.getConfig().manifestUrl.isEmpty());

    HAL::Platform::setMillisForTest(1000);
    ota.begin();
    ota.setDownloader(eightByteDownloader());
    TEST_ASSERT_TRUE(ota.triggerUpdateFromUrl("http://example.com/fw.bin"));
    ota.loop();
    TEST_ASSERT_EQUAL_STRING_MESSAGE(APPLIED, ota.getLastResult().c_str(),
        "precondition: the install did not complete");

    // Two hours and one second, a loop each second.
    for (unsigned long elapsed = 0; elapsed < 2UL * 3600000UL + 1000UL; elapsed += 1000UL) {
        HAL::Platform::advanceMillisForTest(1000);
        ota.loop();
    }

    TEST_ASSERT_EQUAL_STRING(APPLIED, ota.getLastResult().c_str());
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_ota_restart_message_outlives_the_hourly_check);
    return UNITY_END();
}

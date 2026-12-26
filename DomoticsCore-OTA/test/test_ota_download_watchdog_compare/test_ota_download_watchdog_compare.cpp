/**
 * @file test_ota_download_watchdog_compare.cpp
 * @brief #516, "Comparison only": a check that downloads the firmware only
 *        to compare it with the running one, slower than the loop watchdog,
 *        feeds it on every piece of bytes and completes as "No update
 *        needed" (the result the component gives such a check today), with
 *        nothing written and no restart.
 */

#include <unity.h>
#include <vector>
#include <DomoticsCore/Platform_HAL.h>
#include <DomoticsCore/OTA.h>
#include <DomoticsCore/Update_HAL.h>
#include <DomoticsCore/InstallRecord_HAL.h>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

namespace {

const char* const URL = "http://example.invalid/slow-fw.bin";
const uint32_t WATCHDOG_SECONDS = 30;
const unsigned long PIECE_DELAY_MS = 10000UL;   // 5 pieces: 50 s, past 30 s
const size_t PIECE = 4;
const size_t PIECES = 5;
const uint8_t FIRMWARE[PIECE * PIECES] = {
    0xE9, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A,
    0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10, 0x11, 0x12, 0x13, 0x14};

unsigned int downloads = 0;
std::vector<uint32_t> feedsPerPiece;

void configure(OTAComponent& ota) {
    OTAConfig config;
    config.updateUrl = URL;
    config.checkIntervalMs = 3600000UL;
    config.autoReboot = true;
    config.requireDownloadHash = false;
    config.requireUploadHash = false;
    ota.setConfig(config);
    ota.begin();
    ota.setDownloader([](const String&, size_t& totalSize, OTAComponent::DownloadCallback onChunk) {
        ++downloads;
        feedsPerPiece.clear();
        totalSize = sizeof(FIRMWARE);
        for (size_t i = 0; i < PIECES; ++i) {
            HAL::Platform::advanceMillisForTest(PIECE_DELAY_MS);
            const uint32_t before = HAL::Platform::loopWatchdogFeedsForTest;
            if (!onChunk(FIRMWARE + i * PIECE, PIECE)) return false;
            feedsPerPiece.push_back(HAL::Platform::loopWatchdogFeedsForTest - before);
        }
        return true;
    });
}

}  // namespace

void setUp() {
    HAL::Platform::setMillisForTest(1000);
    HAL::Platform::resetRestartCountForTest();
    HAL::Platform::resetDiagnosticsForTest();
    HAL::OTAUpdate::s_stubBeginCalls = 0;
    HAL::OTAUpdate::s_stubEndCalls = 0;
    HAL::OTAUpdate::s_stubAbortCalls = 0;
    HAL::OTAUpdate::s_stubBytesWritten = 0;
    HAL::InstallRecord::s_stubUrl = "";
    HAL::InstallRecord::s_stubFingerprint = "";
    downloads = 0;
    feedsPerPiece.clear();
    TEST_ASSERT_TRUE(HAL::Platform::enableLoopWatchdog(WATCHDOG_SECONDS));
}

void tearDown() {
    HAL::Platform::resetMillisForTest();
    HAL::Platform::resetRestartCountForTest();
    HAL::Platform::resetDiagnosticsForTest();
}

void test_slow_comparison_completes_with_the_watchdog_fed() {
    {
        OTAComponent first;
        configure(first);
        TEST_ASSERT_TRUE(first.triggerUpdateFromUrl(URL));
        first.loop();
        TEST_ASSERT_EQUAL_UINT(1, HAL::OTAUpdate::s_stubEndCalls);
    }
    HAL::Platform::resetRestartCountForTest();

    OTAComponent restarted;
    configure(restarted);
    HAL::Platform::advanceMillisForTest(60000UL);
    TEST_ASSERT_TRUE(restarted.triggerImmediateCheck());
    restarted.loop();

    TEST_ASSERT_EQUAL_UINT_MESSAGE(2, downloads, "the check did not download to compare");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubBeginCalls, "the check wrote");
    TEST_ASSERT_EQUAL_UINT(PIECES, feedsPerPiece.size());
    for (size_t i = 0; i < feedsPerPiece.size(); ++i) {
        TEST_ASSERT_GREATER_OR_EQUAL_UINT32_MESSAGE(1, feedsPerPiece[i], "a piece of the comparison did not feed the loop watchdog");
    }
    TEST_ASSERT_EQUAL(OTAComponent::State::Idle, restarted.getState());
    TEST_ASSERT_EQUAL_STRING("No update needed", restarted.getLastResult().c_str());
    TEST_ASSERT_EQUAL_UINT(WATCHDOG_SECONDS, HAL::Platform::loopWatchdogSecondsForTest);
    TEST_ASSERT_EQUAL_UINT(0, HAL::Platform::restartCountForTest);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_slow_comparison_completes_with_the_watchdog_fed);
    return UNITY_END();
}

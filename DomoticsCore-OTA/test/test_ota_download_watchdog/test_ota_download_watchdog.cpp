/**
 * @file test_ota_download_watchdog.cpp
 * @brief Native tests: a download from an address runs inside loop(), so
 *        the loop watchdog must be fed while its bytes arrive, for an
 *        install and for a check that only compares the firmware served
 *        with the one running. A download where no byte comes stays
 *        guarded by the watchdog, as today.
 *
 * The loop watchdog is the stub's: HAL::Platform::enableLoopWatchdog()
 * arms it, as SystemComponent does on a board, and each
 * HAL::Platform::feedLoopWatchdog() is counted in loopWatchdogFeedsForTest.
 * A download "longer than the watchdog" is a fake downloader that sends
 * its pieces 10 s of stub clock apart, past the 30 s delay in all; it
 * records the feeds each piece brought. On a board, a piece that brings
 * no feed lets the watchdog's delay run on from the last one.
 *
 * HAL::Platform::yield() does not feed the loop watchdog (on a board it
 * does not): a precondition checks it, so a feed counted during a piece
 * comes from the download path calling feedLoopWatchdog(), not from a
 * stub whose yield() was made to count one.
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

const char* const UPDATE_URL = "http://example.invalid/slow-fw.bin";
const char* const APPLIED = "Update applied. Reboot to finish.";
const uint32_t WATCHDOG_SECONDS = 30;
const unsigned long PIECE_DELAY_MS = 10000UL;   // five pieces: 50 s, past the 30 s watchdog
const unsigned long HOUR = 3600000UL;
const unsigned long MINUTE = 60000UL;

const size_t PIECE = 4;
const size_t PIECES = 5;
const uint8_t FIRMWARE[PIECE * PIECES] = {
    0xE9, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A,
    0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10, 0x11, 0x12, 0x13, 0x14};

// What the fake downloader does: send every piece, or send the first
// piece then stall (empty reads, no byte) and give up.
bool stallAfterFirstPiece = false;
unsigned int downloadCalls = 0;
// Feeds counted during each piece with bytes, in the last download.
std::vector<uint32_t> feedsPerPiece;
// During the stall: feeds counted, and the watchdog's delay seen.
uint32_t feedsDuringStall = 0;
uint32_t watchdogSecondsDuringStall = 0;

// Precondition: yield() alone feeds no loop watchdog, so a feed counted
// during a piece can only come from feedLoopWatchdog() in the download.
void assertYieldDoesNotFeedTheWatchdog() {
    const uint32_t before = HAL::Platform::loopWatchdogFeedsForTest;
    HAL::Platform::yield();
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(before, HAL::Platform::loopWatchdogFeedsForTest,
                                     "precondition: yield() does not feed the loop watchdog");
}

void configure(OTAComponent& ota, bool autoReboot) {
    OTAConfig config;
    config.updateUrl = UPDATE_URL;
    config.checkIntervalMs = HOUR;
    config.autoReboot = autoReboot;
    config.requireDownloadHash = false;
    config.requireUploadHash = false;
    ota.setConfig(config);
    ota.begin();
    ota.setDownloader([](const String&, size_t& totalSize, OTAComponent::DownloadCallback onChunk) {
        ++downloadCalls;
        feedsPerPiece.clear();
        totalSize = sizeof(FIRMWARE);
        for (size_t i = 0; i < PIECES; ++i) {
            HAL::Platform::advanceMillisForTest(PIECE_DELAY_MS);
            const uint32_t before = HAL::Platform::loopWatchdogFeedsForTest;
            if (!onChunk(FIRMWARE + i * PIECE, PIECE)) return false;
            feedsPerPiece.push_back(HAL::Platform::loopWatchdogFeedsForTest - before);
            if (stallAfterFirstPiece) {
                const uint32_t stallStart = HAL::Platform::loopWatchdogFeedsForTest;
                for (int wait = 0; wait < 5; ++wait) {
                    HAL::Platform::advanceMillisForTest(PIECE_DELAY_MS);
                    if (!onChunk(FIRMWARE, 0)) break;
                }
                feedsDuringStall = HAL::Platform::loopWatchdogFeedsForTest - stallStart;
                watchdogSecondsDuringStall = HAL::Platform::loopWatchdogSecondsForTest;
                return false;   // the read timed out
            }
        }
        return true;
    });
}

void assertEveryPieceFedTheWatchdog() {
    TEST_ASSERT_EQUAL_UINT_MESSAGE(PIECES, feedsPerPiece.size(), "precondition: not every piece was sent");
    assertYieldDoesNotFeedTheWatchdog();
    for (size_t i = 0; i < feedsPerPiece.size(); ++i) {
        char message[64];
        snprintf(message, sizeof(message), "piece %u of the download did not feed the loop watchdog",
                 static_cast<unsigned>(i + 1));
        TEST_ASSERT_GREATER_OR_EQUAL_UINT32_MESSAGE(1, feedsPerPiece[i], message);
    }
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
    stallAfterFirstPiece = false;
    downloadCalls = 0;
    feedsPerPiece.clear();
    feedsDuringStall = 0;
    watchdogSecondsDuringStall = 0;
    TEST_ASSERT_TRUE_MESSAGE(HAL::Platform::enableLoopWatchdog(WATCHDOG_SECONDS),
                             "precondition: the loop watchdog did not arm");
    assertYieldDoesNotFeedTheWatchdog();
}

void tearDown() {
    HAL::Platform::resetMillisForTest();
    HAL::Platform::resetRestartCountForTest();
    HAL::Platform::resetDiagnosticsForTest();
}

// Scenario: Slow download.
// Given a firmware whose download takes longer than the loop watchdog,
// When its bytes keep coming,
// Then the install completes with no restart before its end.
//
// Clauses:
// - longer than the loop watchdog: the watchdog armed at 30 s, the
//   download five pieces 10 s apart (50 s).
// - its bytes keep coming: each piece carries 4 bytes.
// - no restart before its end: every piece fed the loop watchdog
//   (feedsPerPiece each >= 1; 0 on the base, where only yield() runs),
//   with yield() itself checked to feed nothing (precondition), and no
//   restart asked (restartCountForTest 0, automatic reboot off).
// - the install completes: all 20 bytes written, committed once
//   (s_stubEndCalls 1), the page says the update applied.
// Cheapest cheats: feeding once before or after the download (every
// piece but one then counts 0 feeds); making the stub's yield() feed
// (the yield precondition fails).
void test_ota_slow_install_feeds_the_loop_watchdog_while_bytes_arrive() {
    OTAComponent ota;
    configure(ota, false);

    TEST_ASSERT_TRUE(ota.triggerUpdateFromUrl(UPDATE_URL));
    ota.loop();

    TEST_ASSERT_EQUAL_UINT(1, downloadCalls);
    assertEveryPieceFedTheWatchdog();
    TEST_ASSERT_EQUAL_UINT(sizeof(FIRMWARE), HAL::OTAUpdate::s_stubBytesWritten);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubEndCalls, "the install was not committed");
    TEST_ASSERT_EQUAL_STRING(APPLIED, ota.getLastResult().c_str());
    TEST_ASSERT_EQUAL_UINT(0, HAL::Platform::restartCountForTest);
}

// Scenario: Comparison only.
// Given a check that downloads the firmware only to compare it with the
// running one,
// When it takes longer than the loop watchdog,
// Then it completes too.
//
// Clauses:
// - only to compare: a first boot installs the firmware from the update
//   address, automatic reboot on (its record kept: precondition); the
//   device boots again (a new component, same settings), the address
//   still serves that firmware, and a check not forced runs.
// - longer than the loop watchdog: five pieces 10 s apart, watchdog 30 s.
// - it is a comparison: nothing written (s_stubBeginCalls still 1),
//   one more download.
// - no restart before its end: every piece of the comparison fed the
//   loop watchdog (feedsPerPiece each >= 1; 0 on the base), with
//   yield() itself checked to feed nothing (precondition).
// - completes: the check ends back in state Idle with the result the
//   component already gives a comparison that finds the same firmware,
//   "No update needed" (the text the install record's tests pin).
// Cheapest cheats: feeding in the install's download alone (this
// download's pieces then count 0 feeds); making the stub's yield()
// feed (the yield precondition fails).
void test_ota_slow_comparison_feeds_the_loop_watchdog_while_bytes_arrive() {
    {
        OTAComponent first;
        configure(first, true);
        TEST_ASSERT_TRUE(first.triggerUpdateFromUrl(UPDATE_URL));
        first.loop();
        TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubEndCalls, "precondition: the first install was not committed");
        TEST_ASSERT_EQUAL_STRING_MESSAGE(UPDATE_URL, HAL::InstallRecord::s_stubUrl.c_str(),
                                         "precondition: the install was not recorded");
    }

    OTAComponent restarted;
    configure(restarted, true);
    HAL::Platform::advanceMillisForTest(MINUTE);
    TEST_ASSERT_TRUE(restarted.triggerImmediateCheck());
    restarted.loop();

    TEST_ASSERT_EQUAL_UINT_MESSAGE(2, downloadCalls, "the check did not download to compare");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubBeginCalls, "precondition: the check wrote, it did not only compare");
    assertEveryPieceFedTheWatchdog();
    TEST_ASSERT_EQUAL(OTAComponent::State::Idle, restarted.getState());
    TEST_ASSERT_EQUAL_STRING("No update needed", restarted.getLastResult().c_str());
    TEST_ASSERT_EQUAL_UINT(0, HAL::Platform::restartCountForTest);
}

// Scenario: Download stuck (kept as today).
// Given a server that stops sending in the middle,
// When no byte comes for longer than the watchdog's delay,
// Then the device is still protected and restarts, as today.
//
// Clauses:
// - stops in the middle: one 4-byte piece of 20 announced, then five
//   empty reads 10 s apart (50 s, past the 30 s delay), then the read
//   gives up.
// - still protected: during the stall no feed at all
//   (feedsDuringStall 0), and the watchdog still armed at its 30 s
//   (neither disarmed nor lengthened), during the stall and after.
// - restarts: on a board the unfed watchdog restarts the device; here
//   nothing feeds it, and the download is not installed (state Error,
//   nothing committed, the update aborted).
// Cheapest cheat it refuses: feeding on every call of the piece
// callback, empty ones too, or raising the watchdog's delay during a
// download.
void test_ota_stuck_download_does_not_feed_the_loop_watchdog() {
    stallAfterFirstPiece = true;
    OTAComponent ota;
    configure(ota, false);

    TEST_ASSERT_TRUE(ota.triggerUpdateFromUrl(UPDATE_URL));
    ota.loop();

    TEST_ASSERT_EQUAL_UINT(1, downloadCalls);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, feedsDuringStall, "the loop watchdog was fed while no byte came");
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(WATCHDOG_SECONDS, watchdogSecondsDuringStall,
                                     "the loop watchdog was not armed at its delay during the stall");
    TEST_ASSERT_EQUAL_UINT32(WATCHDOG_SECONDS, HAL::Platform::loopWatchdogSecondsForTest);
    TEST_ASSERT_EQUAL(OTAComponent::State::Error, ota.getState());
    TEST_ASSERT_EQUAL_UINT(0, HAL::OTAUpdate::s_stubEndCalls);
    TEST_ASSERT_EQUAL_UINT(1, HAL::OTAUpdate::s_stubAbortCalls);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_ota_slow_install_feeds_the_loop_watchdog_while_bytes_arrive);
    RUN_TEST(test_ota_slow_comparison_feeds_the_loop_watchdog_while_bytes_arrive);
    RUN_TEST(test_ota_stuck_download_does_not_feed_the_loop_watchdog);
    return UNITY_END();
}

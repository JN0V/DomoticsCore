/**
 * @file test_ota_restart_pending_other_asks.cpp
 * @brief #423, the doors beside the second install from an address: while an
 *        installed firmware waits its restart, a check asked by hand and an
 *        upload must not cancel the restart, move its time, write again or
 *        change the page's message.
 */

#include <unity.h>
#include <DomoticsCore/OTA.h>
#include <DomoticsCore/Update_HAL.h>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

namespace {

const char* const GOOD_URL = "http://example.invalid/fw.bin";
const char* const FAILING_URL = "http://example.invalid/missing.bin";
const char* const REBOOTING = "Update complete - rebooting in 2s";

unsigned int downloadCalls = 0;

void configure(OTAComponent& ota, const char* updateUrl) {
    OTAConfig config;
    config.checkIntervalMs = 0;
    config.autoReboot = true;
    config.requireDownloadHash = false;
    config.requireUploadHash = false;
    config.updateUrl = updateUrl;
    ota.setConfig(config);
    ota.begin();
    ota.setDownloader([](const String& url, size_t& totalSize, OTAComponent::DownloadCallback onChunk) {
        ++downloadCalls;
        if (url != GOOD_URL) return false;
        const uint8_t firmware[8] = {0xE9, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08};
        totalSize = sizeof(firmware);
        HAL::Platform::advanceMillisForTest(5);
        return onChunk(firmware, sizeof(firmware));
    });
}

unsigned long installFirst(OTAComponent& ota) {
    TEST_ASSERT_TRUE(ota.triggerUpdateFromUrl(GOOD_URL, true));
    ota.loop();
    TEST_ASSERT_EQUAL(OTAComponent::State::RebootPending, ota.getState());
    TEST_ASSERT_EQUAL_STRING(REBOOTING, ota.getLastResult().c_str());
    return HAL::Platform::getMillis();
}

void assertRestartsOnceAtFirstTime(OTAComponent& ota, unsigned long installedAt) {
    HAL::Platform::setMillisForTest(installedAt + 1900);
    ota.loop();
    TEST_ASSERT_EQUAL_UINT_MESSAGE(0, HAL::Platform::restartCountForTest, "restarted early");
    HAL::Platform::setMillisForTest(installedAt + 2100);
    ota.loop();
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::Platform::restartCountForTest,
                                   "the device did not restart once at the time first set");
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

// A check asked by hand, its update address failing, leaves the restart and the message.
void test_a_hand_check_does_not_cancel_the_restart() {
    OTAComponent ota;
    configure(ota, FAILING_URL);
    const unsigned long installedAt = installFirst(ota);

    HAL::Platform::setMillisForTest(installedAt + 1000);
    ota.triggerImmediateCheck(true);
    ota.loop();

    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, downloadCalls, "the check downloaded");
    TEST_ASSERT_EQUAL_STRING(REBOOTING, ota.getLastResult().c_str());
    assertRestartsOnceAtFirstTime(ota, installedAt);
}

// An upload is refused before it opens an update, and the restart stays.
void test_an_upload_does_not_cancel_the_restart() {
    OTAComponent ota;
    configure(ota, "");
    const unsigned long installedAt = installFirst(ota);

    HAL::Platform::setMillisForTest(installedAt + 1000);
    TEST_ASSERT_FALSE_MESSAGE(ota.beginUpload(16), "an upload was opened over the waiting restart");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubBeginCalls, "the upload opened an update");
    TEST_ASSERT_EQUAL_STRING("Restart pending", ota.getLastError().c_str());
    TEST_ASSERT_EQUAL_STRING(REBOOTING, ota.getLastResult().c_str());
    assertRestartsOnceAtFirstTime(ota, installedAt);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_a_hand_check_does_not_cancel_the_restart);
    RUN_TEST(test_an_upload_does_not_cancel_the_restart);
    return UNITY_END();
}

/**
 * @file test_ota_millis_wrap_reschedule.cpp
 * @brief Native tests: a check scheduled again near the wrap of the
 *        millisecond counter (after a check, or by a changed interval)
 *        keeps its interval, as one scheduled by begin() does
 *        (test_ota_millis_wrap_check).
 *
 * Checks are counted by a fake downloader that fails each one.
 */

#include <unity.h>
#include <climits>
#include <DomoticsCore/Core.h>
#include <DomoticsCore/OTA.h>
#include <DomoticsCore/Update_HAL.h>
#include <DomoticsCore/InstallRecord_HAL.h>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

namespace {

const unsigned long HOUR = 3600000UL;
const unsigned long MINUTE = 60000UL;

unsigned int checks = 0;

OTAConfig updateAddressEvery(uint32_t intervalMs) {
    OTAConfig config;
    config.updateUrl = "http://example.invalid/fw.bin";
    config.checkIntervalMs = intervalMs;
    config.autoReboot = false;
    config.requireDownloadHash = false;
    config.requireUploadHash = false;
    return config;
}

void beginCounting(OTAComponent& ota) {
    ota.setDownloader([](const String&, size_t&, OTAComponent::DownloadCallback) {
        ++checks;
        return false;
    });
    ota.begin();
}

void loopEvery(OTAComponent& ota, unsigned long stepMs, unsigned int times) {
    for (unsigned int i = 0; i < times; ++i) {
        HAL::Platform::advanceMillisForTest(stepMs);
        ota.loop();
    }
}

}  // namespace

void setUp() {
    checks = 0;
    HAL::OTAUpdate::s_stubBeginCalls = 0;
    HAL::InstallRecord::s_stubUrl = "";
    HAL::InstallRecord::s_stubFingerprint = "";
    HAL::InstallRecord::s_stubCannotKeep = false;
    HAL::InstallRecord::s_stubCapacity = 0;
}

void tearDown() {
    HAL::Platform::resetMillisForTest();
}

// A check run two minutes before the wrap schedules the next one an hour
// later, not on every loop until the counter wraps.
void test_ota_wrap_next_check_after_a_check_near_the_wrap() {
    HAL::Platform::setMillisForTest(ULONG_MAX - HOUR - 2 * MINUTE);
    OTAComponent ota(updateAddressEvery(HOUR));
    beginCounting(ota);

    loopEvery(ota, MINUTE, 60);  // the clock now two minutes before the wrap
    TEST_ASSERT_EQUAL_UINT(1, checks);

    loopEvery(ota, 10, 5);
    loopEvery(ota, MINUTE, 59);  // across the wrap, short of the hour
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, checks,
        "a check near the wrap was followed by another before the hour");

    loopEvery(ota, MINUTE, 2);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(2, checks,
        "an hour after a check near the wrap, the device did not check exactly once more");
}

// An interval changed one minute before the wrap counts from then.
void test_ota_wrap_changed_interval_near_the_wrap() {
    HAL::Platform::setMillisForTest(1000);
    OTAComponent ota(updateAddressEvery(2 * HOUR));
    beginCounting(ota);

    HAL::Platform::setMillisForTest(ULONG_MAX - MINUTE);
    ota.setConfig(updateAddressEvery(HOUR));
    // The check due from begin() fell long ago; the change moved it.
    loopEvery(ota, 10, 5);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(0, checks,
        "an interval changed near the wrap made the device check at once");

    loopEvery(ota, MINUTE, 61);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, checks,
        "an hour after an interval changed near the wrap, the device did not check exactly once");
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_ota_wrap_next_check_after_a_check_near_the_wrap);
    RUN_TEST(test_ota_wrap_changed_interval_near_the_wrap);
    return UNITY_END();
}

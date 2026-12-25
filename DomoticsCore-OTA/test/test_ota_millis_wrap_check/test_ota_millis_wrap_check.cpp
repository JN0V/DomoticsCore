/**
 * @file test_ota_millis_wrap_check.cpp
 * @brief Native tests: the periodic check of the update address keeps its
 *        interval across the wrap of the millisecond counter.
 *
 * The due time was kept as getMillis() + interval. One minute before the
 * counter wraps, that sum overflows to a small value, already passed, so
 * every loop ran a check (and every check moved the due time to another
 * passed value) until the counter itself wrapped, up to an hour later.
 *
 * Checks are counted by a fake downloader given to setDownloader(): with
 * an update address and no manifest, each check downloads once. The
 * downloader fails, so no firmware is installed and nothing but the
 * check's own schedule decides when the next one runs.
 *
 * The clock is the stub clock (HAL::Platform::setMillisForTest), reset in
 * tearDown so that a failed assertion cannot leave it installed.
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

const char* const UPDATE_URL = "http://example.invalid/fw.bin";
const unsigned long HOUR = 3600000UL;
const unsigned long MINUTE = 60000UL;
const unsigned long ONE_MINUTE_BEFORE_WRAP = ULONG_MAX - 60000UL;

unsigned int checks = 0;

// A component with an update address and the given interval, its
// downloader counting each check and failing it, begun at the time the
// stub clock reads now.
void beginWithUpdateAddress(OTAComponent& ota) {
    ota.setDownloader([](const String&, size_t&, OTAComponent::DownloadCallback) {
        ++checks;
        return false;
    });
    ota.begin();
}

OTAConfig updateAddressEvery(uint32_t intervalMs) {
    OTAConfig config;
    config.updateUrl = UPDATE_URL;
    config.checkIntervalMs = intervalMs;
    config.autoReboot = false;
    config.requireDownloadHash = false;
    config.requireUploadHash = false;
    return config;
}

// Loops once a minute for the given number of minutes.
void loopEachMinute(OTAComponent& ota, unsigned int minutes) {
    for (unsigned int i = 0; i < minutes; ++i) {
        HAL::Platform::advanceMillisForTest(MINUTE);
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

// Scenario: Near the wrap.
// Given an update address, a one-hour interval and a counter one minute
//   before its wrap,
// When the loop runs five times in 50 ms,
// Then the device makes no check.
//
// Clauses:
// - an update address: config.updateUrl set, so a due check downloads.
// - a one-hour interval: checkIntervalMs = 3600000, asserted.
// - one minute before the wrap: the stub clock at ULONG_MAX - 60000 when
//   begin() runs.
// - five loops in 50 ms: five loop() calls, the clock advanced 10 ms
//   before each.
// - no check: the downloader's count is 0 (5 on the base).
// Cheapest cheat: never checking at all; "Across the wrap" then fails.
void test_ota_wrap_no_check_near_the_wrap() {
    HAL::Platform::setMillisForTest(ONE_MINUTE_BEFORE_WRAP);
    OTAComponent ota(updateAddressEvery(HOUR));
    TEST_ASSERT_EQUAL_UINT32(HOUR, ota.getConfig().checkIntervalMs);
    beginWithUpdateAddress(ota);

    for (int i = 0; i < 5; ++i) {
        HAL::Platform::advanceMillisForTest(10);
        ota.loop();
    }

    TEST_ASSERT_EQUAL_UINT_MESSAGE(0, checks,
        "the device checked within 50 ms of starting, one minute before the wrap");
}

// Scenario: Across the wrap.
// Given the same start (an update address, a one-hour interval, the
//   counter one minute before its wrap),
// When one hour has passed,
// Then the device has made exactly one check.
//
// Clauses:
// - the same start: as above, begin() at ULONG_MAX - 60000.
// - one hour has passed: a loop each minute; the counter wraps after the
//   first minute. Read after 61 minutes, so a fix comparing with > or
//   >= passes alike.
// - before the hour, none: 0 after 59 minutes (the interval is an hour).
// - exactly one: the count is 1 after the hour, neither 0 (a fix that
//   never checks after the wrap) nor more (the base checks every loop).
// Cheapest cheat: one check scheduled at a fixed time; "Far from the
// wrap" and its own one-hour reading make it hard to fake.
void test_ota_wrap_one_check_across_the_wrap() {
    HAL::Platform::setMillisForTest(ONE_MINUTE_BEFORE_WRAP);
    OTAComponent ota(updateAddressEvery(HOUR));
    beginWithUpdateAddress(ota);

    loopEachMinute(ota, 59);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(0, checks,
        "the device checked before its one-hour interval, across the wrap");

    loopEachMinute(ota, 2);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, checks,
        "one hour after starting near the wrap, the device did not check exactly once");
}

// Scenario: Far from the wrap.
// Given a device just started,
// When one hour passes,
// Then it checks once, as today.
// Kept as today: a guard, green on the base.
//
// Clauses:
// - just started: begin() with the stub clock at 1000 ms, an update
//   address and the one-hour interval.
// - one hour passes: a loop each minute for 61 minutes.
// - checks once: the count is exactly 1.
// Cheapest cheat: none cheaper than the right schedule.
void test_ota_wrap_one_check_far_from_the_wrap() {
    HAL::Platform::setMillisForTest(1000);
    OTAComponent ota(updateAddressEvery(HOUR));
    beginWithUpdateAddress(ota);

    loopEachMinute(ota, 61);

    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, checks,
        "one hour after starting, the device did not check exactly once");
}

// Scenario: Checks switched off.
// Given a check interval of 0,
// When any time passes,
// Then the device never checks by itself, as today.
// Kept as today: a guard, green on the base.
//
// Clauses:
// - interval 0, with an update address: checkIntervalMs = 0, updateUrl
//   set, so only the switch keeps the check from running.
// - any time: 24 hours from a start at 1000 ms, then 2 hours from a start
//   one minute before the wrap (a fix's elapsed-time arithmetic must not
//   turn 0 into "always due").
// - never checks: the count is 0 after each.
// Cheapest cheat: never checking at all; the other scenarios fail.
void test_ota_wrap_checks_switched_off() {
    HAL::Platform::setMillisForTest(1000);
    OTAComponent ota(updateAddressEvery(0));
    beginWithUpdateAddress(ota);
    loopEachMinute(ota, 24 * 60);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(0, checks,
        "with the interval at 0, the device checked by itself within 24 hours");

    HAL::Platform::setMillisForTest(ONE_MINUTE_BEFORE_WRAP);
    OTAComponent nearWrap(updateAddressEvery(0));
    beginWithUpdateAddress(nearWrap);
    for (int i = 0; i < 5; ++i) {
        HAL::Platform::advanceMillisForTest(10);
        nearWrap.loop();
    }
    loopEachMinute(nearWrap, 120);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(0, checks,
        "with the interval at 0, the device checked by itself across the wrap");
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_ota_wrap_no_check_near_the_wrap);
    RUN_TEST(test_ota_wrap_one_check_across_the_wrap);
    RUN_TEST(test_ota_wrap_one_check_far_from_the_wrap);
    RUN_TEST(test_ota_wrap_checks_switched_off);
    return UNITY_END();
}

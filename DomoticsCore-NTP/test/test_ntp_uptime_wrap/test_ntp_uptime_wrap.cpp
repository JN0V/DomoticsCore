// NTP's formatted uptime past the wrap of a board's 32-bit millis().
//
// A board plays here as the folded test does: the stub clock is set to the true
// time cut to 32 bits, and Core::loop() runs every 6 hours of device time, so
// the loop runs many times between two readings 49 days apart. The NTP component
// is built when the device starts, its clock at 0. Time only moves forward: the
// tests run in the order main() gives.

#include <unity.h>
#include <DomoticsCore/Core.h>
#include <DomoticsCore/NTP.h>
#include <algorithm>
#include <string>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

namespace {

constexpr uint64_t kMinuteMs = 60000ULL;
constexpr uint64_t kDayMs = 86400000ULL;
constexpr uint64_t kStepMs = 6ULL * 3600000ULL;
uint64_t deviceMs = 0;          // the device's true time since its start
Core* uptimeCore = nullptr;     // the device's loop, never restarted
NTPComponent* ntp = nullptr;    // built at the device's start

// The board's clock: millis() is 32 bits, so it reads the true time cut to 32 bits.
void boardClockAt(uint64_t ms) {
    HAL::Platform::setMillisForTest((unsigned long)(uint32_t)ms);
}

// Runs the device, without a restart, until targetMs of its time.
void liveUntil(uint64_t targetMs) {
    if (!uptimeCore) {
        boardClockAt(0);
        ntp = new NTPComponent();
        uptimeCore = new Core();
        TEST_ASSERT_TRUE(uptimeCore->begin());
    }
    while (deviceMs < targetMs) {
        deviceMs = std::min(deviceMs + kStepMs, targetMs);
        boardClockAt(deviceMs);
        uptimeCore->loop();
    }
}

}  // namespace

void setUp(void) {}
void tearDown(void) {}

// Before the first wrap.
// Given a device started 10 minutes ago, When NTP's formatted uptime is read,
// Then it says 10 minutes, as today.
// Clauses: the value -> exact "10m 0s".
// Cheapest cheat: none; a guard, green today and green after.
void test_ntp_uptime_ten_minutes_after_start(void) {
    liveUntil(10 * kMinuteMs);
    TEST_ASSERT_EQUAL_STRING("10m 0s", ntp->getFormattedUptime().c_str());
}

// NTP's uptime.
// Given the same device, When 50 days have passed (one wrap),
// Then NTP's formatted uptime starts with `50d`.
// Clauses: the days counted past the wrap -> prefix "50d " (the folded clock,
// subtracted from the boot reading, gives a wrong count of days).
// Cheapest cheat: reading the 64-bit host clock; the stub clock is folded to
// 32 bits, so that cheat fails as a board would.
void test_ntp_uptime_after_fifty_days(void) {
    liveUntil(50 * kDayMs);
    const std::string up = ntp->getFormattedUptime().c_str();
    TEST_ASSERT_TRUE_MESSAGE(up.rfind("50d ", 0) == 0, up.c_str());
}

// Two wraps.
// Given the same device, When 100 days have passed (two wraps),
// Then NTP's formatted uptime says 100 days.
// Clauses: the second wrap counted too -> prefix "100d ".
// Cheapest cheat: one fixed wrap added; it reads 50d here and fails.
void test_ntp_uptime_after_two_wraps(void) {
    liveUntil(100 * kDayMs);
    const std::string up = ntp->getFormattedUptime().c_str();
    TEST_ASSERT_TRUE_MESSAGE(up.rfind("100d ", 0) == 0, up.c_str());
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_ntp_uptime_ten_minutes_after_start);
    RUN_TEST(test_ntp_uptime_after_fifty_days);
    RUN_TEST(test_ntp_uptime_after_two_wraps);
    return UNITY_END();
}

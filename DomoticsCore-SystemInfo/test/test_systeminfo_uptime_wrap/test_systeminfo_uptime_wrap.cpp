// SystemInfo's uptime past the wrap of a board's 32-bit millis().
//
// A board plays here as the folded test does: the stub clock is set to the true
// time cut to 32 bits, and Core::loop() runs every 6 hours of device time, so
// the loop runs many times between two readings 49 days apart. Time only moves
// forward: the tests run in the order main() gives.

#include <unity.h>
#include <DomoticsCore/Core.h>
#include <DomoticsCore/SystemInfo.h>
#include <algorithm>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

namespace {

constexpr uint64_t kMinuteMs = 60000ULL;
constexpr uint64_t kDayMs = 86400000ULL;
constexpr uint64_t kStepMs = 6ULL * 3600000ULL;
uint64_t deviceMs = 0;          // the device's true time since its start
Core* uptimeCore = nullptr;     // the device's loop, never restarted

// The board's clock: millis() is 32 bits, so it reads the true time cut to 32 bits.
void boardClockAt(uint64_t ms) {
    HAL::Platform::setMillisForTest((unsigned long)(uint32_t)ms);
}

// Runs the device, without a restart, until targetMs of its time.
void liveUntil(uint64_t targetMs) {
    if (!uptimeCore) {
        boardClockAt(0);
        uptimeCore = new Core();
        TEST_ASSERT_TRUE(uptimeCore->begin());
    }
    while (deviceMs < targetMs) {
        deviceMs = std::min(deviceMs + kStepMs, targetMs);
        boardClockAt(deviceMs);
        uptimeCore->loop();
    }
}

// SystemInfo's uptime in seconds, as its metrics give it once refreshed.
uint32_t metricsUptime(SystemInfoComponent& sysinfo) {
    sysinfo.forceUpdateMetrics();
    return sysinfo.getMetrics().uptime;
}

}  // namespace

void setUp(void) {}
void tearDown(void) {}

// Before the first wrap.
// Given a device started 10 minutes ago, When SystemInfo's uptime is read,
// Then it says 10 minutes (600 s), as today.
// Clauses: the value -> exactly 600.
// Cheapest cheat: none; a guard, green today and green after.
void test_systeminfo_uptime_ten_minutes_after_start(void) {
    liveUntil(10 * kMinuteMs);
    SystemInfoComponent sysinfo;
    TEST_ASSERT_EQUAL_UINT32(600u, metricsUptime(sysinfo));
}

// Device metrics, and Two wraps for SystemInfo.
// Given the same device (its loop run without a restart),
// When 49, 50, 100 and 120 days have passed,
// Then the SystemInfo uptime is 49, 50, 100 and 120 days, never less than before.
// Clauses: before the wrap -> 49 days exact; one wrap -> 50 days exact (the
// folded clock reads 6h 57m); two wraps -> 100 days exact; the third reading
// past a second wrap -> 120 days exact; never less -> each reading checked
// not below the one before it.
// Cheapest cheat: one fixed wrap added; 100 and 120 days then read 50 days short.
void test_systeminfo_uptime_counts_on_across_the_wraps(void) {
    SystemInfoComponent sysinfo;
    const uint32_t days[] = {49, 50, 100, 120};
    uint32_t before = 0;
    for (uint32_t d : days) {
        liveUntil(d * kDayMs);
        const uint32_t up = metricsUptime(sysinfo);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(d * 86400u, up, "the uptime is the days passed, in seconds");
        TEST_ASSERT_GREATER_OR_EQUAL_UINT32_MESSAGE(before, up, "never less than the time before");
        before = up;
    }
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_systeminfo_uptime_ten_minutes_after_start);
    RUN_TEST(test_systeminfo_uptime_counts_on_across_the_wraps);
    return UNITY_END();
}

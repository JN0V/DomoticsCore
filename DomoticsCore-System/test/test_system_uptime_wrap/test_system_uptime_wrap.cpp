// The console's `status` uptime (System's status text) past the wrap of a
// board's 32-bit millis() (#547).
//
// A board plays here as the issue's folded test does: the stub clock is set to
// the true time cut to 32 bits, and System::loop() runs every 6 hours of device
// time. Time only moves forward: the tests run in the order main() gives.

#include <unity.h>
#include <DomoticsCore/System.h>
#include <algorithm>
#include <cstdlib>
#include <string>

using namespace DomoticsCore;

namespace {

constexpr uint64_t kMinuteMs = 60000ULL;
constexpr uint64_t kDayMs = 86400000ULL;
constexpr uint64_t kStepMs = 6ULL * 3600000ULL;
uint64_t deviceMs = 0;
System* sys = nullptr;
HAL::WiFiClient* person = nullptr;

void boardClockAt(uint64_t ms) {
    HAL::Platform::setMillisForTest((unsigned long)(uint32_t)ms);
}

void liveUntil(uint64_t targetMs) {
    if (!sys) {
        boardClockAt(0);
        sys = new System(SystemConfig::minimal());
        TEST_ASSERT_TRUE(sys->begin());
    }
    while (deviceMs < targetMs) {
        deviceMs = std::min(deviceMs + kStepMs, targetMs);
        boardClockAt(deviceMs);
        sys->loop();
    }
}

// The seconds on the `status` command's uptime line, as a person reads them.
unsigned long typedStatusUptime() {
    if (!person) {
        person = new HAL::WiFiClient(sys->getConsole()->getServer()->simulateClient(true, 7));
        sys->loop();
    }
    person->clearWriteBuffer();
    person->simulateIncomingData("status\n");
    sys->loop();
    const std::string out = person->getWriteBufferAsString();
    TEST_ASSERT_TRUE_MESSAGE(out.find("System Status:") != std::string::npos, out.c_str());
    const size_t at = out.find("Uptime: ");
    TEST_ASSERT_TRUE_MESSAGE(at != std::string::npos, out.c_str());
    return std::strtoul(out.c_str() + at + 8, nullptr, 10);
}

}  // namespace

void setUp(void) {}
void tearDown(void) {}

void test_status_uptime_ten_minutes_after_start(void) {
    liveUntil(10 * kMinuteMs);
    TEST_ASSERT_EQUAL_UINT32(600u, (uint32_t)typedStatusUptime());
}

void test_status_uptime_on_day_fifty(void) {
    liveUntil(50 * kDayMs);
    const unsigned long up = typedStatusUptime();
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(4320000u, (uint32_t)up);
    TEST_ASSERT_LESS_THAN_UINT32(4320000u + 86400u, (uint32_t)up);
}

void test_status_uptime_after_two_wraps(void) {
    liveUntil(100 * kDayMs);
    const unsigned long up = typedStatusUptime();
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(8640000u, (uint32_t)up);
    TEST_ASSERT_LESS_THAN_UINT32(8640000u + 86400u, (uint32_t)up);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_status_uptime_ten_minutes_after_start);
    RUN_TEST(test_status_uptime_on_day_fifty);
    RUN_TEST(test_status_uptime_after_two_wraps);
    return UNITY_END();
}

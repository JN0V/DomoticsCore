// The console's `info` uptime past the wrap of a board's 32-bit millis().
//
// A board plays here as the folded test does: the stub clock is set to the true
// time cut to 32 bits, and Core::loop() (the console's loop included) runs every
// 6 hours of device time, so the loop runs many times between two readings 49
// days apart. One telnet client stays connected and types `info`. Time only moves
// forward: the tests run in the order main() gives.

#include <unity.h>
#include <DomoticsCore/Core.h>
#include <DomoticsCore/RemoteConsole.h>
#include <algorithm>
#include <cstdlib>
#include <string>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

namespace {

constexpr uint64_t kMinuteMs = 60000ULL;
constexpr uint64_t kDayMs = 86400000ULL;
constexpr uint64_t kStepMs = 6ULL * 3600000ULL;
uint64_t deviceMs = 0;                      // the device's true time since its start
Core* uptimeCore = nullptr;                 // the device's loop, never restarted
RemoteConsoleComponent* console = nullptr;
HAL::WiFiClient* person = nullptr;          // the person's telnet session

// The board's clock: millis() is 32 bits, so it reads the true time cut to 32 bits.
void boardClockAt(uint64_t ms) {
    HAL::Platform::setMillisForTest((unsigned long)(uint32_t)ms);
}

// Runs the device, without a restart, until targetMs of its time.
void liveUntil(uint64_t targetMs) {
    if (!uptimeCore) {
        boardClockAt(0);
        HAL::setCanOpenServerForTest(true);
        RemoteConsoleConfig config;
        config.enabled = true;
        config.requireAuth = false;
        auto owned = std::make_unique<RemoteConsoleComponent>(config);
        console = owned.get();
        uptimeCore = new Core();
        uptimeCore->addComponent(std::move(owned));
        TEST_ASSERT_TRUE(uptimeCore->begin());
    }
    while (deviceMs < targetMs) {
        deviceMs = std::min(deviceMs + kStepMs, targetMs);
        boardClockAt(deviceMs);
        uptimeCore->loop();
    }
}

// The seconds on the `info` command's uptime line, as the person reads them.
unsigned long typedInfoUptime() {
    if (!person) {
        person = new HAL::WiFiClient(console->getServer()->simulateClient(true, 42));
        uptimeCore->loop();
    }
    person->clearWriteBuffer();
    person->simulateIncomingData("info\n");
    uptimeCore->loop();
    const std::string out = person->getWriteBufferAsString();
    const size_t at = out.find("Uptime: ");
    TEST_ASSERT_TRUE_MESSAGE(at != std::string::npos, out.c_str());
    return std::strtoul(out.c_str() + at + 8, nullptr, 10);
}

}  // namespace

void setUp(void) {}
void tearDown(void) {}

// Before the first wrap.
// Given a device started 10 minutes ago, When a person types `info`,
// Then the uptime line says 10 minutes (600 s), as today.
// Clauses: the value -> exactly 600.
// Cheapest cheat: none; a guard, green today and green after.
void test_console_info_uptime_ten_minutes_after_start(void) {
    liveUntil(10 * kMinuteMs);
    TEST_ASSERT_EQUAL_UINT32(600u, (uint32_t)typedInfoUptime());
}

// Console.
// Given the same device, When a person types `info` in the remote console on
// day 50 (one wrap: the folded clock reads 25 032 s),
// Then the uptime line says 4 320 000 s or more.
// Clauses: the line read where the person reads it -> the client's output;
// the bound -> at least 4 320 000.
// Cheapest cheat: reading the 64-bit host clock; the stub clock is folded to
// 32 bits, so that cheat fails as a board would.
void test_console_info_uptime_on_day_fifty(void) {
    liveUntil(50 * kDayMs);
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(4320000u, (uint32_t)typedInfoUptime());
}

// Two wraps.
// Given the same device, When a person types `info` on day 100 (two wraps),
// Then the uptime line says 100 days.
// Clauses: the second wrap counted -> at least 8 640 000 s; 100 days, not
// 101 -> below 8 726 400 s.
// Cheapest cheat: one fixed wrap added; it reads 50 days here and fails.
void test_console_info_uptime_after_two_wraps(void) {
    liveUntil(100 * kDayMs);
    const unsigned long up = typedInfoUptime();
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(8640000u, (uint32_t)up);
    TEST_ASSERT_LESS_THAN_UINT32(8640000u + 86400u, (uint32_t)up);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_console_info_uptime_ten_minutes_after_start);
    RUN_TEST(test_console_info_uptime_on_day_fifty);
    RUN_TEST(test_console_info_uptime_after_two_wraps);
    return UNITY_END();
}

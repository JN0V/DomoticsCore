// Uptime (#547): the device's uptime past the wrap of a board's 32-bit millis().
//
// A board plays here as the issue's folded test does: the stub clock is set to
// the true time cut to 32 bits. Core::loop() notes the clock at each pass.

#include <unity.h>
#include <DomoticsCore/Core.h>
#include <DomoticsCore/Uptime.h>
#include <algorithm>

using namespace DomoticsCore;

namespace {

constexpr uint64_t kMinuteMs = 60000ULL;
constexpr uint64_t kDayMs = 86400000ULL;
constexpr uint64_t kStepMs = 6ULL * 3600000ULL;

void boardClockAt(uint64_t ms) {
    HAL::Platform::setMillisForTest((unsigned long)(uint32_t)ms);
}

}  // namespace

void setUp(void) {
    HAL::Platform::setMillisForTest(0);
    Uptime::resetForTest();
}
void tearDown(void) {
    HAL::Platform::resetMillisForTest();
    Uptime::resetForTest();
}

void test_ten_minutes_reads_ten_minutes(void) {
    boardClockAt(10 * kMinuteMs);
    TEST_ASSERT_EQUAL_UINT32(600u, Uptime::seconds());
    TEST_ASSERT_TRUE(Uptime::ms() == 10 * kMinuteMs);
}

void test_reading_alone_counts_a_wrap(void) {
    boardClockAt(49 * kDayMs);
    TEST_ASSERT_EQUAL_UINT32(49u * 86400u, Uptime::seconds());
    boardClockAt(50 * kDayMs);   // the folded clock reads 6h 57m 12s
    TEST_ASSERT_EQUAL_UINT32(50u * 86400u, Uptime::seconds());
}

void test_the_core_loop_counts_the_wraps(void) {
    Core core;
    TEST_ASSERT_TRUE(core.begin());
    uint64_t device = 0;
    uint32_t before = 0;
    const uint32_t days[] = {49, 50, 100, 120, 200};
    for (uint32_t d : days) {
        while (device < d * kDayMs) {   // the loop alone notes the clock
            device = std::min(device + kStepMs, (uint64_t)d * kDayMs);
            boardClockAt(device);
            core.loop();
        }
        const uint32_t up = Uptime::seconds();
        TEST_ASSERT_EQUAL_UINT32(d * 86400u, up);
        TEST_ASSERT_GREATER_OR_EQUAL_UINT32(before, up);
        before = up;
    }
}

// The host's clock is 64 bits wide: a reading past 2^32 is narrowed, as a board's.
void test_the_host_clock_is_narrowed_to_32_bits(void) {
    HAL::Platform::setMillisForTest((unsigned long)0xFFFFFFF0UL);
    TEST_ASSERT_TRUE(Uptime::ms() == 0xFFFFFFF0ULL);
    if (sizeof(unsigned long) > 4) {
        HAL::Platform::setMillisForTest((unsigned long)(0x100000005ULL));
        TEST_ASSERT_TRUE(Uptime::ms() == 0x100000005ULL);   // one wrap, not 2^32 counted twice
        HAL::Platform::setMillisForTest((unsigned long)(0x100000009ULL));
        TEST_ASSERT_TRUE(Uptime::ms() == 0x100000009ULL);
    }
}

void test_note_millis_counts_each_wrap(void) {
    TEST_ASSERT_TRUE(Uptime::noteMillis(4000000000u) == 4000000000ULL);
    TEST_ASSERT_TRUE(Uptime::noteMillis(10u) == (1ULL << 32) + 10u);
    TEST_ASSERT_TRUE(Uptime::noteMillis(4000000000u) == (1ULL << 32) + 4000000000ULL);
    TEST_ASSERT_TRUE(Uptime::noteMillis(20u) == (2ULL << 32) + 20u);
    TEST_ASSERT_TRUE(Uptime::noteMillis(20u) == (2ULL << 32) + 20u);   // same reading: no wrap
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_ten_minutes_reads_ten_minutes);
    RUN_TEST(test_reading_alone_counts_a_wrap);
    RUN_TEST(test_the_core_loop_counts_the_wraps);
    RUN_TEST(test_the_host_clock_is_narrowed_to_32_bits);
    RUN_TEST(test_note_millis_counts_each_wrap);
    return UNITY_END();
}

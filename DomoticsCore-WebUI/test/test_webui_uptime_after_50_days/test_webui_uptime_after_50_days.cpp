// The uptime in the page header after the board's 32-bit clock wrapped (#547).
// The issue's own test, with the 100-day reading beside it.
#include <unity.h>
#include <cstdio>
#include <cstring>
#include <DomoticsCore/Core.h>
#include <DomoticsCore/WebUI.h>
using namespace DomoticsCore;
using namespace DomoticsCore::Components;

void setUp() {}
void tearDown() { HAL::Platform::resetMillisForTest(); }

static const uint64_t DAY = 86400000ULL;
// What a board's millis() holds after `ms` of uptime: 32 bits, wrapping at 49.7 days.
static unsigned long boardMillis(uint64_t ms) { return (unsigned long)(uint32_t)ms; }

void test_the_header_uptime_keeps_climbing_past_49_days() {
    HAL::Platform::setMillisForTest(0);
    WebUIComponent webui;
    HAL::Platform::setMillisForTest(boardMillis(49 * DAY));
    printf("day 49: %s\n", webui.getWebUIData("webui_uptime").c_str());
    HAL::Platform::setMillisForTest(boardMillis(50 * DAY));
    const String at50 = webui.getWebUIData("webui_uptime");
    printf("day 50: %s\n", at50.c_str());
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(at50.c_str(), "50d"), "the header says 50 days");
    // Day 99, then day 100: the second wrap.
    HAL::Platform::setMillisForTest(boardMillis(99 * DAY));
    webui.getWebUIData("webui_uptime");
    HAL::Platform::setMillisForTest(boardMillis(100 * DAY));
    const String at100 = webui.getWebUIData("webui_uptime");
    printf("day 100: %s\n", at100.c_str());
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(at100.c_str(), "\"100d 0h 0m 0s\""), at100.c_str());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_the_header_uptime_keeps_climbing_past_49_days);
    return UNITY_END();
}

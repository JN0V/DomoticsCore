/**
 * @file test_webui_ap_event.cpp
 * @brief issue #180 (magic string "wifi/ap/enabled" in WebUI.h): the WebUI closes its connections when the AP-disabled event is
 * published on the shared topic (Events::EVENT_WIFI_AP_ENABLED).
 */

#include <unity.h>

#include <DomoticsCore/ComponentRegistry.h>
#include <DomoticsCore/Events.h>
#include <DomoticsCore/WebUI.h>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

namespace {

struct Fixture {
    ComponentRegistry registry;
    AsyncEventSource* sse = nullptr;

    Fixture() {
        HAL::setCanOpenServerForTest(true);
        TEST_ASSERT_TRUE(registry.registerComponent(std::unique_ptr<IComponent>(new WebUIComponent())));
        TEST_ASSERT_EQUAL(ComponentStatus::Success, registry.initializeAll());
        for (auto* h : AsyncWebServer::last()->handlers) {
            if (auto* s = dynamic_cast<AsyncEventSource*>(h)) sse = s;
        }
        TEST_ASSERT_NOT_NULL_MESSAGE(sse, "no event source: the WebUI did not enable SSE");
    }

    void publishAp(bool enabled) {
        registry.getEventBus().publish(Events::EVENT_WIFI_AP_ENABLED, enabled);
        registry.getEventBus().poll();
    }
};

}  // namespace

void setUp() {}
void tearDown() {}

void test_the_topic_is_the_one_wifi_publishes() {
    TEST_ASSERT_EQUAL_STRING("wifi/ap/enabled", Events::EVENT_WIFI_AP_ENABLED);
}

void test_ap_disabled_closes_the_connections() {
    Fixture f;
    f.sse->connectClient();
    TEST_ASSERT_EQUAL_UINT32(1, (uint32_t)f.sse->count());
    f.publishAp(false);
    TEST_ASSERT_EQUAL_UINT32(0, (uint32_t)f.sse->count());
}

void test_ap_enabled_keeps_the_connections() {
    Fixture f;
    f.sse->connectClient();
    f.publishAp(true);
    TEST_ASSERT_EQUAL_UINT32(1, (uint32_t)f.sse->count());
}

// ============================================================================
// The uptime in the page header, past the wrap of a board's 32-bit millis().
//
// These tests live in this suite because the env's test_filter already lists it.
// A board plays here as the folded test does: the stub clock is set to the true
// time cut to 32 bits, and Core::loop() runs every 6 hours of device time, so
// the loop runs many times between two readings 49 days apart. Time only moves
// forward: the tests run in the order main() gives, ten minutes, 50 days, 100 days.
// ============================================================================
#include <DomoticsCore/Core.h>
#include <ArduinoJson.h>
#include <algorithm>
#include <string>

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

// The uptime text the page header shows, read from the WebUI's own context.
std::string pageUptime() {
    WebUIComponent webui;
    JsonDocument doc;
    TEST_ASSERT_TRUE(deserializeJson(doc, webui.getWebUIData("webui_uptime").c_str()) == DeserializationError::Ok);
    const char* up = doc["uptime"] | "";
    return std::string(up);
}

}  // namespace

// Before the first wrap.
// Given a device started 10 minutes ago (its clock at 0 when it started),
// When the page header's uptime is read,
// Then it says 10 minutes, as today.
// Clauses: the value 10 minutes, and nothing more -> exact "10m 0s".
// Cheapest cheat: none; a guard, green today and green after.
void test_page_header_uptime_ten_minutes_after_start() {
    liveUntil(10 * kMinuteMs);
    TEST_ASSERT_EQUAL_STRING("10m 0s", pageUptime().c_str());
}

// Page header.
// Given a device whose loop has run without a restart,
// When 50 days have passed (the 32-bit clock has wrapped once, it reads 6h 57m),
// Then the uptime in the page header starts with `50d`.
// Clauses: the days counted past the wrap -> prefix "50d " (not "0d", not "500d");
// the loop running between readings -> liveUntil's 6-hour passes.
// Cheapest cheat: a header reading the 64-bit host clock; the stub clock is
// folded to 32 bits, so the host behaves as the board and that cheat fails.
void test_page_header_uptime_after_fifty_days() {
    liveUntil(50 * kDayMs);
    const std::string up = pageUptime();
    TEST_ASSERT_TRUE_MESSAGE(up.rfind("50d ", 0) == 0, up.c_str());
}

// Two wraps.
// Given the same device, When 100 days have passed (two wraps),
// Then the page header's uptime says 100 days.
// Clauses: the second wrap counted too -> prefix "100d " (one wrap counted gives 50d).
// Cheapest cheat: adding one fixed wrap; it reads 50d here and fails.
void test_page_header_uptime_after_two_wraps() {
    liveUntil(100 * kDayMs);
    const std::string up = pageUptime();
    TEST_ASSERT_TRUE_MESSAGE(up.rfind("100d ", 0) == 0, up.c_str());
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_the_topic_is_the_one_wifi_publishes);
    RUN_TEST(test_ap_disabled_closes_the_connections);
    RUN_TEST(test_ap_enabled_keeps_the_connections);
    RUN_TEST(test_page_header_uptime_ten_minutes_after_start);
    RUN_TEST(test_page_header_uptime_after_fifty_days);
    RUN_TEST(test_page_header_uptime_after_two_wraps);
    return UNITY_END();
}

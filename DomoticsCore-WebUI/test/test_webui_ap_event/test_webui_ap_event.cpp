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

// issue #591: the access point goes off with a page open. The page's stream
// closes without the source's close(), which in the library reads the page it
// has just freed, and a page connects again afterwards.
void test_ap_disabled_with_a_page_open_reads_no_freed_page() {
    Fixture f;
    f.sse->connectClient();
    f.publishAp(false);
    TEST_ASSERT_EQUAL_UINT32(0, (uint32_t)f.sse->count());
    TEST_ASSERT_FALSE_MESSAGE(f.sse->closeReadFreedClient,
                              "closed through the source's close(): the library reads a freed page");
    f.publishAp(true);
    f.sse->connectClient();
    TEST_ASSERT_EQUAL_UINT32(1, (uint32_t)f.sse->count());
    f.publishAp(false);
    TEST_ASSERT_EQUAL_UINT32(0, (uint32_t)f.sse->count());
    TEST_ASSERT_FALSE(f.sse->closeReadFreedClient);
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

// ============================================================================
// SSE events one at a time: an event leaves only once every page has
// acknowledged the one before, so two events never share a page's queue
// (where an ESP32's lwIP task can interleave them on the wire).
//
// These tests live in this suite because the env's test_filter already lists
// it, and it is the WebUI's SSE suite. They run after the uptime tests and
// only move the stub clock forward from where those left it.
//
// The mock's pages: connectClient() returns the page the source keeps;
// a page with autoAcknowledge = false holds each event it gets
// (packetsWaiting() counts them) until acknowledge() frees the oldest;
// disconnectClient() closes a page as the library does, through the
// source's disconnect callback. A page holding more than one event is a
// page whose events may reach the browser cut and mixed.
// ============================================================================

namespace {

unsigned long sseClock = 0;

// The device's uptime clock, started well past wherever earlier tests left it.
void sseClockStart() {
    sseClock = HAL::Platform::getMillis() + 1000000UL;
    HAL::Platform::setMillisForTest(sseClock);
}

void sseAdvance(unsigned long ms) {
    sseClock += ms;
    HAL::Platform::setMillisForTest(sseClock);
}

// A started WebUI with its default config (5 s interval) and its event source.
struct SseFixture {
    WebUIComponent webui;
    AsyncEventSource* sse = nullptr;

    SseFixture() {
        HAL::setCanOpenServerForTest(true);
        TEST_ASSERT_EQUAL(ComponentStatus::Success, webui.begin());
        for (auto* h : AsyncWebServer::last()->handlers) {
            if (auto* s = dynamic_cast<AsyncEventSource*>(h)) sse = s;
        }
        TEST_ASSERT_NOT_NULL_MESSAGE(sse, "no event source: the WebUI did not enable SSE");
    }

    uint32_t sent() const { return (uint32_t)sse->events.size(); }
};

// A page that holds each event until the test acknowledges it.
AsyncEventSourceClient* holdingPage(AsyncEventSource* sse) {
    AsyncEventSourceClient* page = sse->connectClient();
    TEST_ASSERT_NOT_NULL(page);
    page->autoAcknowledge = false;
    return page;
}

// A context whose value a test changes; it reports a change until it is read.
class SseValueProvider : public CachingWebUIProvider {
protected:
    void buildContexts(std::vector<WebUIContext>& contexts) override {
        contexts.push_back(WebUIContext::dashboard("sse_value", "Value"));
    }
public:
    int value = 1;
    int lastRead = 0;
    String getWebUIName() const override { return "SseValue"; }
    String getWebUIVersion() const override { return "1.0.0"; }
    String handleWebUIRequest(const String&, const String&, const String&,
                              const std::map<String, String>&) override { return "{}"; }
    String getWebUIData(const String& contextId) override {
        if (contextId != "sse_value") return "{}";
        lastRead = value;
        char body[24];
        snprintf(body, sizeof(body), "{\"v\":%d}", value);
        return String(body);
    }
    bool hasDataChanged(const String& contextId) override {
        return contextId == "sse_value" && value != lastRead;
    }
};

}  // namespace

// One at a time.
// Given a page that has not yet acknowledged the last event,
// When the next update is due,
// Then the device sends nothing until the page has acknowledged it.
// Clauses:
// - Given, a page holding the last event -> holdingPage, and the first loop's
//   event checked held (packetsWaiting 1).
// - When, the update due -> the clock moved 30 s, six intervals, loop each second.
// - Then, nothing sent -> sse->events stays at 1 through every loop.
// - Then, until acknowledged -> after acknowledge(), the next loop sends the
//   update (2 events), and the page holds that one alone.
// Cheapest cheat: never send again; the post-acknowledgement count fails it.
// Sending on time as today fails the count during the wait.
void test_sse_waits_for_the_page_acknowledgement() {
    SseFixture f;
    sseClockStart();
    AsyncEventSourceClient* page = holdingPage(f.sse);
    f.webui.loop();
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(1, f.sent(), "the first update was not sent");
    TEST_ASSERT_EQUAL_UINT32(1, (uint32_t)page->packetsWaiting());

    for (int i = 0; i < 30; ++i) {
        sseAdvance(1000);
        f.webui.loop();
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(1, f.sent(), "an update was sent before the page acknowledged");
    }

    page->acknowledge();
    f.webui.loop();
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(2, f.sent(), "the due update was not sent once acknowledged");
    TEST_ASSERT_EQUAL_UINT32(1, (uint32_t)page->packetsWaiting());
    HAL::Platform::resetMillisForTest();
}

// Nothing lost.
// Given a value that changed during that wait,
// When the page acknowledges,
// Then the update sent at the next loop pass carries the new value.
// Clauses:
// - Given, the wait -> a held page, the update due while it holds (6 s, loop).
// - Given, the value changed during it -> v from 1 to 2 after the first event.
// - When, the acknowledgement -> acknowledge(), no clock move.
// - Then, at the next loop pass -> one loop() and the event count goes to 2.
// - Then, the new value -> that event holds "sse_value":{"v":2}.
// Cheapest cheat: building the update during the wait and dropping it (the
// change then reads as already sent); the event then lacks v 2 and fails.
void test_sse_update_after_the_wait_carries_the_new_value() {
    SseFixture f;
    SseValueProvider provider;
    f.webui.registerProvider(&provider);
    sseClockStart();
    AsyncEventSourceClient* page = holdingPage(f.sse);
    f.webui.loop();
    TEST_ASSERT_EQUAL_UINT32(1, f.sent());
    TEST_ASSERT_TRUE_MESSAGE(f.sse->events.back().message.indexOf("\"sse_value\":{\"v\":1}") >= 0,
                             f.sse->events.back().message.c_str());

    provider.value = 2;
    sseAdvance(6000);
    f.webui.loop();
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(1, f.sent(), "an update was sent before the page acknowledged");

    page->acknowledge();
    f.webui.loop();
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(2, f.sent(), "no update at the loop pass after the acknowledgement");
    TEST_ASSERT_TRUE_MESSAGE(f.sse->events.back().message.indexOf("\"sse_value\":{\"v\":2}") >= 0,
                             f.sse->events.back().message.c_str());
    HAL::Platform::resetMillisForTest();
}

// Notices too.
// Given a page that still holds an event,
// When the WiFi network changes and a component's layout changes,
// Then the page gets each of the two notices once, whole, after it has acknowledged.
// Clauses:
// - Given, a held event -> a broadcast the page holds (packetsWaiting 1).
// - When, both notices -> notifyWiFiNetworkChanged() and broadcastSchemaChange().
// - Then, after the acknowledgement -> loops while held send nothing (1 event).
// - Then, each once -> exactly one {"type":"wifi_network_changed"} and one
//   {"type":"schema_changed"} among the events, three in all.
// - Then, whole -> the page never holds more than one event after any loop,
//   and each notice is the exact message.
// Cheapest cheat: sending each notice at once, as today; the wait fails it.
// Sending both in one pass fails the one-held check.
void test_sse_notices_wait_and_arrive_once_each() {
    AsyncWebServer server(80);
    WebUI::WebSocketHandler handler{WebUIConfig()};
    handler.begin(&server);
    AsyncEventSource* sse = nullptr;
    for (auto* h : server.handlers) {
        if (auto* s = dynamic_cast<AsyncEventSource*>(h)) sse = s;
    }
    TEST_ASSERT_NOT_NULL_MESSAGE(sse, "no event source: the handler did not enable SSE");
    sseClockStart();
    AsyncEventSourceClient* page = holdingPage(sse);
    handler.broadcast(String("{\"held\":1}"));
    TEST_ASSERT_EQUAL_UINT32(1, (uint32_t)page->packetsWaiting());

    handler.notifyWiFiNetworkChanged();
    handler.broadcastSchemaChange("Toggle");
    for (int i = 0; i < 3; ++i) {
        sseAdvance(100);
        handler.loop();
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(1, (uint32_t)sse->events.size(),
                                         "a notice was sent before the page acknowledged");
    }

    for (int i = 0; i < 4; ++i) {
        if (page->packetsWaiting() > 0) page->acknowledge();
        sseAdvance(100);
        handler.loop();
        TEST_ASSERT_TRUE_MESSAGE(page->packetsWaiting() <= 1, "two events in the page's queue at once");
    }

    int wifi = 0, schema = 0;
    for (const auto& e : sse->events) {
        if (e.message == "{\"type\":\"wifi_network_changed\"}") ++wifi;
        if (e.message == "{\"type\":\"schema_changed\"}") ++schema;
    }
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, wifi, "the WiFi notice did not arrive exactly once");
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, schema, "the layout notice did not arrive exactly once");
    TEST_ASSERT_EQUAL_UINT32(3, (uint32_t)sse->events.size());
    HAL::Platform::resetMillisForTest();
}

// One round of the two-pages scenario, the slow page connected first or last.
static void twoPagesRound(bool slowConnectedFirst) {
    SseFixture f;
    sseClockStart();
    AsyncEventSourceClient* first = holdingPage(f.sse);
    AsyncEventSourceClient* second = holdingPage(f.sse);
    AsyncEventSourceClient* slow = slowConnectedFirst ? first : second;
    AsyncEventSourceClient* quick = slowConnectedFirst ? second : first;
    f.webui.loop();
    TEST_ASSERT_EQUAL_UINT32(1, f.sent());
    TEST_ASSERT_EQUAL_UINT32(1, (uint32_t)quick->packetsWaiting());
    TEST_ASSERT_EQUAL_UINT32(1, (uint32_t)slow->packetsWaiting());
    quick->acknowledge();

    sseAdvance(6000);
    f.webui.loop();
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(1, f.sent(),
        slowConnectedFirst ? "an update was sent while the first page connected had not acknowledged"
                           : "an update was sent while the last page connected had not acknowledged");

    slow->acknowledge();
    f.webui.loop();
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(2, f.sent(), "the update was not sent once both acknowledged");
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(1, (uint32_t)quick->packetsWaiting(), "the quick page did not get it alone");
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(1, (uint32_t)slow->packetsWaiting(), "the slow page did not get it alone");
    HAL::Platform::resetMillisForTest();
}

// Two pages.
// Given two pages, one of which has not acknowledged,
// When an update is due,
// Then it waits, and both pages then get it whole.
// Clauses:
// - Given, two pages -> two holding pages; one acknowledged -> the quick one
//   acknowledges. Run twice: the slow page connected last, then connected
//   first, so every slot is watched, not one.
// - When, due -> clock moved 6 s, loop.
// - Then, it waits -> still 1 event while the slow page holds, in each order.
// - Then, both get it -> after the slow page acknowledges, one loop sends it
//   (2 events) and each page holds it: packetsWaiting 1 for each.
// - Then, whole -> neither page holds two events.
// Cheapest cheat: watching only the first or only the last page connected;
// one of the two rounds sends while the slow page holds, and fails.
void test_sse_two_pages_wait_for_the_slower_one() {
    twoPagesRound(false);
    twoPagesRound(true);
}

// A page that left.
// Given two pages, one of which closed without acknowledging,
// When the next update is due,
// Then the page that stayed gets it.
// Clauses:
// - Given, two pages, the one that stays acknowledged, the other holding ->
//   checked waiting (1 event after 6 s) before it closes.
// - Given, closed without acknowledging -> disconnectClient() on the holder.
// - When, due -> clock moved one interval, loop.
// - Then, the stayer gets it -> 2 events, and the stayer holds it (packetsWaiting 1).
// Cheapest cheat: forgetting a page only on its acknowledgement; the closed
// page then holds every update forever and the count fails.
void test_sse_a_page_that_left_holds_nobody() {
    SseFixture f;
    sseClockStart();
    AsyncEventSourceClient* stays = holdingPage(f.sse);
    AsyncEventSourceClient* leaves = holdingPage(f.sse);
    f.webui.loop();
    TEST_ASSERT_EQUAL_UINT32(1, f.sent());
    stays->acknowledge();
    sseAdvance(6000);
    f.webui.loop();
    TEST_ASSERT_EQUAL_UINT32(1, f.sent());

    f.sse->disconnectClient(leaves);
    sseAdvance(5000);
    f.webui.loop();
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(2, f.sent(), "the page that stayed did not get the update");
    TEST_ASSERT_EQUAL_UINT32(1, (uint32_t)stays->packetsWaiting());
    HAL::Platform::resetMillisForTest();
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_the_topic_is_the_one_wifi_publishes);
    RUN_TEST(test_ap_disabled_closes_the_connections);
    RUN_TEST(test_ap_disabled_with_a_page_open_reads_no_freed_page);
    RUN_TEST(test_ap_enabled_keeps_the_connections);
    RUN_TEST(test_page_header_uptime_ten_minutes_after_start);
    RUN_TEST(test_page_header_uptime_after_fifty_days);
    RUN_TEST(test_page_header_uptime_after_two_wraps);
    RUN_TEST(test_sse_waits_for_the_page_acknowledgement);
    RUN_TEST(test_sse_update_after_the_wait_carries_the_new_value);
    RUN_TEST(test_sse_notices_wait_and_arrive_once_each);
    RUN_TEST(test_sse_two_pages_wait_for_the_slower_one);
    RUN_TEST(test_sse_a_page_that_left_holds_nobody);
    return UNITY_END();
}

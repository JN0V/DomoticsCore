/**
 * @file test_system_telemetry_topics.cpp
 * @brief The two diagnostic topics built from the MQTT client id: a `#` or
 * a `+` in the id becomes `_`, and the topic Home Assistant is told to read
 * is the one the device publishes to.
 *
 * This suite builds System without MQTT and Home Assistant (see this
 * component's platformio.ini), so the publisher is driven as System drives
 * it at connect: setupTelemetry() calls configure() with the client id and
 * gives it the MQTT sink, the connect event calls publishCrash(), each loop
 * calls tick(); registerTelemetryEntities() announces telemetryTopic() and
 * crashTopic() as each entity's state topic. Here the sink is a scripted
 * one that writes down the topic each publish went to.
 */

#include <unity.h>
#include <cstring>
#include <string>
#include <vector>
#include <DomoticsCore/System.h>
#include <DomoticsCore/SystemTelemetry.h>

using namespace DomoticsCore;
using SystemHelpers::SystemTelemetry;
using SystemHelpers::TelemetrySample;
using SystemHelpers::CrashSummary;

namespace {

/// Every topic a publish was handed, in order.
struct TopicLog {
    std::vector<std::string> topics;
    SystemTelemetry::Sink fn() {
        return [this](const char* t, const char*, size_t, bool, bool) {
            topics.push_back(t ? t : "");
            return true;
        };
    }
};

TelemetrySample healthySample() {
    TelemetrySample s;
    s.heap = 41216; s.largest = 20480; s.trough = 38400; s.uptimeS = 60; s.bootCount = 7;
    s.hasRssi = true; s.rssi = -61; s.buildId = 0x1a2b3c4du;
    return s;
}

/// What the connect does with this id: configure as setupTelemetry does,
/// the crash publish of the connect event, then the first due tick.
/// Returns configure()'s answer; setupTelemetry stops with its warning on false.
bool connectWith(SystemTelemetry& t, TopicLog& log, const char* clientId) {
    const bool ok = t.configure(clientId, 60, 4096);
    t.setSink(log.fn());
    t.publishCrash(CrashSummary{});
    t.tick(60000, healthySample());
    return ok;
}

}  // namespace

void setUp(void) {}
void tearDown(void) {}

// Hash in the name.
// Given the client id `Tank #2`,
// When MQTT connects,
// Then the diagnostics are announced and published on `Tank _2/telemetry`
// and `Tank _2/crash`.
//
// Clauses:
// - the client id `Tank #2` (Given): configure() called with it, as
//   setupTelemetry() does with the MQTT client id.
// - not turned off (Then): configure() answers true (on false setupTelemetry
//   gives no sink and nothing is announced) and the publisher is enabled.
// - announced on `Tank _2/telemetry` and `Tank _2/crash` (Then):
//   telemetryTopic() and crashTopic(), the strings registerTelemetryEntities()
//   gives Home Assistant, compared exactly.
// - published there (Then): the connect's crash publish went to exactly
//   `Tank _2/crash`, the tick to exactly `Tank _2/telemetry`, two publishes.
// - each `#` becomes `_`, the rest kept (Then): the exact strings keep the
//   space and the `2`.
// Cheapest wrong change: dropping the wildcard check only; the topics then
// read `Tank #2/...` and the exact comparisons fail.
void test_a_hash_in_the_client_id_becomes_an_underscore_in_both_topics(void) {
    SystemTelemetry t;
    TopicLog log;
    TEST_ASSERT_TRUE_MESSAGE(connectWith(t, log, "Tank #2"), "the client id `Tank #2` turned the telemetry off");
    TEST_ASSERT_TRUE(t.enabled());
    TEST_ASSERT_EQUAL_STRING("Tank _2/telemetry", t.telemetryTopic());
    TEST_ASSERT_EQUAL_STRING("Tank _2/crash", t.crashTopic());
    TEST_ASSERT_EQUAL_size_t(2, log.topics.size());
    TEST_ASSERT_EQUAL_STRING("Tank _2/crash", log.topics[0].c_str());
    TEST_ASSERT_EQUAL_STRING("Tank _2/telemetry", log.topics[1].c_str());
}

// Plus in the name.
// Given the client id `Level +`,
// When MQTT connects,
// Then the topics are `Level _/telemetry` and `Level _/crash`.
//
// Clauses:
// - the client id `Level +` (Given): configure() called with it.
// - not turned off (Then): configure() answers true, enabled.
// - the topics (Then): telemetryTopic() and crashTopic() exactly, and the
//   crash publish and the tick sent to exactly those.
// Cheapest wrong change: replacing only `#`; `Level +/...` fails here.
void test_a_plus_in_the_client_id_becomes_an_underscore_in_both_topics(void) {
    SystemTelemetry t;
    TopicLog log;
    TEST_ASSERT_TRUE_MESSAGE(connectWith(t, log, "Level +"), "the client id `Level +` turned the telemetry off");
    TEST_ASSERT_TRUE(t.enabled());
    TEST_ASSERT_EQUAL_STRING("Level _/telemetry", t.telemetryTopic());
    TEST_ASSERT_EQUAL_STRING("Level _/crash", t.crashTopic());
    TEST_ASSERT_EQUAL_size_t(2, log.topics.size());
    TEST_ASSERT_EQUAL_STRING("Level _/crash", log.topics[0].c_str());
    TEST_ASSERT_EQUAL_STRING("Level _/telemetry", log.topics[1].c_str());
}

// An id with neither character is not touched (kept as today).
// Given the client id `FullStackDevice`,
// When MQTT connects,
// Then the topics are `FullStackDevice/telemetry` and `FullStackDevice/crash`.
//
// Clauses:
// - the client id `FullStackDevice` (Given): configure() called with it.
// - on (Then): configure() true, enabled.
// - the topics, untouched (Then): both getters and both publishes exactly,
//   the capitals kept.
// Cheapest wrong change: a cleaning that lowercases or replaces more than
// `#` and `+`; the exact strings fail.
void test_a_client_id_without_a_wildcard_keeps_its_topics(void) {
    SystemTelemetry t;
    TopicLog log;
    TEST_ASSERT_TRUE(connectWith(t, log, "FullStackDevice"));
    TEST_ASSERT_TRUE(t.enabled());
    TEST_ASSERT_EQUAL_STRING("FullStackDevice/telemetry", t.telemetryTopic());
    TEST_ASSERT_EQUAL_STRING("FullStackDevice/crash", t.crashTopic());
    TEST_ASSERT_EQUAL_size_t(2, log.topics.size());
    TEST_ASSERT_EQUAL_STRING("FullStackDevice/crash", log.topics[0].c_str());
    TEST_ASSERT_EQUAL_STRING("FullStackDevice/telemetry", log.topics[1].c_str());
}

// Same topics on both sides.
// Given the client id `Tank #2`,
// When Home Assistant reads the announcements,
// Then each names the topic the device publishes to.
//
// Clauses:
// - the client id `Tank #2` (Given): configure() called with it, not refused.
// - the announcements (When): the seven telemetry sensors announce
//   telemetryTopic(), the last-death sensor crashTopic() (state and
//   attributes), as registerTelemetryEntities() reads them.
// - names the topic published to (Then): the topic the tick went to equals
//   telemetryTopic(), the one the crash publish went to equals crashTopic().
// - a topic a broker takes (Then): neither holds `#` nor `+`, and neither
//   is empty.
// Cheapest wrong change: cleaning the id in the sink alone, leaving the
// getters raw; the equalities fail.
void test_the_announced_topics_are_the_published_ones_for_a_hash_id(void) {
    SystemTelemetry t;
    TopicLog log;
    TEST_ASSERT_TRUE_MESSAGE(connectWith(t, log, "Tank #2"), "the client id `Tank #2` turned the telemetry off");
    TEST_ASSERT_EQUAL_size_t(2, log.topics.size());
    TEST_ASSERT_EQUAL_STRING(t.crashTopic(), log.topics[0].c_str());
    TEST_ASSERT_EQUAL_STRING(t.telemetryTopic(), log.topics[1].c_str());
    TEST_ASSERT_TRUE(strlen(t.telemetryTopic()) > 0);
    TEST_ASSERT_TRUE(strlen(t.crashTopic()) > 0);
    TEST_ASSERT_NULL(strpbrk(t.telemetryTopic(), "+#"));
    TEST_ASSERT_NULL(strpbrk(t.crashTopic(), "+#"));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_a_hash_in_the_client_id_becomes_an_underscore_in_both_topics);
    RUN_TEST(test_a_plus_in_the_client_id_becomes_an_underscore_in_both_topics);
    RUN_TEST(test_a_client_id_without_a_wildcard_keeps_its_topics);
    RUN_TEST(test_the_announced_topics_are_the_published_ones_for_a_hash_id);
    return UNITY_END();
}

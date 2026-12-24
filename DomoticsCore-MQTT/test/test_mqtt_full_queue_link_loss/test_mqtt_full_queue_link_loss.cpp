/**
 * @file test_mqtt_full_queue_link_loss.cpp
 * @brief MQTT component: which message a full publish queue lets go while the
 *        link is lost, and what it still refuses with the link up.
 *
 * What reaches the broker is read where the stub client is handed it: every
 * successful write of the MQTT component is followed by its "Published
 * successfully" line, and the probe then reads the topic the stub client was
 * just given. The warnings the MQTT component logs are kept as well. The clock
 * is the stub's, moved one second per loop turn, so a message limit lets one
 * window go each turn.
 */

#include <unity.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <DomoticsCore/Core.h>
#include <DomoticsCore/MQTT.h>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

// ---------------------------------------------------------------------------
// The broker, as the stub client is handed each message, and the warnings.
// Static storage: a failed assertion longjmps out of the test, and tearDown()
// removes the probe.
// ---------------------------------------------------------------------------

static std::vector<std::string> g_received;   // every topic, in order
static std::vector<std::string> g_warnings;   // every MQTT warning, in order
static MQTTComponent* g_mqtt = nullptr;
static bool g_probeActive = false;
static LoggerCallbacks::CallbackId g_probeId = 0;

static void stopProbe() {
    if (g_probeActive) LoggerCallbacks::removeCallback(g_probeId);
    g_probeActive = false;
    g_mqtt = nullptr;
}

static void startProbe(MQTTComponent* mqtt) {
    stopProbe();
    g_received.clear();
    g_warnings.clear();
    g_mqtt = mqtt;
    g_probeId = LoggerCallbacks::addCallback(
        [](LogLevel level, const char* tag, const char* message) {
            if (strcmp(tag, LOG_MQTT) != 0) return;
            if (level == LOG_LEVEL_WARN) g_warnings.push_back(message);
            if (!strstr(message, "Published successfully")) return;
            if (!g_mqtt) return;
            auto* client = g_mqtt->getClientForTest();
            if (!client) return;
            g_received.push_back(client->lastTopic);
        });
    g_probeActive = true;
}

void setUp() {
    HAL::WiFiImpl::setConnectedForTest(false);
    // The clock must be the stub's before anything holding a timer is built.
    HAL::Platform::setMillisForTest(1000000);
}

void tearDown() {
    stopProbe();
    HAL::WiFiImpl::setConnectedForTest(false);
    HAL::Platform::resetMillisForTest();
}

// The topics the broker received since `mark`, in order, comma-joined.
static std::string receivedSince(size_t mark) {
    std::string out;
    for (size_t i = mark; i < g_received.size(); i++) {
        if (!out.empty()) out += ",";
        out += g_received[i];
    }
    return out;
}

static bool aWarningNames(const char* topic) {
    for (const auto& w : g_warnings) {
        if (w.find(topic) != std::string::npos) return true;
    }
    return false;
}

static MQTTConfig queueConfig(uint16_t maxQueue, uint8_t messageLimit) {
    MQTTConfig cfg;
    cfg.broker = "test.local";
    cfg.port = 1883;
    cfg.autoReconnect = false;   // the link comes and goes by hand, below
    cfg.maxQueueSize = maxQueue;
    cfg.publishRateLimit = messageLimit;
    return cfg;
}

// One MQTT component on the stub broker, the link driven by hand.
struct Device {
    MQTTComponent mqtt;

    explicit Device(const MQTTConfig& cfg) : mqtt(cfg) {
        mqtt.begin();
        startProbe(&mqtt);
    }

    ~Device() {
        stopProbe();
        mqtt.shutdown();
    }

    void connectLink() {
        HAL::WiFiImpl::setConnectedForTest(true);
        TEST_ASSERT_TRUE_MESSAGE(mqtt.connect(), "setup: the device never connected");
    }

    // The broker or the network drops the link; loop() notices it.
    void loseLink() {
        auto* client = mqtt.getClientForTest();
        TEST_ASSERT_NOT_NULL_MESSAGE(client, "setup: no client to drop");
        client->disconnect();
        mqtt.loop();
        TEST_ASSERT_FALSE_MESSAGE(mqtt.isConnected(), "setup: the link is still up");
    }

    // Loop turns, one second of the device's clock each.
    void run(int turns) {
        for (int i = 0; i < turns; i++) {
            HAL::Platform::advanceMillisForTest(1000);
            mqtt.loop();
        }
    }

    bool publish(const char* topic) { return mqtt.publish(topic, topic); }
};

// ---------------------------------------------------------------------------
// Scenario: Count limit
// Given a queue limited to 3 messages and a lost link
// When m1 to m5 are published and the link returns
// Then the broker receives m3, m4, m5, in that order, and neither m1 nor m2
//
// Clauses and what holds them:
// - limited to 3: maxQueueSize 3, no other limit in the way (10 a second);
// - a lost link: connected first, then the client drops under the component
//   and loop() notices it;
// - m1 to m5 published during the loss, then the link returns: connect() and
//   loop turns;
// - m3, m4, m5, in that order, and nothing else: the topics received after
//   the return, joined, equal "dev/m3,dev/m4,dev/m5"; m1 or m2 present, or
//   an order changed, fails the same comparison.
// Cheapest wrong change: keeping the oldest (today) receives m1, m2, m3;
// dropping the whole queue at return receives nothing.
// ---------------------------------------------------------------------------
void test_count_limit_the_newest_three_reach_the_broker() {
    Device d(queueConfig(3, 10));
    d.connectLink();
    d.loseLink();

    for (int i = 1; i <= 5; i++) {
        const std::string topic = "dev/m" + std::to_string(i);
        d.publish(topic.c_str());
    }
    const size_t mark = g_received.size();
    d.connectLink();
    d.run(3);

    TEST_ASSERT_EQUAL_STRING("dev/m3,dev/m4,dev/m5", receivedSince(mark).c_str());
}

// ---------------------------------------------------------------------------
// Scenario: What the firmware is told
// Given the same device (a queue limited to 3, the link lost)
// When m1 to m5 are published during the loss
// Then publish() answers true five times, the queue holds 3 messages,
//   publishErrors rises by 2, and a warning names the topic of each message
//   that gave way
//
// Clauses and what holds them:
// - the same device: maxQueueSize 3, connected then the link lost;
// - true five times: each of the five publish() answers asserted true;
// - the queue holds 3: getQueuedMessageCount() is 3;
// - publishErrors rises by 2: the difference from before the five is 2;
// - a warning names each message that gave way: an MQTT warning names
//   dev/m1, and one names dev/m2.
// Cheapest wrong change: letting the oldest go silently fails the count of
// errors or the warnings; refusing the newest (today) fails on m4's answer.
// ---------------------------------------------------------------------------
void test_the_firmware_is_told_true_and_warned() {
    Device d(queueConfig(3, 10));
    d.connectLink();
    d.loseLink();
    const uint32_t errorsBefore = d.mqtt.getStatistics().publishErrors;
    g_warnings.clear();

    for (int i = 1; i <= 5; i++) {
        const std::string topic = "dev/m" + std::to_string(i);
        TEST_ASSERT_TRUE_MESSAGE(d.publish(topic.c_str()),
            (std::string("publish() refused ") + topic + " during the loss").c_str());
    }

    TEST_ASSERT_EQUAL_size_t(3, d.mqtt.getQueuedMessageCount());
    TEST_ASSERT_EQUAL_UINT32(2, d.mqtt.getStatistics().publishErrors - errorsBefore);
    TEST_ASSERT_TRUE_MESSAGE(aWarningNames("dev/m1"), "no warning names dev/m1, which gave way");
    TEST_ASSERT_TRUE_MESSAGE(aWarningNames("dev/m2"), "no warning names dev/m2, which gave way");
}

// What one queue entry costs beyond its topic and payload, as the component
// counts it: one message queued during a loss on a device of its own, its
// bytes less its topic and payload.
static size_t queueEntryOverhead() {
    Device probe(queueConfig(100, 0));
    probe.connectLink();
    probe.loseLink();
    const char* topic = "probe/backlog/s00";
    const std::string payload(10, 'z');
    TEST_ASSERT_TRUE_MESSAGE(probe.mqtt.publish(topic, String(payload.c_str())),
                             "setup: a 10-byte message was refused during the loss");
    TEST_ASSERT_EQUAL_size_t_MESSAGE(1, probe.mqtt.getQueuedMessageCount(),
                                     "setup: the measuring message is not waiting");
    return probe.mqtt.getQueuedBytes() - strlen(topic) - payload.size();
}

// ---------------------------------------------------------------------------
// Scenario: Byte budget
// Given a lost link and 28 messages s01 to s28 with a 200-byte payload waiting
// When one message with a 900-byte payload is published and the link returns
// Then the broker receives s05 to s28, then that message: the 4 oldest gave
//   way, and no more
//
// The scenario's 200 bytes assume an entry smaller than the native stub's
// (its String is larger than the board's): at 200 bytes only 26 fit in the
// budget. The payload of the 28 is therefore sized from the entry's real
// cost, measured, so that the 28 fit and the 900-byte message needs exactly
// 4 of them gone, as the scenario means: 187 bytes for an 88-byte entry.
//
// Clauses and what holds them:
// - a lost link: connected, then the client drops and loop() notices it;
// - 28 messages waiting, the budget near full: each accepted, the queue
//   counts 28 and holds 28 times one entry's cost; the count limit (100) is
//   not what binds;
// - the 900-byte one needs exactly 4 gone: 24 entries and it fit in the
//   budget, 25 and it do not (asserted on the measured cost);
// - the 4 oldest, no more, then that message: the topics received after the
//   return equal s05..s28 then the large one, in that order.
// Cheapest wrong change: refusing the large message (today) receives s01 to
// s28; letting the whole queue go receives the large message alone; letting
// 5 go misses s05; letting 3 go overflows the budget.
// ---------------------------------------------------------------------------
void test_byte_budget_the_four_oldest_give_way() {
    const size_t entry = queueEntryOverhead();
    const size_t budget = HAL::MQTT::kQueueByteBudget;
    const size_t topicLen = strlen("probe/backlog/s01");   // every topic here is 17 characters
    const size_t largeCost = strlen("probe/backlog/big") + 900 + entry;
    TEST_ASSERT_TRUE_MESSAGE(largeCost < budget, "setup: the 900-byte message alone exceeds the budget");
    size_t cost = (budget - largeCost) / 24;            // 24 entries and the large one fit
    if (cost > budget / 28) cost = budget / 28;          // 28 entries fit
    TEST_ASSERT_TRUE_MESSAGE(25 * cost + largeCost > budget,
                             "setup: no payload size makes exactly 4 give way");
    TEST_ASSERT_TRUE_MESSAGE(cost > topicLen + entry, "setup: no room for a payload");
    const size_t payloadLen = cost - topicLen - entry;

    Device d(queueConfig(100, 0));
    d.connectLink();
    d.loseLink();

    const std::string small(payloadLen, 'x');
    std::string expected;
    for (int i = 1; i <= 28; i++) {
        char topic[32];
        snprintf(topic, sizeof(topic), "probe/backlog/s%02d", i);
        TEST_ASSERT_TRUE_MESSAGE(d.mqtt.publish(topic, String(small.c_str())),
                                 "setup: one of the 28 waiting messages was refused");
        if (i >= 5) expected += std::string(topic) + ",";
    }
    expected += "probe/backlog/big";
    TEST_ASSERT_EQUAL_size_t_MESSAGE(28, d.mqtt.getQueuedMessageCount(), "setup: 28 not waiting");
    TEST_ASSERT_EQUAL_size_t_MESSAGE(28 * cost, d.mqtt.getQueuedBytes(),
                                     "setup: the waiting messages do not cost what was measured");

    const std::string large(900, 'y');
    d.mqtt.publish("probe/backlog/big", String(large.c_str()));
    const size_t mark = g_received.size();
    d.connectLink();
    d.run(3);

    TEST_ASSERT_EQUAL_STRING(expected.c_str(), receivedSince(mark).c_str());
}

// ---------------------------------------------------------------------------
// Scenario: Never fits
// Given a lost link and a queue limited to 3 that holds m1 to m3
// When a message with a 9000-byte payload, then one with a 1100-byte payload,
//   are published
// Then publish() answers false to both, and m1, m2, m3 reach the broker at
//   return, as today
//
// Clauses and what holds them:
// - limited to 3, holding m1 to m3, the link lost: maxQueueSize 3, the three
//   published after the loss;
// - 9000 bytes: over the 8192-byte budget on its own; 1100 bytes: within the
//   budget, over the client's 1024-byte packet buffer;
// - false to both: each answer asserted false;
// - m1, m2, m3 at return, nothing else: the topics received after the
//   return equal "dev/m1,dev/m2,dev/m3".
// Cheapest wrong change: letting m1 give way to a message that can never be
// sent answers true, or loses m1 at the return.
// ---------------------------------------------------------------------------
void test_a_message_that_never_fits_is_refused() {
    Device d(queueConfig(3, 10));
    d.connectLink();
    d.loseLink();
    for (int i = 1; i <= 3; i++) {
        const std::string topic = "dev/m" + std::to_string(i);
        TEST_ASSERT_TRUE_MESSAGE(d.publish(topic.c_str()), "setup: the queue did not take m1 to m3");
    }

    const std::string huge(9000, 'h');
    const std::string overBuffer(1100, 'b');
    TEST_ASSERT_FALSE_MESSAGE(d.mqtt.publish("dev/huge", String(huge.c_str())),
                              "a 9000-byte payload was taken");
    TEST_ASSERT_FALSE_MESSAGE(d.mqtt.publish("dev/over", String(overBuffer.c_str())),
                              "a 1100-byte payload was taken");

    const size_t mark = g_received.size();
    d.connectLink();
    d.run(3);
    TEST_ASSERT_EQUAL_STRING("dev/m1,dev/m2,dev/m3", receivedSince(mark).c_str());
}

// ---------------------------------------------------------------------------
// Scenario: Broker away since the start
// Given a device started with the broker away and a queue limited to 3
// When m1 to m5 are published and the broker comes
// Then it receives m3, m4, m5
//
// Clauses and what holds them:
// - started with the broker away: begin() with no way to the broker, never
//   connected once; MQTT on (enabled) and not connected;
// - limited to 3: maxQueueSize 3;
// - the broker comes: the network up, connect(), loop turns;
// - m3, m4, m5: the topics received equal "dev/m3,dev/m4,dev/m5".
// Cheapest wrong change: letting messages give way only after a session was
// once up (a loss seen) keeps m1 to m3 here.
// ---------------------------------------------------------------------------
void test_broker_away_since_the_start() {
    Device d(queueConfig(3, 10));
    TEST_ASSERT_FALSE_MESSAGE(d.mqtt.isConnected(), "setup: the broker is reachable at start");

    for (int i = 1; i <= 5; i++) {
        const std::string topic = "dev/m" + std::to_string(i);
        d.publish(topic.c_str());
    }
    const size_t mark = g_received.size();
    d.connectLink();
    d.run(3);

    TEST_ASSERT_EQUAL_STRING("dev/m3,dev/m4,dev/m5", receivedSince(mark).c_str());
}

// ---------------------------------------------------------------------------
// Scenario: Waiting before the loss
// Given a connected device with a queue limited to 3, where w1 and w2 wait
//   behind the rate limit
// When the link is lost, m1 to m3 are published and the link returns
// Then the broker receives w1, w2, m3
//
// Clauses and what holds them:
// - connected, limited to 3, a rate limit: maxQueueSize 3, 1 message a
//   second, the stub clock still; a first message spends the window, so w1
//   and w2 wait in the queue (asserted: 2 waiting);
// - the link lost, then m1 to m3: the client drops, loop() notices it;
// - the link returns: connect(), one second a loop turn;
// - w1, w2, m3 and only those: the topics received after the loss equal
//   "dev/w1,dev/w2,dev/m3".
// Cheapest wrong change: letting the oldest message go whatever it is loses
// w1; refusing the newest (today) receives m1.
// ---------------------------------------------------------------------------
void test_messages_waiting_before_the_loss_stay() {
    Device d(queueConfig(3, 1));
    d.connectLink();
    TEST_ASSERT_TRUE(d.publish("dev/first"));
    TEST_ASSERT_TRUE(d.publish("dev/w1"));
    TEST_ASSERT_TRUE(d.publish("dev/w2"));
    TEST_ASSERT_EQUAL_size_t_MESSAGE(2, d.mqtt.getQueuedMessageCount(),
                                     "setup: w1 and w2 are not waiting behind the rate limit");

    d.loseLink();
    const size_t mark = g_received.size();
    for (int i = 1; i <= 3; i++) {
        const std::string topic = "dev/m" + std::to_string(i);
        d.publish(topic.c_str());
    }
    d.connectLink();
    d.run(6);

    TEST_ASSERT_EQUAL_STRING("dev/w1,dev/w2,dev/m3", receivedSince(mark).c_str());
}

// ---------------------------------------------------------------------------
// Scenario: Published after the return
// Given a link that returned with m1 to m3 still waiting, none sent yet, in a
//   queue limited to 3
// When a1 to a3 are published
// Then the broker receives a1, a2, a3, and none of m1 to m3
//
// Clauses and what holds them:
// - m1 to m3 waiting from the loss, limited to 3: published during the loss;
// - returned, none sent yet: connect() and no loop turn before a1 (asserted:
//   3 waiting, nothing received since the return);
// - a1 to a3 then the queue drains: loop turns;
// - a1, a2, a3, none of m1 to m3: the topics received after the return equal
//   "dev/a1,dev/a2,dev/a3".
// Cheapest wrong change: refusing the newest (today) receives m1 to m3.
// ---------------------------------------------------------------------------
void test_published_after_the_return_wins() {
    Device d(queueConfig(3, 10));
    d.connectLink();
    d.loseLink();
    for (int i = 1; i <= 3; i++) {
        const std::string topic = "dev/m" + std::to_string(i);
        d.publish(topic.c_str());
    }
    const size_t mark = g_received.size();
    d.connectLink();
    TEST_ASSERT_EQUAL_size_t_MESSAGE(3, d.mqtt.getQueuedMessageCount(), "setup: m1 to m3 are not waiting");
    TEST_ASSERT_EQUAL_size_t_MESSAGE(mark, g_received.size(), "setup: something was sent at the return");

    for (int i = 1; i <= 3; i++) {
        const std::string topic = "dev/a" + std::to_string(i);
        d.publish(topic.c_str());
    }
    d.run(3);

    TEST_ASSERT_EQUAL_STRING("dev/a1,dev/a2,dev/a3", receivedSince(mark).c_str());
}

// ---------------------------------------------------------------------------
// Scenario: Link up, no loss
// Given a connected device limited to 1 message a second, with a queue
//   limited to 3
// When r0 to r5 are published
// Then the broker receives r0 to r3, and publish() answers false for r4 and
//   r5, as today
//
// Clauses and what holds them:
// - connected, 1 a second, 3 queued: the config, the stub clock still while
//   the six are published;
// - publish() answers: true for r0 to r3, false for r4 and r5, each asserted;
// - the broker receives r0 to r3, and nothing else: after one second a turn,
//   the topics received equal "dev/r0,dev/r1,dev/r2,dev/r3".
// Cheapest wrong change: letting a message published with the link up give
// way answers true for r4 and loses r1.
// ---------------------------------------------------------------------------
void test_link_up_no_loss_refuses_the_newest() {
    Device d(queueConfig(3, 1));
    d.connectLink();
    const size_t mark = g_received.size();

    for (int i = 0; i <= 5; i++) {
        const std::string topic = "dev/r" + std::to_string(i);
        const bool answer = d.publish(topic.c_str());
        if (i <= 3) {
            TEST_ASSERT_TRUE_MESSAGE(answer, (std::string("publish() refused ") + topic).c_str());
        } else {
            TEST_ASSERT_FALSE_MESSAGE(answer, (std::string("publish() took ") + topic).c_str());
        }
    }
    d.run(6);

    TEST_ASSERT_EQUAL_STRING("dev/r0,dev/r1,dev/r2,dev/r3", receivedSince(mark).c_str());
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_count_limit_the_newest_three_reach_the_broker);
    RUN_TEST(test_the_firmware_is_told_true_and_warned);
    RUN_TEST(test_byte_budget_the_four_oldest_give_way);
    RUN_TEST(test_a_message_that_never_fits_is_refused);
    RUN_TEST(test_broker_away_since_the_start);
    RUN_TEST(test_messages_waiting_before_the_loss_stay);
    RUN_TEST(test_published_after_the_return_wins);
    RUN_TEST(test_link_up_no_loss_refuses_the_newest);
    return UNITY_END();
}

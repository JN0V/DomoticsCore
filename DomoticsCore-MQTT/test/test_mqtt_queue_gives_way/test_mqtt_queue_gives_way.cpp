/**
 * @file test_mqtt_queue_gives_way.cpp
 * @brief MQTT component (#440): which messages a full queue lets go during a
 *        link loss, measured against the queue's real entry size.
 *
 * What the broker received is the stub client's list of every message it was
 * handed. The byte budget is read from the component itself (getQueuedBytes()), not
 * from a fixed entry size: the stub's String is wider than a bare std::string.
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

// What the broker received: the stub client's list of every message handed over.
static MQTTComponent* g_mqtt = nullptr;

static void startProbe(MQTTComponent* mqtt) {
    g_mqtt = mqtt;
    mqtt->getClientForTest()->published.clear();
}

static void stopProbe() { g_mqtt = nullptr; }

static size_t receivedCount() { return g_mqtt->getClientForTest()->published.size(); }

void setUp() {
    HAL::WiFiImpl::setConnectedForTest(false);
    HAL::Platform::setMillisForTest(1000000);
}

void tearDown() {
    stopProbe();
    HAL::WiFiImpl::setConnectedForTest(false);
    HAL::Platform::resetMillisForTest();
}

static std::string receivedSince(size_t mark) {
    const auto& received = g_mqtt->getClientForTest()->published;
    std::string out;
    for (size_t i = mark; i < received.size(); i++) {
        if (!out.empty()) out += ",";
        out += received[i].topic;
    }
    return out;
}

static MQTTConfig cfgOf(uint16_t maxQueue, uint8_t limit) {
    MQTTConfig cfg;
    cfg.broker = "test.local";
    cfg.autoReconnect = false;
    cfg.maxQueueSize = maxQueue;
    cfg.publishRateLimit = limit;
    return cfg;
}

static void connectLink(MQTTComponent& mqtt) {
    HAL::WiFiImpl::setConnectedForTest(true);
    TEST_ASSERT_TRUE(mqtt.connect());
}

static void loseLink(MQTTComponent& mqtt) {
    mqtt.getClientForTest()->disconnect();
    mqtt.loop();
    TEST_ASSERT_FALSE(mqtt.isConnected());
}

static void run(MQTTComponent& mqtt, int turns) {
    for (int i = 0; i < turns; i++) {
        HAL::Platform::advanceMillisForTest(1000);
        mqtt.loop();
    }
}

// Byte budget: the queue filled by bytes, not by count; one large message
// makes exactly as many of the oldest go as it needs, and no more.
void test_byte_budget_lets_the_fewest_oldest_go() {
    MQTTComponent mqtt(cfgOf(100, 0));
    mqtt.begin();
    startProbe(&mqtt);
    connectLink(mqtt);
    loseLink(mqtt);

    // Fill the budget with equal small messages until one more would not fit.
    const std::string small(184, 'x');
    int n = 0;
    size_t each = 0;
    do {
        char topic[32];
        snprintf(topic, sizeof(topic), "probe/backlog/s%02d", n + 1);
        const size_t before = mqtt.getQueuedBytes();
        TEST_ASSERT_TRUE(mqtt.publish(topic, String(small.c_str())));
        each = mqtt.getQueuedBytes() - before;
        n++;
    } while (mqtt.getQueuedBytes() + each <= HAL::MQTT::kQueueByteBudget);
    TEST_ASSERT_EQUAL_size_t_MESSAGE((size_t)n, mqtt.getQueuedMessageCount(), "setup: none gave way while filling");
    const uint32_t errorsBefore = mqtt.getStatistics().publishErrors;

    // A large message: the free room plus 3 small ones is not enough, 4 is.
    const size_t freeRoom = HAL::MQTT::kQueueByteBudget - mqtt.getQueuedBytes();
    const size_t entry = each - strlen("probe/backlog/s01") - small.size();
    const size_t largeCost = freeRoom + 3 * each + 1;
    const size_t largePayload = largeCost - strlen("probe/backlog/big") - entry;
    TEST_ASSERT_TRUE_MESSAGE(largePayload + strlen("probe/backlog/big") + 7 <= MQTT_MAX_PACKET_SIZE,
                             "setup: the large message must fit the client buffer");
    TEST_ASSERT_TRUE(mqtt.publish("probe/backlog/big", String(std::string(largePayload, 'y').c_str())));
    TEST_ASSERT_EQUAL_UINT32(4, mqtt.getStatistics().publishErrors - errorsBefore);

    std::string expected;
    for (int i = 5; i <= n; i++) {
        char topic[32];
        snprintf(topic, sizeof(topic), "probe/backlog/s%02d", i);
        expected += std::string(topic) + ",";
    }
    expected += "probe/backlog/big";
    const size_t mark = receivedCount();
    connectLink(mqtt);
    run(mqtt, 3);
    TEST_ASSERT_EQUAL_STRING(expected.c_str(), receivedSince(mark).c_str());
    stopProbe();
    mqtt.shutdown();
}

// Too few link-down messages to make room: nothing is let go, the newest is
// refused, and the queue reaches the broker whole. Count side, then bytes.
void test_too_few_to_give_way_removes_nothing() {
    MQTTComponent mqtt(cfgOf(3, 1));
    mqtt.begin();
    startProbe(&mqtt);
    connectLink(mqtt);
    TEST_ASSERT_TRUE(mqtt.publish("dev/first", "x"));
    TEST_ASSERT_TRUE(mqtt.publish("dev/w1", "x"));   // waits behind the rate limit
    TEST_ASSERT_TRUE(mqtt.publish("dev/w2", "x"));
    loseLink(mqtt);
    TEST_ASSERT_TRUE(mqtt.publish("dev/m1", "x"));   // fills the queue
    const uint32_t errorsBefore = mqtt.getStatistics().publishErrors;

    // The one link-down message gives way; the two link-up ones never do.
    TEST_ASSERT_TRUE(mqtt.publish("dev/m2", "x"));
    TEST_ASSERT_EQUAL_UINT32(1, mqtt.getStatistics().publishErrors - errorsBefore);
    TEST_ASSERT_EQUAL_size_t(3, mqtt.getQueuedMessageCount());

    // A message that could never be sent makes nothing go.
    TEST_ASSERT_FALSE(mqtt.publish("dev/over", String(std::string(1100, 'b').c_str())));
    TEST_ASSERT_EQUAL_size_t(3, mqtt.getQueuedMessageCount());

    const size_t mark = receivedCount();
    connectLink(mqtt);
    run(mqtt, 6);
    TEST_ASSERT_EQUAL_STRING("dev/w1,dev/w2,dev/m2", receivedSince(mark).c_str());
    stopProbe();
    mqtt.shutdown();
}

void test_too_few_bytes_to_give_way_removes_nothing() {
    MQTTComponent mqtt(cfgOf(100, 1));
    mqtt.begin();
    startProbe(&mqtt);
    connectLink(mqtt);
    TEST_ASSERT_TRUE(mqtt.publish("dev/first", "x"));
    // Link-up messages waiting behind the rate limit, most of the budget.
    const std::string mid(500, 'w');
    int waiting = 0;
    size_t each = 0;
    do {
        const size_t before = mqtt.getQueuedBytes();
        TEST_ASSERT_TRUE(mqtt.publish("dev/w", String(mid.c_str())));
        each = mqtt.getQueuedBytes() - before;
        waiting++;
    } while (mqtt.getQueuedBytes() + each + 100 <= HAL::MQTT::kQueueByteBudget);
    loseLink(mqtt);
    TEST_ASSERT_TRUE(mqtt.publish("dev/m1", "x"));
    const size_t heldBytes = mqtt.getQueuedBytes();
    const size_t count = mqtt.getQueuedMessageCount();

    // Over the room left even with m1 gone, within the client buffer.
    const size_t freeRoom = HAL::MQTT::kQueueByteBudget - heldBytes;
    const std::string big(freeRoom + 200, 'y');
    TEST_ASSERT_TRUE_MESSAGE(big.size() + 20 <= MQTT_MAX_PACKET_SIZE, "setup: the large message must fit the buffer");
    TEST_ASSERT_FALSE(mqtt.publish("dev/big", String(big.c_str())));
    TEST_ASSERT_EQUAL_size_t(count, mqtt.getQueuedMessageCount());
    TEST_ASSERT_EQUAL_size_t(heldBytes, mqtt.getQueuedBytes());

    const size_t mark = receivedCount();
    connectLink(mqtt);
    run(mqtt, waiting + 4);
    std::string expected;
    for (int i = 0; i < waiting; i++) expected += "dev/w,";
    expected += "dev/m1";
    TEST_ASSERT_EQUAL_STRING(expected.c_str(), receivedSince(mark).c_str());
    stopProbe();
    mqtt.shutdown();
}

// Link up only, queue full of link-up messages: the newest is refused, as before.
void test_link_up_queue_full_refuses_and_keeps_order() {
    MQTTComponent mqtt(cfgOf(2, 1));
    mqtt.begin();
    startProbe(&mqtt);
    connectLink(mqtt);
    const size_t mark = receivedCount();
    TEST_ASSERT_TRUE(mqtt.publish("dev/r0", "x"));
    TEST_ASSERT_TRUE(mqtt.publish("dev/r1", "x"));
    TEST_ASSERT_TRUE(mqtt.publish("dev/r2", "x"));
    TEST_ASSERT_FALSE(mqtt.publish("dev/r3", "x"));
    run(mqtt, 4);
    TEST_ASSERT_EQUAL_STRING("dev/r0,dev/r1,dev/r2", receivedSince(mark).c_str());
    stopProbe();
    mqtt.shutdown();
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_byte_budget_lets_the_fewest_oldest_go);
    RUN_TEST(test_too_few_to_give_way_removes_nothing);
    RUN_TEST(test_too_few_bytes_to_give_way_removes_nothing);
    RUN_TEST(test_link_up_queue_full_refuses_and_keeps_order);
    return UNITY_END();
}

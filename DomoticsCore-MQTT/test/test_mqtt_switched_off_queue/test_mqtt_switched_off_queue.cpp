/**
 * @file test_mqtt_switched_off_queue.cpp
 * @brief What MQTT switched off in the settings page does to the publish queue.
 *
 * Switched off in the page, the device must say nothing old at switch-on:
 * what was published while off, what was waiting in the queue at the
 * switch, and what the rate limit held back never reach the broker. A link
 * lost with MQTT on keeps its queue, and what is published after switch-on
 * goes out, as today.
 *
 * The stub client keeps only the last message and a count. With the rate
 * limit at one message a second and one loop() a second on the stub clock,
 * at most one message leaves per loop(), and each is read as it leaves.
 */

#include <unity.h>

#include <DomoticsCore/MQTT.h>
#include <DomoticsCore/MQTTWebUI.h>

#include <cstring>
#include <map>
#include <string>
#include <vector>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

namespace {

std::map<String, String> fieldValue(const char* field, const char* value) {
    std::map<String, String> params;
    params[String("field")] = String(field);
    params[String("value")] = String(value);
    return params;
}

bool succeeded(const String& response) {
    return strstr(response.c_str(), "\"success\":true") != nullptr;
}

/// Installed before the component is built: its timers read the stub clock.
struct ClockAndNetwork {
    ClockAndNetwork() {
        HAL::Platform::setMillisForTest(1000);
        HAL::WiFiImpl::setConnectedForTest(true);
    }
};

MQTTConfig deviceConfig(bool enabled) {
    MQTTConfig cfg;
    cfg.broker = "test.broker.com";
    cfg.port = 1883;
    cfg.clientId = "panel";
    cfg.enabled = enabled;
    cfg.autoReconnect = true;
    cfg.reconnectDelay = 1000;
    cfg.publishRateLimit = 1;
    return cfg;
}

/// Every message the stub client is handed, read after each step.
struct Wire {
    std::vector<std::string> topics;
    std::vector<std::string> payloads;
    uint32_t total = 0;
    uint32_t bursts = 0;  // steps where more than one left: the record missed one
    uint32_t seen = 0;
    HAL::MQTT::MQTTClientImpl* client = nullptr;

    void start(MQTTComponent& m) {
        topics.clear();
        payloads.clear();
        total = 0;
        bursts = 0;
        client = m.getClientForTest();
        seen = client->getPublishCount();
    }

    void sample(MQTTComponent& m) {
        HAL::MQTT::MQTTClientImpl* c = m.getClientForTest();
        if (c != client) {  // a rebuilt client counts from zero
            client = c;
            seen = 0;
        }
        const uint32_t n = c->getPublishCount();
        if (n > seen) {
            topics.push_back(c->lastTopic);
            payloads.push_back(c->lastPayload);
            total += n - seen;
            if (n - seen > 1) bursts++;
        }
        seen = n;
    }
};

struct Device {
    ClockAndNetwork env;
    MQTTComponent mqtt;
    WebUI::MQTTWebUI ui;
    Wire wire;

    explicit Device(bool enabled) : env(), mqtt(deviceConfig(enabled)), ui(&mqtt) {
        mqtt.begin();
        wire.start(mqtt);
    }
    ~Device() { mqtt.shutdown(); }

    String postEnabled(const char* value) {
        String r = ui.handleWebUIRequest(String("mqtt_settings"), String("/api/ui/action"),
                                         String("POST"), fieldValue("enabled", value));
        wire.sample(mqtt);
        return r;
    }

    void publish(const char* topic, const char* payload) {
        mqtt.publish(String(topic), String(payload));
        wire.sample(mqtt);
    }

    void tick() {
        HAL::Platform::advanceMillisForTest(1000);
        mqtt.loop();
        wire.sample(mqtt);
    }

    void ticks(int seconds) {
        for (int i = 0; i < seconds; ++i) tick();
    }

    /// A link lost with the network gone, so no reconnection can bring it back.
    void loseTheLink() {
        HAL::WiFiImpl::setConnectedForTest(false);
        mqtt.getClientForTest()->disconnect();
        tick();
        TEST_ASSERT_FALSE_MESSAGE(mqtt.isConnected(), "the link did not go down");
    }
};

}  // namespace

void setUp() {}
void tearDown() {
    HAL::WiFiImpl::setConnectedForTest(false);
    HAL::Platform::resetMillisForTest();
}

// Published while off
// Given MQTT switched off in the page,
// When the firmware publishes 3 messages and MQTT is switched on 60 seconds
// later,
// Then none of the 3 reaches the broker, and the queue is empty.
//
// Clauses:
// - switched off in the page (Given): a connected device, enabled=false
//   posted through the page's provider, its success asserted.
// - 3 messages published (When): three distinct publish() calls.
// - switched on 60 s later (When): 60 ticks of 1 s, then enabled=true posted.
// - none of the 3 reaches the broker (Then): the stub's publish count stays
//   where it was before the publishes, read after every step, through 10 s
//   of loop() after switch-on (one message a second could leave: 3 would show).
// - the queue is empty (Then): getQueuedMessageCount() is 0 before the
//   switch-on and after it.
// Cheapest wrong change: empty the queue at switch-on but keep queueing while
// off. The queue then holds 3 before switch-on and the check fails.
void test_messages_published_while_off_never_reach_the_broker() {
    Device d(true);
    TEST_ASSERT_TRUE_MESSAGE(d.mqtt.isConnected(), "the fixture never connected to the stub broker");
    TEST_ASSERT_TRUE(succeeded(d.postEnabled("false")));
    d.ticks(2);
    d.wire.start(d.mqtt);

    d.publish("panel/a", "one");
    d.publish("panel/b", "two");
    d.publish("panel/c", "three");
    d.ticks(60);
    TEST_ASSERT_TRUE(succeeded(d.postEnabled("true")));
    d.ticks(10);

    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, d.wire.total,
                                     "messages published while MQTT was off reached the broker at switch-on");
    TEST_ASSERT_TRUE_MESSAGE(d.mqtt.isConnected(), "switching MQTT on did not connect the device again");
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, d.mqtt.getQueuedMessageCount(), "the queue is not empty");
}

// The queue empty before the switch-on too, for the same scenario.
// Clause: the queue is empty (Then), read 60 s after the publishes, before
// switch-on: a queue that keeps the 3 and drops them only at switch-on fails.
void test_the_queue_takes_nothing_while_off() {
    Device d(true);
    TEST_ASSERT_TRUE(succeeded(d.postEnabled("false")));
    d.ticks(2);

    d.publish("panel/a", "one");
    d.publish("panel/b", "two");
    d.publish("panel/c", "three");
    d.ticks(60);

    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, d.mqtt.getQueuedMessageCount(),
                                     "the queue holds messages published while MQTT was off");
}

// Waiting at the switch
// Given a link lost with 2 messages waiting in the queue,
// When MQTT is switched off in the page,
// Then the queue is empty, and none of the 2 reaches the broker at switch-on.
//
// Clauses:
// - a link lost (Given): the network down and the stub client dropped, one
//   loop() so the component sees the loss; isConnected() false asserted.
// - 2 messages waiting (Given): two publish() calls, the queue count of 2
//   asserted, so the switch has something to empty.
// - switched off in the page (When): enabled=false posted, success asserted.
// - the queue is empty (Then): getQueuedMessageCount() 0 right after.
// - none reaches the broker at switch-on (Then): network back, enabled=true
//   posted, 10 s of loop(); the stub's count does not move.
// Cheapest wrong change: drop the queue only when a live link is switched
// off. Here the link is already down: the queue keeps 2 and the check fails.
void test_messages_waiting_at_the_switch_are_dropped() {
    Device d(true);
    TEST_ASSERT_TRUE_MESSAGE(d.mqtt.isConnected(), "the fixture never connected to the stub broker");
    d.loseTheLink();
    d.publish("panel/a", "one");
    d.publish("panel/b", "two");
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(2, d.mqtt.getQueuedMessageCount(), "the 2 messages are not waiting");
    d.wire.start(d.mqtt);

    TEST_ASSERT_TRUE(succeeded(d.postEnabled("false")));

    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, d.mqtt.getQueuedMessageCount(),
                                     "switching MQTT off left the waiting messages in the queue");

    HAL::WiFiImpl::setConnectedForTest(true);
    TEST_ASSERT_TRUE(succeeded(d.postEnabled("true")));
    d.ticks(10);

    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, d.wire.total,
                                     "messages waiting at the switch reached the broker at switch-on");
    TEST_ASSERT_TRUE_MESSAGE(d.mqtt.isConnected(), "switching MQTT on did not connect the device again");
}

// Waiting at the switch, the case the issue's Scope includes for the same
// cause: the running configuration set to off with no page while the link
// is down.
// Given a link lost with 2 messages waiting in the queue,
// When the configuration is set to off through setConfig(), no page,
// Then the queue is empty, and none of the 2 reaches the broker at switch-on.
//
// Clauses:
// - a link lost (Given): network down, stub client dropped, one loop();
//   isConnected() false asserted, so setConfig() does not keep enabled.
// - 2 messages waiting (Given): two publish() calls, queue count 2 asserted.
// - set to off with no page (When): setConfig() with a copy of getConfig()
//   where enabled is false; getConfig().enabled false asserted after.
// - the queue is empty (Then): getQueuedMessageCount() 0 right after.
// - none reaches the broker at switch-on (Then): network back, enabled=true
//   posted through the page, 10 s of loop(); the stub's count does not
//   move, and the device is connected (so they could have left).
// Cheapest wrong change: empty the queue in switchOff() alone. setConfig()
// never calls it: the 2 stay queued and leave at switch-on.
void test_a_configuration_set_off_without_the_page_drops_the_waiting_messages() {
    Device d(true);
    TEST_ASSERT_TRUE_MESSAGE(d.mqtt.isConnected(), "the fixture never connected to the stub broker");
    d.loseTheLink();
    d.publish("panel/a", "one");
    d.publish("panel/b", "two");
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(2, d.mqtt.getQueuedMessageCount(), "the 2 messages are not waiting");
    d.wire.start(d.mqtt);

    MQTTConfig off = d.mqtt.getConfig();
    off.enabled = false;
    d.mqtt.setConfig(off);
    TEST_ASSERT_FALSE_MESSAGE(d.mqtt.getConfig().enabled, "the configuration was not set to off");

    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, d.mqtt.getQueuedMessageCount(),
                                     "a configuration set to off left the waiting messages in the queue");

    HAL::WiFiImpl::setConnectedForTest(true);
    TEST_ASSERT_TRUE(succeeded(d.postEnabled("true")));
    d.ticks(10);

    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, d.wire.total,
                                     "messages waiting when the configuration was set off reached the broker");
    TEST_ASSERT_TRUE_MESSAGE(d.mqtt.isConnected(), "switching MQTT on did not connect the device again");
}

// Held by the rate limit
// Given a connected device with 2 messages held back by the rate limit,
// When MQTT is switched off then on in the page,
// Then none of the 2 reaches the broker.
//
// Clauses:
// - connected (Given): begin() connects; asserted.
// - 2 held back by the rate limit (Given): at 1 message a second, a first
//   publish leaves (seen on the stub), the next 2 in the same second wait:
//   the queue count of 2 asserted.
// - switched off then on in the page (When): enabled=false then enabled=true
//   posted, both successes asserted.
// - none of the 2 reaches the broker (Then): 10 s of loop() after
//   switch-on; the stub's count stays at the first message's.
// Cheapest wrong change: drop only what was queued while the link was down.
// These two were queued while connected and leave at switch-on.
void test_messages_held_by_the_rate_limit_are_dropped_by_the_switch() {
    Device d(true);
    TEST_ASSERT_TRUE_MESSAGE(d.mqtt.isConnected(), "the fixture never connected to the stub broker");
    d.ticks(1);
    d.wire.start(d.mqtt);
    d.publish("panel/first", "zero");
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(1, d.wire.total, "the first message did not leave at once");
    d.publish("panel/a", "one");
    d.publish("panel/b", "two");
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(2, d.mqtt.getQueuedMessageCount(),
                                     "the rate limit did not hold the 2 messages back");
    d.wire.start(d.mqtt);

    TEST_ASSERT_TRUE(succeeded(d.postEnabled("false")));
    TEST_ASSERT_TRUE(succeeded(d.postEnabled("true")));
    d.ticks(10);

    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, d.wire.total,
                                     "messages held by the rate limit reached the broker after the switch");
    TEST_ASSERT_TRUE_MESSAGE(d.mqtt.isConnected(), "switching MQTT on did not connect the device again");
}

// Off since start
// Given a device started with MQTT off,
// When the firmware publishes 2 messages and MQTT is switched on in the page,
// Then none of the 2 reaches the broker.
//
// Clauses:
// - started with MQTT off (Given): the component built with enabled=false
//   and begun; it is not connected (asserted).
// - 2 messages published (When): two publish() calls.
// - switched on in the page (When): enabled=true posted, success asserted.
// - none of the 2 reaches the broker (Then): 10 s of loop(); the stub's
//   count does not move, and the device is connected (so it could have).
// Cheapest wrong change: empty the queue in switchOff() alone. Nothing calls
// it on a device started off, and the 2 leave at switch-on.
void test_messages_published_off_since_start_never_reach_the_broker() {
    Device d(false);
    TEST_ASSERT_FALSE_MESSAGE(d.mqtt.isConnected(), "a device started with MQTT off connected");

    d.publish("panel/a", "one");
    d.publish("panel/b", "two");
    d.ticks(2);
    TEST_ASSERT_TRUE(succeeded(d.postEnabled("true")));
    d.ticks(10);

    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, d.wire.total,
                                     "messages published before MQTT was first switched on reached the broker");
    TEST_ASSERT_TRUE_MESSAGE(d.mqtt.isConnected(), "switching MQTT on did not connect the device");
}

// Link lost, MQTT on
// Given a device with MQTT on whose link is lost,
// When 2 messages are published and the link returns,
// Then both reach the broker, in order, as today.
//
// Clauses:
// - MQTT on, link lost (Given): connected, then the network down and the
//   stub client dropped; isConnected() false asserted. Never switched off.
// - 2 messages published (When): "panel/a" "one", then "panel/b" "two".
// - the link returns (When): the network back; automatic reconnection.
// - both reach the broker (Then): exactly 2 handed to the stub in 10 s.
// - in order (Then): the first read is panel/a "one", the second panel/b
//   "two"; no step let two leave at once, so each was read as it left.
// Cheapest wrong change: drop the queue on any disconnection. Both are lost.
void test_messages_published_while_the_link_is_lost_reach_the_broker_in_order() {
    Device d(true);
    TEST_ASSERT_TRUE_MESSAGE(d.mqtt.isConnected(), "the fixture never connected to the stub broker");
    d.loseTheLink();
    d.wire.start(d.mqtt);

    d.publish("panel/a", "one");
    d.publish("panel/b", "two");
    HAL::WiFiImpl::setConnectedForTest(true);
    d.ticks(10);

    TEST_ASSERT_EQUAL_UINT32_MESSAGE(2, d.wire.total, "the 2 messages did not both reach the broker");
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, d.wire.bursts, "two messages left in one step: the order is unread");
    TEST_ASSERT_EQUAL_STRING("panel/a", d.wire.topics[0].c_str());
    TEST_ASSERT_EQUAL_STRING("one", d.wire.payloads[0].c_str());
    TEST_ASSERT_EQUAL_STRING("panel/b", d.wire.topics[1].c_str());
    TEST_ASSERT_EQUAL_STRING("two", d.wire.payloads[1].c_str());
}

// Published after switch-on
// Given MQTT switched off then on in the page,
// When the firmware publishes a message,
// Then it reaches the broker, as today.
//
// Clauses:
// - switched off then on in the page (Given): enabled=false, 5 s, then
//   enabled=true, then loop() until connected (asserted).
// - publishes a message (When): one publish() of panel/after "fresh".
// - it reaches the broker (Then): within 5 s, exactly one message is handed
//   to the stub, topic panel/after and payload "fresh".
// Cheapest wrong change: refuse every publish once the switch was used. It
// never leaves.
void test_a_message_published_after_switch_on_reaches_the_broker() {
    Device d(true);
    TEST_ASSERT_TRUE(succeeded(d.postEnabled("false")));
    d.ticks(5);
    TEST_ASSERT_TRUE(succeeded(d.postEnabled("true")));
    for (int i = 0; i < 5 && !d.mqtt.isConnected(); ++i) d.tick();
    TEST_ASSERT_TRUE_MESSAGE(d.mqtt.isConnected(), "switching MQTT on did not connect the device again");
    d.ticks(2);
    d.wire.start(d.mqtt);

    d.publish("panel/after", "fresh");
    d.ticks(5);

    TEST_ASSERT_EQUAL_UINT32_MESSAGE(1, d.wire.total, "the message published after switch-on did not leave");
    TEST_ASSERT_EQUAL_STRING("panel/after", d.wire.topics[0].c_str());
    TEST_ASSERT_EQUAL_STRING("fresh", d.wire.payloads[0].c_str());
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_messages_published_while_off_never_reach_the_broker);
    RUN_TEST(test_the_queue_takes_nothing_while_off);
    RUN_TEST(test_messages_waiting_at_the_switch_are_dropped);
    RUN_TEST(test_a_configuration_set_off_without_the_page_drops_the_waiting_messages);
    RUN_TEST(test_messages_held_by_the_rate_limit_are_dropped_by_the_switch);
    RUN_TEST(test_messages_published_off_since_start_never_reach_the_broker);
    RUN_TEST(test_messages_published_while_the_link_is_lost_reach_the_broker_in_order);
    RUN_TEST(test_a_message_published_after_switch_on_reaches_the_broker);
    return UNITY_END();
}

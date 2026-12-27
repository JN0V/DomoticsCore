/**
 * @file test_ha_own_payloads.cpp
 * @brief publishState(id, bool) sends the entity's own payloadOn / payloadOff
 *        (a relay that speaks "1" and "0"), and the switch's state follows.
 *
 * Every test goes through the component, as an application would: the
 * entity is registered with addSwitch()/addBinarySensor(), its payloads are
 * set on the entity the component hands back with entity(id), the state is
 * published with publishState(), and what reached the broker is read from
 * the MQTT publish events on the entity's state topic.
 */

#include <unity.h>
#include "../ha_test_support.h"

// ============================================================================
// Harness
// ============================================================================

// The payloads published on one entity's state topic, in order, joined by
// "|". The EventBus handler has no state of its own, so the record is static.
static String g_stateSuffix;
static String g_statePayloads;
static int g_statePublishes = 0;

// Subscribes the recorder: call it once per Core. To record another entity
// later in the same test, reset g_stateSuffix / g_statePayloads /
// g_statePublishes only (a second subscription would record twice).
static void recordState(Core& core, const char* entityId) {
    g_stateSuffix = String("/") + entityId + "/state";
    g_statePayloads = "";
    g_statePublishes = 0;
    core.on<MQTTPublishEvent>(DomoticsCore::MQTTEvents::EVENT_PUBLISH,
        [](const MQTTPublishEvent& ev) {
            String topic(ev.topic);
            if (topic.length() >= g_stateSuffix.length() &&
                topic.substring(topic.length() - g_stateSuffix.length()) == g_stateSuffix) {
                if (g_statePublishes > 0) g_statePayloads += "|";
                g_statePayloads += ev.payload;
                ++g_statePublishes;
            }
        });
}

static void pump(Core& core, int loops = 12) {
    for (int i = 0; i < loops; i++) core.loop();
}

static void sendCommand(Core& core, const char* component, const char* entityId,
                        const char* payload) {
    MQTTMessageEvent msg{};
    String topic = String("homeassistant/") + component + "/test_node/" + entityId + "/set";
    strncpy(msg.topic, topic.c_str(), MQTT_EVENT_TOPIC_SIZE - 1);
    strncpy(msg.payload, payload, MQTT_EVENT_PAYLOAD_SIZE - 1);
    core.emit<MQTTMessageEvent>(DomoticsCore::MQTTEvents::EVENT_MESSAGE, msg);
    pump(core, 5);
}

// ============================================================================
// Switch with its own payloads
// ============================================================================

// On, own payloads
// Given a switch with payloadOn "1" and payloadOff "0"
// When the application calls publishState("relay", true)
// Then "1" is published and state reads true
// Clauses:
// - the Given (own payloads): set on the entity the component holds, before
//   the publish; state asserted false before it
// - what is published ("1", not "ON"): exactly one state publish, its
//   payload "1"
// - state true: TEST_ASSERT_TRUE on relay->state
// Cheapest wrong change: mapping true to payloadOn in the publish but not in
// the record (or the reverse); each assertion catches one half.
void test_switch_own_payloads_publish_true_sends_1() {
    Core core;
    HAConfig config;
    HA::setField(config.nodeId, "test_node", sizeof(config.nodeId));
    auto ha = std::make_unique<HomeAssistantComponent>(config);
    auto* haPtr = ha.get();
    haPtr->addSwitch("relay", "Relay");
    core.addComponent(std::move(ha));
    core.begin();
    simulateMqttConnect(core);

    auto* relay = static_cast<HASwitch*>(haPtr->entity("relay"));
    TEST_ASSERT_NOT_NULL(relay);
    relay->payloadOn = "1";
    relay->payloadOff = "0";
    TEST_ASSERT_FALSE_MESSAGE(relay->state, "the switch did not start off");
    recordState(core, "relay");

    haPtr->publishState("relay", true);
    pump(core);

    TEST_ASSERT_EQUAL_STRING_MESSAGE("1", g_statePayloads.c_str(),
        "publishState(true) on a switch whose payloadOn is 1 did not send 1");
    TEST_ASSERT_TRUE_MESSAGE(relay->state,
        "the switch published true with its own payloads does not read on");
    core.shutdown();
}

// Off, own payloads
// Given the same switch (payloadOn "1", payloadOff "0"), turned on by a
// command "1" so that false is a change
// When the application calls publishState("relay", false)
// Then "0" is published and state reads false
// Clauses:
// - the Given: own payloads set; state asserted true before the publish
// - what is published ("0", not "OFF"): exactly one state publish after
//   the recording starts, its payload "0"
// - state false: TEST_ASSERT_FALSE on relay->state
// Cheapest wrong change: a mapping that always sends payloadOn; the payload
// assertion fails it.
void test_switch_own_payloads_publish_false_sends_0() {
    Core core;
    HAConfig config;
    HA::setField(config.nodeId, "test_node", sizeof(config.nodeId));
    auto ha = std::make_unique<HomeAssistantComponent>(config);
    auto* haPtr = ha.get();
    haPtr->addSwitch("relay", "Relay");
    core.addComponent(std::move(ha));
    core.begin();
    simulateMqttConnect(core);

    auto* relay = static_cast<HASwitch*>(haPtr->entity("relay"));
    TEST_ASSERT_NOT_NULL(relay);
    relay->payloadOn = "1";
    relay->payloadOff = "0";
    sendCommand(core, "switch", "relay", "1");
    TEST_ASSERT_TRUE_MESSAGE(relay->state, "the fixture never turned the switch on");
    recordState(core, "relay");

    haPtr->publishState("relay", false);
    pump(core);

    TEST_ASSERT_EQUAL_STRING_MESSAGE("0", g_statePayloads.c_str(),
        "publishState(false) on a switch whose payloadOff is 0 did not send 0");
    TEST_ASSERT_FALSE_MESSAGE(relay->state,
        "the switch published false with its own payloads does not read off");
    core.shutdown();
}

// After a command
// Given the same switch and a command "1" from Home Assistant
// When the application confirms with publishState("relay", true)
// Then state still reads true
// Clauses:
// - the Given (command "1" received): state asserted true after the
//   command, before the confirmation
// - state still true after the confirmation: TEST_ASSERT_TRUE on
//   relay->state (today "ON" is recorded, compared with "1", and the
//   switch reads off)
// Cheapest wrong change: none short of the true form matching payloadOn.
void test_switch_own_payloads_confirm_after_command_still_true() {
    Core core;
    HAConfig config;
    HA::setField(config.nodeId, "test_node", sizeof(config.nodeId));
    auto ha = std::make_unique<HomeAssistantComponent>(config);
    auto* haPtr = ha.get();
    haPtr->addSwitch("relay", "Relay");
    core.addComponent(std::move(ha));
    core.begin();
    simulateMqttConnect(core);

    auto* relay = static_cast<HASwitch*>(haPtr->entity("relay"));
    TEST_ASSERT_NOT_NULL(relay);
    relay->payloadOn = "1";
    relay->payloadOff = "0";
    sendCommand(core, "switch", "relay", "1");
    TEST_ASSERT_TRUE_MESSAGE(relay->state, "the command 1 did not turn the switch on");

    haPtr->publishState("relay", true);
    pump(core);

    TEST_ASSERT_TRUE_MESSAGE(relay->state,
        "confirming a command 1 with publishState(true) turned the switch's state off");
    core.shutdown();
}

// Link down
// Given the same switch and no MQTT link (connected once, then dropped)
// When the application calls publishState("relay", true) and the link
// comes back
// Then "1" is published
// Clauses:
// - the Given (link down): isMQTTConnected() false asserted, and nothing
//   reaches the state topic before the reconnection
// - "1" after the reconnection: the last payload on the state topic is
//   "1", and at least one was published
// Cheapest wrong change: mapping payloadOn only on the connected path and
// holding "ON"; the payload after the reconnection fails it.
void test_switch_own_payloads_link_down_sends_1_on_reconnect() {
    Core core;
    HAConfig config;
    HA::setField(config.nodeId, "test_node", sizeof(config.nodeId));
    auto ha = std::make_unique<HomeAssistantComponent>(config);
    auto* haPtr = ha.get();
    haPtr->addSwitch("relay", "Relay");
    core.addComponent(std::move(ha));
    core.begin();
    simulateMqttConnect(core);

    auto* relay = static_cast<HASwitch*>(haPtr->entity("relay"));
    TEST_ASSERT_NOT_NULL(relay);
    relay->payloadOn = "1";
    relay->payloadOff = "0";

    core.emit<bool>(DomoticsCore::MQTTEvents::EVENT_DISCONNECTED, true);
    pump(core, 3);
    TEST_ASSERT_FALSE_MESSAGE(haPtr->isMQTTConnected(), "the fixture never dropped the link");
    recordState(core, "relay");

    haPtr->publishState("relay", true);
    pump(core);
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, g_statePublishes,
        "a state left the device while the broker was down");

    core.emit<bool>(DomoticsCore::MQTTEvents::EVENT_CONNECTED, true);
    pump(core);

    TEST_ASSERT_GREATER_THAN_MESSAGE(0, g_statePublishes,
        "the state held through the outage never reached Home Assistant");
    int last = g_statePayloads.lastIndexOf('|');
    String lastPayload = last < 0 ? g_statePayloads : g_statePayloads.substring(last + 1);
    TEST_ASSERT_EQUAL_STRING_MESSAGE("1", lastPayload.c_str(),
        "after the reconnection the switch's state topic did not get 1");
    core.shutdown();
}

// ============================================================================
// Binary sensor with its own payloads
// ============================================================================

// A binary sensor too
// Given a binary sensor with payloadOn "1" and payloadOff "0"
// When the application calls publishState() with true then false
// Then "1" then "0" are published
// Clauses:
// - the Given: own payloads set on the entity the component holds
// - "1" then "0", in that order and nothing else: the joined record is
//   exactly "1|0"
// Cheapest wrong change: mapping payloads in HASwitch only; the binary
// sensor still sends "ON|OFF" and fails.
void test_binary_sensor_own_payloads_true_then_false_sends_1_then_0() {
    Core core;
    HAConfig config;
    HA::setField(config.nodeId, "test_node", sizeof(config.nodeId));
    auto ha = std::make_unique<HomeAssistantComponent>(config);
    auto* haPtr = ha.get();
    haPtr->addBinarySensor("door", "Door");
    core.addComponent(std::move(ha));
    core.begin();
    simulateMqttConnect(core);

    auto* door = static_cast<HABinarySensor*>(haPtr->entity("door"));
    TEST_ASSERT_NOT_NULL(door);
    door->payloadOn = "1";
    door->payloadOff = "0";
    recordState(core, "door");

    haPtr->publishState("door", true);
    pump(core);
    haPtr->publishState("door", false);
    pump(core);

    TEST_ASSERT_EQUAL_STRING_MESSAGE("1|0", g_statePayloads.c_str(),
        "a binary sensor with payloads 1/0 did not send 1 then 0");
    core.shutdown();
}

// ============================================================================
// As today (guards: pass today and must keep passing)
// ============================================================================

// Default payloads unchanged
// Given a switch that keeps ON and OFF
// When the application calls publishState() with true then false
// Then ON then OFF are published, as today
// Clauses:
// - the Given: payloads left as the switch is built
// - "ON" then "OFF", in order: the joined record is exactly "ON|OFF"
// Cheapest wrong change it catches: a mapping that sends "1"/"0" or an
// empty payload when the entity declares none of its own.
void test_switch_default_payloads_true_then_false_sends_on_then_off() {
    Core core;
    HAConfig config;
    HA::setField(config.nodeId, "test_node", sizeof(config.nodeId));
    auto ha = std::make_unique<HomeAssistantComponent>(config);
    auto* haPtr = ha.get();
    haPtr->addSwitch("relay", "Relay");
    core.addComponent(std::move(ha));
    core.begin();
    simulateMqttConnect(core);

    TEST_ASSERT_NOT_NULL(haPtr->entity("relay"));
    recordState(core, "relay");

    haPtr->publishState("relay", true);
    pump(core);
    haPtr->publishState("relay", false);
    pump(core);

    TEST_ASSERT_EQUAL_STRING_MESSAGE("ON|OFF", g_statePayloads.c_str(),
        "a switch with the default payloads no longer sends ON then OFF");
    core.shutdown();
}

// Text unchanged
// Given any switch: one with its own payloads 1/0, one with the defaults
// When the application publishes a text
// Then that text is published as it is
// Clauses:
// - any switch: both kinds checked, each on its own state topic
// - as it is: "ON" on the 1/0 switch stays "ON" (not rewritten to "1"),
//   and "0" on the default switch stays "0" (not rewritten to "OFF")
// The recorder is subscribed once; for the second switch only its record
// is reset and pointed at the plug's topic, so each publish shows once.
// Cheapest wrong change it catches: translating text payloads to the
// entity's own (or default) payloads in the string form.
void test_switch_text_published_as_it_is() {
    Core core;
    HAConfig config;
    HA::setField(config.nodeId, "test_node", sizeof(config.nodeId));
    auto ha = std::make_unique<HomeAssistantComponent>(config);
    auto* haPtr = ha.get();
    haPtr->addSwitch("relay", "Relay");
    haPtr->addSwitch("plug", "Plug");
    core.addComponent(std::move(ha));
    core.begin();
    simulateMqttConnect(core);

    auto* relay = static_cast<HASwitch*>(haPtr->entity("relay"));
    TEST_ASSERT_NOT_NULL(relay);
    relay->payloadOn = "1";
    relay->payloadOff = "0";
    TEST_ASSERT_NOT_NULL(haPtr->entity("plug"));

    recordState(core, "relay");
    haPtr->publishState("relay", "ON");
    pump(core);
    TEST_ASSERT_EQUAL_STRING_MESSAGE("ON", g_statePayloads.c_str(),
        "the text ON on a 1/0 switch was not published as it is");

    g_stateSuffix = "/plug/state";
    g_statePayloads = "";
    g_statePublishes = 0;
    haPtr->publishState("plug", "0");
    pump(core);
    TEST_ASSERT_EQUAL_STRING_MESSAGE("0", g_statePayloads.c_str(),
        "the text 0 on a default switch was not published as it is");
    core.shutdown();
}

// ============================================================================

static int runAllTests() {
    UNITY_BEGIN();
    RUN_TEST(test_switch_own_payloads_publish_true_sends_1);
    RUN_TEST(test_switch_own_payloads_publish_false_sends_0);
    RUN_TEST(test_switch_own_payloads_confirm_after_command_still_true);
    RUN_TEST(test_switch_own_payloads_link_down_sends_1_on_reconnect);
    RUN_TEST(test_binary_sensor_own_payloads_true_then_false_sends_1_then_0);
    RUN_TEST(test_switch_default_payloads_true_then_false_sends_on_then_off);
    RUN_TEST(test_switch_text_published_as_it_is);
    return UNITY_END();
}

int main(int argc, char** argv) { return runAllTests(); }

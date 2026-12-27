/**
 * @file test_ha_published_state.cpp
 * @brief HASwitch::state and HALight::state follow what the application
 *        publishes, as well as what Home Assistant commands.
 *
 * Every test goes through the component, as an application would: the
 * entity is registered with addSwitch()/addLight(), the state is published
 * with publishState()/publishStateJson(), and the field is read from the
 * entity the component hands back with entity(id).
 */

#include <unity.h>
#include "../ha_test_support.h"

// ============================================================================
// Harness
// ============================================================================

// What the component published on the relay's state topic. The EventBus
// handler has no state of its own, so the record is file static.
static int g_relayStatePublishes = 0;
static String g_relayStatePayload;

static void recordRelayState(Core& core) {
    g_relayStatePublishes = 0;
    g_relayStatePayload = "";
    core.on<MQTTPublishEvent>(DomoticsCore::MQTTEvents::EVENT_PUBLISH,
        [](const MQTTPublishEvent& ev) {
            String topic(ev.topic);
            const String needle("/relay/state");
            if (topic.length() >= needle.length() &&
                topic.substring(topic.length() - needle.length()) == needle) {
                ++g_relayStatePublishes;
                g_relayStatePayload = ev.payload;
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
// Switch
// ============================================================================

// Switch on
// Given a switch `relay` whose state reads false
// When the application calls publishState("relay", true)
// Then state reads true
// Clauses:
// - the Given (state false): asserted before the publish
// - what happens (state becomes true): TEST_ASSERT_TRUE on relay->state,
//   read at once after the call, with no command in between
// - which one: the entity the component holds for "relay", not a copy
// Cheapest wrong change: none short of writing the field from the publish.
void test_switch_publish_on_reads_true() {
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
    TEST_ASSERT_FALSE_MESSAGE(relay->state, "the switch did not start off");

    haPtr->publishState("relay", true);

    TEST_ASSERT_TRUE_MESSAGE(relay->state,
        "the switch published ON still reads off: state follows commands only");
    core.shutdown();
}

// Switch off
// Given a switch whose state reads true (set by an ON command, the path
// that already writes it)
// When the application calls publishState("relay", false)
// Then state reads false
// Clauses:
// - the Given (state true): asserted after the command, before the publish
// - what happens (state becomes false): TEST_ASSERT_FALSE on relay->state
// Cheapest wrong change: a hook that only ever sets true; this test fails it.
void test_switch_publish_off_reads_false() {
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
    sendCommand(core, "switch", "relay", "ON");
    TEST_ASSERT_TRUE_MESSAGE(relay->state, "the fixture never turned the switch on");

    haPtr->publishState("relay", false);

    TEST_ASSERT_FALSE_MESSAGE(relay->state,
        "the switch published OFF still reads on: state follows commands only");
    core.shutdown();
}

// Own payloads
// Given a switch whose payloadOn is "1"
// When the application publishes "1"
// Then state reads true
// Clauses:
// - the Given (payloadOn "1"): set on the entity before the publish, and
//   state asserted false before it
// - what happens (state true): TEST_ASSERT_TRUE on relay->state
// - compared with payloadOn, not with "ON": "1" is not "ON", so a hook that
//   compares with the default payload leaves it false and fails here
void test_switch_publish_own_payload_on_reads_true() {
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

    haPtr->publishState("relay", "1");

    TEST_ASSERT_TRUE_MESSAGE(relay->state,
        "publishing the switch's own payloadOn did not make it read on");
    core.shutdown();
}

// ============================================================================
// Light
// ============================================================================

// Light
// Given a light
// When the application calls publishStateJson with
//   {"state":"ON","brightness":128}
// Then state reads true and brightness reads 128
// Clauses:
// - the Given (a light, off at 0): asserted before the publish
// - state true: TEST_ASSERT_TRUE on lamp->state
// - brightness exactly 128, not 255 as an ON command would give:
//   TEST_ASSERT_EQUAL_UINT8(128, lamp->brightness)
// Cheapest wrong change: setting state from "ON" alone, brightness left 0 or
// set to 255; the brightness assertion fails it.
void test_light_publish_json_reads_state_and_brightness() {
    Core core;
    HAConfig config;
    HA::setField(config.nodeId, "test_node", sizeof(config.nodeId));
    auto ha = std::make_unique<HomeAssistantComponent>(config);
    auto* haPtr = ha.get();
    haPtr->addLight("lamp", "Lamp");
    core.addComponent(std::move(ha));
    core.begin();
    simulateMqttConnect(core);

    auto* lamp = static_cast<HALight*>(haPtr->entity("lamp"));
    TEST_ASSERT_NOT_NULL(lamp);
    TEST_ASSERT_FALSE_MESSAGE(lamp->state, "the light did not start off");
    TEST_ASSERT_EQUAL_UINT8_MESSAGE(0, lamp->brightness, "the light did not start at 0");

    JsonDocument doc;
    doc["state"] = "ON";
    doc["brightness"] = 128;
    haPtr->publishStateJson("lamp", doc);

    TEST_ASSERT_TRUE_MESSAGE(lamp->state,
        "the light published ON still reads off: state follows commands only");
    TEST_ASSERT_EQUAL_UINT8_MESSAGE(128, lamp->brightness,
        "the light's brightness is not the one published");
    core.shutdown();
}

// ============================================================================
// Link down
// ============================================================================

// Link down
// Given MQTT is down (connected once, then disconnected)
// When the application calls publishState("relay", true)
// Then state reads true at once, and Home Assistant shows ON after the
// reconnection
// Clauses:
// - the Given (link down): no relay state reaches the bus before the
//   reconnection, asserted
// - state true at once: TEST_ASSERT_TRUE on relay->state right after the
//   call, before any loop or reconnection
// - ON after the reconnection: the relay's state topic is published with
//   payload "ON" once the link is back
// Cheapest wrong change: recording the state only when the publish leaves
// (after publishOrHold sent it); the at-once assertion fails it.
void test_switch_publish_while_link_down_reads_true_at_once() {
    Core core;
    HAConfig config;
    HA::setField(config.nodeId, "test_node", sizeof(config.nodeId));
    auto ha = std::make_unique<HomeAssistantComponent>(config);
    auto* haPtr = ha.get();
    haPtr->addSwitch("relay", "Relay");
    core.addComponent(std::move(ha));
    core.begin();
    simulateMqttConnect(core);
    core.emit<bool>(DomoticsCore::MQTTEvents::EVENT_DISCONNECTED, true);
    pump(core, 3);
    TEST_ASSERT_FALSE_MESSAGE(haPtr->isMQTTConnected(), "the fixture never dropped the link");

    auto* relay = static_cast<HASwitch*>(haPtr->entity("relay"));
    TEST_ASSERT_NOT_NULL(relay);
    TEST_ASSERT_FALSE_MESSAGE(relay->state, "the switch did not start off");
    recordRelayState(core);

    haPtr->publishState("relay", true);

    TEST_ASSERT_TRUE_MESSAGE(relay->state,
        "the switch published ON during an outage does not read on");
    pump(core);
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, g_relayStatePublishes,
        "a state left the device while the broker was down");

    core.emit<bool>(DomoticsCore::MQTTEvents::EVENT_CONNECTED, true);
    pump(core);

    TEST_ASSERT_GREATER_THAN_MESSAGE(0, g_relayStatePublishes,
        "the state held through the outage never reached Home Assistant");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("ON", g_relayStatePayload.c_str(),
        "Home Assistant was not shown ON after the reconnection");
    core.shutdown();
}

// ============================================================================
// Command, as today
// ============================================================================

// Command, as today (a guard: passes today and must keep passing)
// Given a switch whose state reads false
// When the command ON arrives from Home Assistant, on its command topic
// Then state reads true
// Clauses:
// - the Given (state false): asserted before the command
// - what happens (state true): TEST_ASSERT_TRUE on relay->state after the
//   message went through the component
// Cheapest wrong change it catches: a publish hook that, on the command's
// own echo, writes the state back wrong (e.g. compared with a stale value).
void test_switch_command_on_still_reads_true() {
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
    TEST_ASSERT_FALSE_MESSAGE(relay->state, "the switch did not start off");

    sendCommand(core, "switch", "relay", "ON");

    TEST_ASSERT_TRUE_MESSAGE(relay->state,
        "an ON command from Home Assistant no longer turns the switch's state on");
    core.shutdown();
}

// Command, as today, on a switch that does not echo the command
// (a guard: passes today and must keep passing)
// Given a switch whose state reads false, with autoPublishState false so
// the component publishes no state back after the command
// When the command ON arrives from Home Assistant, on its command topic
// Then state reads true
// Clauses:
// - the Given (state false): asserted before the command
// - no echo: autoPublishState set false before the command, and no state
//   published on the relay's state topic asserted after it, so only the
//   command path can have written the field
// - what happens (state true): TEST_ASSERT_TRUE on relay->state
// Cheapest wrong change it catches: recording the state in publishOrHold()
// and dropping the write from handleCommand() as a duplicate; with no echo
// the field then stays false and this test fails.
void test_switch_command_on_without_echo_still_reads_true() {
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
    relay->autoPublishState = false;
    TEST_ASSERT_FALSE_MESSAGE(relay->state, "the switch did not start off");
    recordRelayState(core);

    sendCommand(core, "switch", "relay", "ON");

    TEST_ASSERT_TRUE_MESSAGE(relay->state,
        "an ON command on a switch that does not echo it no longer turns its state on");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, g_relayStatePublishes,
        "the fixture's switch echoed the command, so the guard proves nothing");
    core.shutdown();
}

// ============================================================================

static int runAllTests() {
    UNITY_BEGIN();
    RUN_TEST(test_switch_publish_on_reads_true);
    RUN_TEST(test_switch_publish_off_reads_false);
    RUN_TEST(test_switch_publish_own_payload_on_reads_true);
    RUN_TEST(test_light_publish_json_reads_state_and_brightness);
    RUN_TEST(test_switch_publish_while_link_down_reads_true_at_once);
    RUN_TEST(test_switch_command_on_still_reads_true);
    RUN_TEST(test_switch_command_on_without_echo_still_reads_true);
    return UNITY_END();
}

int main(int argc, char** argv) { return runAllTests(); }

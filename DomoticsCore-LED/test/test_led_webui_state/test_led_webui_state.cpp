/**
 * @file test_led_webui_state.cpp
 * @brief The LED page shows what the LED really does: on/off and effect,
 *        after the page's own controls drive it.
 */

#include <DomoticsCore/Logger.h>  // Required for DLOG macros used in LED.h
#include <DomoticsCore/LEDWebUI.h>
#include <unity.h>
#include <cstring>
#include <map>

using namespace DomoticsCore::Components;

void setUp(void) {}
void tearDown(void) {}

static String post(LEDWebUI& ui, const char* field, const char* value) {
    std::map<String, String> params;
    params[String("field")] = String(field);
    params[String("value")] = String(value);
    return ui.handleWebUIRequest(String("led_dashboard"), String("/api/ui/action"),
                                 String("POST"), params);
}

static bool contains(const String& haystack, const char* needle) {
    return strstr(haystack.c_str(), needle) != nullptr;
}

struct Fixture {
    LEDComponent led;
    LEDWebUI ui;

    Fixture() : ui(&led) {
        led.addSingleLED(2, "Status");
        led.begin();
    }
};

// Scenario: an effect chosen on a LED switched off does not light it
// Given a LED switched off in the web page,
// When the effect "Blink" is chosen,
// Then the LED is still off,
// And the page and the LED agree on on/off.
// Clauses:
//  - Given switched off through the page: enabled_toggle=false posted, and
//    checked to succeed.
//  - When Blink chosen: effect=Blink posted, checked to succeed.
//  - Then the LED still off: getLEDStatus(0) reports "Disabled" (fails
//    today: the effect switches the LED back on).
//  - And the page agrees: the dashboard reports "enabled_toggle":false.
// Cheapest cheat: make the page report true; the LED's own status still fails.
void test_effect_chosen_on_a_switched_off_led_does_not_light_it(void) {
    Fixture f;
    TEST_ASSERT_TRUE(contains(post(f.ui, "enabled_toggle", "false"), "\"success\":true"));
    TEST_ASSERT_TRUE(contains(post(f.ui, "effect", "Blink"), "\"success\":true"));

    String status = f.led.getLEDStatus(0);
    TEST_ASSERT_TRUE_MESSAGE(contains(status, "Disabled"), status.c_str());
    String data = f.ui.getWebUIData(String("led_dashboard"));
    TEST_ASSERT_TRUE_MESSAGE(contains(data, "\"enabled_toggle\":false"), data.c_str());
}

// Scenario: the chosen effect starts with the switch
// Given a LED switched off, the effect "Blink" chosen,
// When the LED is switched on,
// Then the LED blinks.
// Clauses:
//  - Given off, Blink chosen: enabled_toggle=false then effect=Blink posted.
//  - When switched on: enabled_toggle=true posted, checked to succeed.
//  - Then it blinks: getLEDStatus(0) reports "Enabled" and "Effect: Blink";
//    the page names Blink and on too.
// Cheapest cheat: drop the effect on switch-on; "Effect: Blink" then fails.
void test_chosen_effect_starts_with_the_switch(void) {
    Fixture f;
    TEST_ASSERT_TRUE(contains(post(f.ui, "enabled_toggle", "false"), "\"success\":true"));
    TEST_ASSERT_TRUE(contains(post(f.ui, "effect", "Blink"), "\"success\":true"));
    TEST_ASSERT_TRUE(contains(post(f.ui, "enabled_toggle", "true"), "\"success\":true"));

    String status = f.led.getLEDStatus(0);
    TEST_ASSERT_TRUE_MESSAGE(contains(status, "Enabled"), status.c_str());
    TEST_ASSERT_TRUE_MESSAGE(contains(status, "Effect: Blink"), status.c_str());
    String data = f.ui.getWebUIData(String("led_dashboard"));
    TEST_ASSERT_TRUE_MESSAGE(contains(data, "\"enabled_toggle\":true"), data.c_str());
    TEST_ASSERT_TRUE_MESSAGE(contains(data, "\"effect\":\"Blink\""), data.c_str());
}

// Scenario: brightness keeps the effect
// Given a LED switched on with the effect "Pulse",
// When the brightness is set to 77,
// Then the LED still reports the effect "Pulse",
// And the page and the LED name the same effect.
// Clauses:
//  - Given on with Pulse: enabled_toggle=true then effect=Pulse posted.
//  - When brightness 77: brightness=77 posted, checked to succeed.
//  - Then the LED reports Pulse: getLEDStatus(0) holds "Effect: Pulse"
//    (fails today: brightness resets it to Solid).
//  - And the page names the same: dashboard "effect":"Pulse".
// Cheapest cheat: make the page say Solid; the page check then fails.
void test_brightness_keeps_the_effect(void) {
    Fixture f;
    TEST_ASSERT_TRUE(contains(post(f.ui, "enabled_toggle", "true"), "\"success\":true"));
    TEST_ASSERT_TRUE(contains(post(f.ui, "effect", "Pulse"), "\"success\":true"));
    TEST_ASSERT_TRUE(contains(post(f.ui, "brightness", "77"), "\"success\":true"));

    String status = f.led.getLEDStatus(0);
    TEST_ASSERT_TRUE_MESSAGE(contains(status, "Effect: Pulse"), status.c_str());
    String data = f.ui.getWebUIData(String("led_dashboard"));
    TEST_ASSERT_TRUE_MESSAGE(contains(data, "\"effect\":\"Pulse\""), data.c_str());
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_effect_chosen_on_a_switched_off_led_does_not_light_it);
    RUN_TEST(test_chosen_effect_starts_with_the_switch);
    RUN_TEST(test_brightness_keeps_the_effect);
    return UNITY_END();
}

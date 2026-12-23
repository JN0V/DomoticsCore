/**
 * @file test_led_webui_brightness_zero.cpp
 * @brief A LED set to brightness 0 in the web page stays dark whatever its
 *        effect, and the page and the LED agree on that brightness.
 *
 * Drives the page's own handler, then runs the LED's update loop on the
 * stub clock and reads the PWM values the stub HAL recorded for the pin.
 */

#include <DomoticsCore/Logger.h>  // Required for DLOG macros used in LED.h
#include <DomoticsCore/LEDWebUI.h>
#include <unity.h>
#include <cstring>
#include <map>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

static const int kPin = 2;
static const int kDimPin = 3;

void setUp(void) {
    HAL::Platform::setMillisForTest(1000);
}
void tearDown(void) {
    HAL::Platform::resetMillisForTest();
}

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
        led.addSingleLED(kPin, "Status");
        led.begin();
    }
};

// What a pin showed over a run of 50 ms update ticks (one tick per
// update period), the lowest and the highest PWM value written.
struct PinRange { int lowest; int highest; };

static PinRange runTicks(LEDComponent& led, int pin, int ticks) {
    PinRange r{256, -1};
    for (int i = 0; i < ticks; ++i) {
        HAL::Platform::advanceMillisForTest(50);
        led.loop();
        int v = HAL::Platform::lastAnalogWriteValue(pin);
        if (v < r.lowest) r.lowest = v;
        if (v > r.highest) r.highest = v;
    }
    return r;
}

static void assertSuccess(const String& reply) {
    TEST_ASSERT_TRUE_MESSAGE(contains(reply, "\"success\":true"), reply.c_str());
}

// Scenario: brightness 0 is dark with an effect
// Given a LED switched on with the effect "Pulse",
// When the brightness is set to 0,
// Then the LED gives no light,
// And the page and the LED both say brightness 0.
// Clauses:
//  - Given on: enabled_toggle=true posted, checked to succeed.
//  - Given Pulse: effect=Pulse posted, checked to succeed.
//  - When brightness 0: brightness=0 posted, checked to succeed.
//  - Then no light: over 25 ticks (more than one 1 s Pulse cycle) the pin's
//    highest PWM value is 0 (fails today: the effect lifts 0 to 255).
//  - And the LED says 0: getLEDStatus(0) holds "Brightness: 0,".
//  - And the page says 0: the dashboard holds "brightness":0.
// Cheapest cheat: have the page report 0 while the LED runs at 255; the
// pin check fails first.
void test_brightness_zero_is_dark_with_an_effect(void) {
    Fixture f;
    assertSuccess(post(f.ui, "enabled_toggle", "true"));
    assertSuccess(post(f.ui, "effect", "Pulse"));

    assertSuccess(post(f.ui, "brightness", "0"));

    PinRange r = runTicks(f.led, kPin, 25);
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, r.highest, "the LED gives light at brightness 0");
    String status = f.led.getLEDStatus(0);
    TEST_ASSERT_TRUE_MESSAGE(contains(status, "Brightness: 0,"), status.c_str());
    String data = f.ui.getWebUIData(String("led_dashboard"));
    TEST_ASSERT_TRUE_MESSAGE(contains(data, "\"brightness\":0"), data.c_str());
}

// Scenario: an effect chosen at brightness 0 stays dark
// Given a LED switched on at brightness 0,
// When the effect "Pulse" is chosen,
// Then the LED gives no light,
// And the page and the LED both say brightness 0.
// Clauses:
//  - Given on: enabled_toggle=true posted, checked to succeed.
//  - Given brightness 0: brightness=0 posted, checked to succeed.
//  - When Pulse: effect=Pulse posted, checked to succeed.
//  - Then no light: highest PWM value over 25 ticks is 0 (fails today).
//  - And the LED says 0: getLEDStatus(0) holds "Brightness: 0,".
//  - And the page says 0: the dashboard holds "brightness":0.
// Cheapest cheat: ignore the effect while the page brightness is 0 only
// in the page; the LED's status and pin still show 255.
void test_effect_chosen_at_brightness_zero_stays_dark(void) {
    Fixture f;
    assertSuccess(post(f.ui, "enabled_toggle", "true"));
    assertSuccess(post(f.ui, "brightness", "0"));

    assertSuccess(post(f.ui, "effect", "Pulse"));

    PinRange r = runTicks(f.led, kPin, 25);
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, r.highest, "the LED gives light at brightness 0");
    String status = f.led.getLEDStatus(0);
    TEST_ASSERT_TRUE_MESSAGE(contains(status, "Brightness: 0,"), status.c_str());
    String data = f.ui.getWebUIData(String("led_dashboard"));
    TEST_ASSERT_TRUE_MESSAGE(contains(data, "\"brightness\":0"), data.c_str());
}

// Scenario: a LED switched on at brightness 0 stays dark
// Given a LED switched off, brightness 0 and the effect "Pulse" chosen,
// When the LED is switched on,
// Then the LED gives no light.
// Clauses:
//  - Given off: enabled_toggle=false posted, checked to succeed.
//  - Given brightness 0: brightness=0 posted, checked to succeed.
//  - Given Pulse: effect=Pulse posted, checked to succeed.
//  - When switched on: enabled_toggle=true posted, checked to succeed.
//  - Then no light: highest PWM value over 25 ticks is 0 (fails today:
//    switching on starts the effect at 255).
// Cheapest cheat: keep the LED disabled on switch-on; then it would not be
// on, but the Then here asks only darkness, so the cheat costs the other
// scenarios (their LED status must still carry the brightness).
void test_led_switched_on_at_brightness_zero_stays_dark(void) {
    Fixture f;
    assertSuccess(post(f.ui, "enabled_toggle", "false"));
    assertSuccess(post(f.ui, "brightness", "0"));
    assertSuccess(post(f.ui, "effect", "Pulse"));

    assertSuccess(post(f.ui, "enabled_toggle", "true"));

    PinRange r = runTicks(f.led, kPin, 25);
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, r.highest, "the LED gives light at brightness 0");
}

// Scenario: the effect comes back with the brightness
// Given the same LED at brightness 0 (switched off, brightness 0, Pulse
// chosen, then switched on),
// When the brightness is set to 77,
// Then the LED pulses at brightness 77.
// Clauses:
//  - Given the same LED: the posts of the scenario above, each checked.
//  - When brightness 77: brightness=77 posted, checked to succeed.
//  - Then it pulses: over 25 ticks (a full 1 s cycle) the pin both reaches
//    77 (within 3, the sine's rounding) and falls to 0.
//  - At brightness 77, with Pulse: getLEDStatus(0) holds "Brightness: 77,"
//    and "Effect: Pulse"; the page holds "brightness":77.
// Cheapest cheat: keep the LED dark once its brightness was 0; the pin's
// highest value then fails.
void test_effect_comes_back_with_the_brightness(void) {
    Fixture f;
    assertSuccess(post(f.ui, "enabled_toggle", "false"));
    assertSuccess(post(f.ui, "brightness", "0"));
    assertSuccess(post(f.ui, "effect", "Pulse"));
    assertSuccess(post(f.ui, "enabled_toggle", "true"));

    assertSuccess(post(f.ui, "brightness", "77"));

    PinRange r = runTicks(f.led, kPin, 25);
    TEST_ASSERT_INT_WITHIN_MESSAGE(3, 77, r.highest, "the pulse does not peak at 77");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, r.lowest, "the LED does not pulse");
    String status = f.led.getLEDStatus(0);
    TEST_ASSERT_TRUE_MESSAGE(contains(status, "Brightness: 77,"), status.c_str());
    TEST_ASSERT_TRUE_MESSAGE(contains(status, "Effect: Pulse"), status.c_str());
    String data = f.ui.getWebUIData(String("led_dashboard"));
    TEST_ASSERT_TRUE_MESSAGE(contains(data, "\"brightness\":77"), data.c_str());
}

// Scenario: an effect started from code on a new LED still shows
// Given a LED whose brightness was never set,
// When a program starts the effect "Blink" on it,
// Then the LED blinks at its maximum brightness, as today.
// Clauses:
//  - Given never set: fresh LEDs, no setLED call; one at the default
//    maximum 255, one ("Dim") with its own maximum 200, so the LED's
//    maximum differs from the PWM ceiling.
//  - When Blink from code: setLEDEffect(index, Blink, 1000) returns true.
//  - Then it blinks: over 25 ticks each pin reaches its peak and falls to 0.
//  - At its maximum: the default LED peaks at 255 and its status holds
//    "Brightness: 255,"; the Dim LED's status holds "Brightness: 200,"
//    and its pin peaks at 156, map(200,0,255,0,200), as today.
// Cheapest wrong changes: treat brightness 0 as dark everywhere (the
// peaks fail); default to the literal 255 in place of the LED's own
// maximum (the Dim LED's status and peak fail).
void test_effect_started_from_code_on_a_new_led_still_shows(void) {
    LEDComponent led;
    led.addSingleLED(kPin, "Status");
    led.addSingleLED(kDimPin, "Dim", 200);
    led.begin();

    TEST_ASSERT_TRUE(led.setLEDEffect((size_t)0, LEDEffect::Blink, 1000));
    PinRange r = runTicks(led, kPin, 25);
    TEST_ASSERT_EQUAL_INT_MESSAGE(255, r.highest, "the blink does not reach the maximum");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, r.lowest, "the LED does not blink");
    String status = led.getLEDStatus(0);
    TEST_ASSERT_TRUE_MESSAGE(contains(status, "Brightness: 255,"), status.c_str());

    TEST_ASSERT_TRUE(led.setLEDEffect((size_t)1, LEDEffect::Blink, 1000));
    PinRange d = runTicks(led, kDimPin, 25);
    String dimStatus = led.getLEDStatus(1);
    TEST_ASSERT_TRUE_MESSAGE(contains(dimStatus, "Brightness: 200,"), dimStatus.c_str());
    TEST_ASSERT_EQUAL_INT_MESSAGE(156, d.highest, "the blink does not reach the LED's own maximum");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, d.lowest, "the dim LED does not blink");
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_brightness_zero_is_dark_with_an_effect);
    RUN_TEST(test_effect_chosen_at_brightness_zero_stays_dark);
    RUN_TEST(test_led_switched_on_at_brightness_zero_stays_dark);
    RUN_TEST(test_effect_comes_back_with_the_brightness);
    RUN_TEST(test_effect_started_from_code_on_a_new_led_still_shows);
    return UNITY_END();
}

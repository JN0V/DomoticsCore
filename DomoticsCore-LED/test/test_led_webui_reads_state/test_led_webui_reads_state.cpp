/**
 * @file test_led_webui_reads_state.cpp
 * @brief The halves of #432 the acceptance tests leave unchecked: after the
 *        page is added a setLED() from code still lights the LED, a LED
 *        blinking from code is shown as such, a change made by code after
 *        the page set a LED is shown, and the page's own settings (an effect
 *        kept while off, brightness 0) survive choosing another LED.
 */

#include <DomoticsCore/Logger.h>  // Required for DLOG macros used in LED.h
#include <DomoticsCore/LEDWebUI.h>
#include <unity.h>
#include <cstring>
#include <map>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

static const int kStatusPin = 2;

void setUp(void) { HAL::Platform::setMillisForTest(1000); }
void tearDown(void) { HAL::Platform::resetMillisForTest(); }

static String post(LEDWebUI& ui, const char* field, const char* value) {
    std::map<String, String> params;
    params[String("field")] = String(field);
    params[String("value")] = String(value);
    return ui.handleWebUIRequest(String("led_dashboard"), String("/api/ui/action"),
                                 String("POST"), params);
}

static void assertHolds(const String& text, const char* needle) {
    String msg = String("expected ") + needle + " in " + text;
    TEST_ASSERT_TRUE_MESSAGE(strstr(text.c_str(), needle) != nullptr, msg.c_str());
}

struct Fixture {
    LEDComponent led;
    LEDWebUI ui;
    Fixture() : ui(&led) {
        led.addSingleLED(kStatusPin, "Status");
        led.addSingleLED(3, "Desk");
        led.begin();
    }
    String dashboard() { return ui.getWebUIData(String("led_dashboard")); }
    void tick() {
        HAL::Platform::advanceMillisForTest(50);
        led.loop();
    }
};

// "A setLED() on Status after that lights nothing": it lights it now.
void test_setled_after_adding_the_page_lights_the_led(void) {
    Fixture f;
    f.ui.getContextCount();
    TEST_ASSERT_TRUE(f.led.setLED((size_t)0, LEDColor::White(), 200));
    f.tick();
    TEST_ASSERT_EQUAL_INT(200, HAL::Platform::lastAnalogWriteValue(kStatusPin));
    assertHolds(f.dashboard(), "\"enabled_toggle\":true");
}

// A LED blinking from code is shown on, with its effect.
void test_a_blinking_led_is_shown_blinking(void) {
    Fixture f;
    TEST_ASSERT_TRUE(f.led.setLEDEffect((size_t)0, LEDEffect::Blink, 1000));
    f.ui.getContextCount();
    String data = f.dashboard();
    assertHolds(data, "\"enabled_toggle\":true");
    assertHolds(data, "\"effect\":\"Blink\"");
}

// The page switched Status on; code then sets it to 200: the page shows 200.
void test_a_change_from_code_after_the_page_is_shown(void) {
    Fixture f;
    f.ui.getContextCount();
    post(f.ui, "enabled_toggle", "true");
    TEST_ASSERT_TRUE(f.led.setLED((size_t)0, LEDColor::White(), 200));
    String data = f.dashboard();
    assertHolds(data, "\"enabled_toggle\":true");
    assertHolds(data, "\"brightness\":200");

    TEST_ASSERT_TRUE(f.led.enableLED((size_t)0, false));
    assertHolds(f.dashboard(), "\"enabled_toggle\":false");
}

// A brightness moved on a LED lit from code keeps it lit, at the new value.
void test_brightness_on_a_led_lit_from_code_keeps_it_lit(void) {
    Fixture f;
    TEST_ASSERT_TRUE(f.led.setLED((size_t)0, LEDColor::White(), 200));
    f.ui.getContextCount();
    TEST_ASSERT_TRUE(strstr(post(f.ui, "brightness", "90").c_str(), "\"success\":true") != nullptr);
    f.tick();
    TEST_ASSERT_EQUAL_INT(90, HAL::Platform::lastAnalogWriteValue(kStatusPin));
}

// Page on at brightness 0 with Pulse: the LED alone cannot tell the effect,
// the page keeps it across choosing another LED and back.
void test_page_settings_at_brightness_zero_survive_a_choice(void) {
    Fixture f;
    f.ui.getContextCount();
    post(f.ui, "enabled_toggle", "true");
    post(f.ui, "effect", "Pulse");
    post(f.ui, "brightness", "0");
    post(f.ui, "led_select", "Desk");
    post(f.ui, "led_select", "Status");
    String data = f.dashboard();
    assertHolds(data, "\"enabled_toggle\":true");
    assertHolds(data, "\"brightness\":0");
    assertHolds(data, "\"effect\":\"Pulse\"");
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_setled_after_adding_the_page_lights_the_led);
    RUN_TEST(test_a_blinking_led_is_shown_blinking);
    RUN_TEST(test_a_change_from_code_after_the_page_is_shown);
    RUN_TEST(test_brightness_on_a_led_lit_from_code_keeps_it_lit);
    RUN_TEST(test_page_settings_at_brightness_zero_survive_a_choice);
    return UNITY_END();
}

/**
 * @file test_led_webui_sync.cpp
 * @brief The halves of #388 the acceptance tests leave unchecked: the new
 *        brightness is applied with the effect kept, and a LED switched off
 *        stays dark through the loop whatever the page sets meanwhile.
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

// Second case of the issue: "keeps pulsing, at the new brightness".
void test_brightness_is_applied_with_the_effect(void) {
    Fixture f;
    post(f.ui, "enabled_toggle", "true");
    post(f.ui, "effect", "Pulse");
    TEST_ASSERT_TRUE(contains(post(f.ui, "brightness", "77"), "\"success\":true"));

    String status = f.led.getLEDStatus(0);
    TEST_ASSERT_TRUE_MESSAGE(contains(status, "Enabled"), status.c_str());
    TEST_ASSERT_TRUE_MESSAGE(contains(status, "Brightness: 77"), status.c_str());
    TEST_ASSERT_TRUE_MESSAGE(contains(status, "Effect: Pulse"), status.c_str());
    String data = f.ui.getWebUIData(String("led_dashboard"));
    TEST_ASSERT_TRUE_MESSAGE(contains(data, "\"brightness\":77"), data.c_str());
}

// Brightness moved on a LED switched off keeps it off, and the chosen
// effect still starts with the switch at that brightness.
void test_brightness_on_a_switched_off_led_keeps_it_dark(void) {
    Fixture f;
    post(f.ui, "enabled_toggle", "false");
    post(f.ui, "effect", "Blink");
    post(f.ui, "brightness", "77");
    TEST_ASSERT_TRUE(contains(f.led.getLEDStatus(0), "Disabled"));

    post(f.ui, "enabled_toggle", "true");
    String status = f.led.getLEDStatus(0);
    TEST_ASSERT_TRUE_MESSAGE(contains(status, "Brightness: 77"), status.c_str());
    TEST_ASSERT_TRUE_MESSAGE(contains(status, "Effect: Blink"), status.c_str());
}

// The loop runs on: a LED switched off with an effect chosen is not lit by it.
void test_switched_off_led_stays_off_through_the_loop(void) {
    Fixture f;
    post(f.ui, "enabled_toggle", "false");
    post(f.ui, "effect", "Blink");
    for (int i = 0; i < 5; ++i) f.led.loop();
    TEST_ASSERT_TRUE(contains(f.led.getLEDStatus(0), "Disabled"));
    TEST_ASSERT_TRUE(contains(f.ui.getWebUIData(String("led_status")), "\"state\":\"OFF\""));
}

// Switching back to Solid on a LED that is on stops the effect.
void test_solid_stops_the_effect(void) {
    Fixture f;
    post(f.ui, "enabled_toggle", "true");
    post(f.ui, "effect", "Pulse");
    post(f.ui, "effect", "Solid");
    String status = f.led.getLEDStatus(0);
    TEST_ASSERT_TRUE_MESSAGE(contains(status, "Enabled"), status.c_str());
    TEST_ASSERT_TRUE_MESSAGE(contains(status, "Effect: Solid"), status.c_str());
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_brightness_is_applied_with_the_effect);
    RUN_TEST(test_brightness_on_a_switched_off_led_keeps_it_dark);
    RUN_TEST(test_switched_off_led_stays_off_through_the_loop);
    RUN_TEST(test_solid_stops_the_effect);
    return UNITY_END();
}

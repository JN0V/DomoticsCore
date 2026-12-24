/**
 * @file test_led_webui_shows_state.cpp
 * @brief The LED page shows the LEDs as they are and changes nothing by
 *        itself: adding it, opening it or choosing a LED leaves every LED
 *        as the application or the page left it.
 *
 * Adding the page is modelled as the web interface does on registration,
 * the first build of its contexts (getContextCount); opening it, as the
 * browser does, by reading the data of both contexts. The LEDs' update loop
 * is then run on the stub clock and the PWM values the stub HAL recorded
 * for each pin are read, as test_led_webui_brightness_zero does.
 */

#include <DomoticsCore/Logger.h>  // Required for DLOG macros used in LED.h
#include <DomoticsCore/LEDWebUI.h>
#include <unity.h>
#include <cstring>
#include <map>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

static const int kStatusPin = 2;
static const int kDeskPin = 3;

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

static void assertSuccess(const String& reply) {
    TEST_ASSERT_TRUE_MESSAGE(contains(reply, "\"success\":true"), reply.c_str());
}

static void assertHolds(const String& text, const char* needle) {
    String msg = String("expected ") + needle + " in " + text;
    TEST_ASSERT_TRUE_MESSAGE(contains(text, needle), msg.c_str());
}

// Two single LEDs, Status (index 0) and Desk (index 1), up and running,
// the page built on them but not yet added to the web interface.
struct Fixture {
    LEDComponent led;
    LEDWebUI ui;

    Fixture() : ui(&led) {
        led.addSingleLED(kStatusPin, "Status");
        led.addSingleLED(kDeskPin, "Desk");
        led.begin();
    }

    // The web interface reads the page's contexts when it is added.
    void addPage() { ui.getContextCount(); }

    // The browser opening the page reads the data of both its contexts.
    void openPage() {
        ui.getWebUIContext(String("led_dashboard"));
        ui.getWebUIData(String("led_status"));
        ui.getWebUIData(String("led_dashboard"));
    }
};

// What a pin showed over a run of 50 ms update ticks, the lowest and the
// highest PWM value written.
struct PinRange { int lowest; int highest; };

static void runTicks(LEDComponent& led, int ticks, PinRange& status, PinRange& desk) {
    status = PinRange{256, -1};
    desk = PinRange{256, -1};
    for (int i = 0; i < ticks; ++i) {
        HAL::Platform::advanceMillisForTest(50);
        led.loop();
        int s = HAL::Platform::lastAnalogWriteValue(kStatusPin);
        int d = HAL::Platform::lastAnalogWriteValue(kDeskPin);
        if (s < status.lowest) status.lowest = s;
        if (s > status.highest) status.highest = s;
        if (d < desk.lowest) desk.lowest = d;
        if (d > desk.highest) desk.highest = d;
    }
}

// Scenario: Adding changes nothing (Status blinking)
// Given Status blinking from the application,
// When the page is added then opened,
// Then Status goes on blinking as before.
// Clauses:
//  - Given blinking from the application: setLEDEffect(0, Blink, 1000) from
//    code, returning true; the page has not posted anything.
//  - When added then opened: the contexts built, then both contexts' data read.
//  - Then it goes on blinking: over 25 ticks (more than one 1 s cycle) the
//    Status pin reaches 255 and falls to 0 (fails today: adding the page
//    forces it off, the pin stays at 0).
// Cheapest wrong change: force it off then light it steady at 128; the
// pin then never falls to 0, nor reaches 255.
void test_adding_the_page_keeps_a_blinking_led_blinking(void) {
    Fixture f;
    TEST_ASSERT_TRUE(f.led.setLEDEffect((size_t)0, LEDEffect::Blink, 1000));

    f.addPage();
    f.openPage();

    PinRange status, desk;
    runTicks(f.led, 25, status, desk);
    TEST_ASSERT_EQUAL_INT_MESSAGE(255, status.highest, "Status no longer blinks at its brightness");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, status.lowest, "Status no longer blinks");
}

// Scenario: Adding changes nothing (Status steady at 200)
// Given Status steady at 200 from the application,
// When the page is added then opened,
// Then Status stays steady at 200 as before.
// Clauses:
//  - Given steady at 200: setLED(0, White, 200) from code, returning true.
//  - When added then opened: the contexts built, then both contexts' data read.
//  - Then steady at 200: over 25 ticks the Status pin's lowest and highest
//    values are both 200 (fails today: the pin is 0).
// Cheapest wrong change: relight it at the page's 128; both bounds fail.
void test_adding_the_page_keeps_a_steady_led_at_200(void) {
    Fixture f;
    TEST_ASSERT_TRUE(f.led.setLED((size_t)0, LEDColor::White(), 200));

    f.addPage();
    f.openPage();

    PinRange status, desk;
    runTicks(f.led, 25, status, desk);
    TEST_ASSERT_EQUAL_INT_MESSAGE(200, status.lowest, "Status is no longer steady at 200");
    TEST_ASSERT_EQUAL_INT_MESSAGE(200, status.highest, "Status is no longer steady at 200");
}

// Scenario: Opening shows it
// Given Status steady at 200 from the application,
// When the page is added then opened,
// Then it shows Status on, 200, Solid.
// Clauses:
//  - Given steady at 200: setLED(0, White, 200) from code, returning true.
//  - When added then opened: the contexts built, then the data read.
//  - Then on: the dashboard holds "enabled_toggle":true (fails today: false)
//    and the status badge "state":"ON".
//  - 200: the dashboard holds "brightness":200 (today 128).
//  - Solid: the dashboard holds "effect":"Solid".
//  - Status: the dashboard holds "led_select":"Status".
// Cheapest wrong change: report on while keeping 128; the brightness fails.
void test_opening_the_page_shows_a_led_lit_from_code(void) {
    Fixture f;
    TEST_ASSERT_TRUE(f.led.setLED((size_t)0, LEDColor::White(), 200));

    f.addPage();
    String data = f.ui.getWebUIData(String("led_dashboard"));
    String badge = f.ui.getWebUIData(String("led_status"));

    assertHolds(data, "\"enabled_toggle\":true");
    assertHolds(data, "\"brightness\":200");
    assertHolds(data, "\"effect\":\"Solid\"");
    assertHolds(data, "\"led_select\":\"Status\"");
    assertHolds(badge, "\"state\":\"ON\"");
}

// Scenario: Dark LED chosen
// Given Status switched on in the page and Desk never lit,
// When Desk is chosen,
// Then the page shows it off, and neither LED changes.
// Clauses:
//  - Given the page added, Status switched on in it: enabled_toggle=true
//    posted, checked to succeed (Status lit white at 128).
//  - Given Desk never lit: no code touches index 1.
//  - When Desk chosen: led_select=Desk posted, checked to succeed.
//  - Then the page shows Desk: "led_select":"Desk".
//  - Off: "enabled_toggle":false (fails today: the page still says true).
//  - Neither LED changes: over 25 ticks the Status pin stays at 128 and
//    the Desk pin at 0.
// Cheapest wrong change: switch Status off on the choice so the page is
// right; the Status pin then fails.
void test_choosing_a_dark_led_shows_it_off_and_changes_nothing(void) {
    Fixture f;
    f.addPage();
    f.openPage();
    assertSuccess(post(f.ui, "enabled_toggle", "true"));

    assertSuccess(post(f.ui, "led_select", "Desk"));

    String data = f.ui.getWebUIData(String("led_dashboard"));
    assertHolds(data, "\"led_select\":\"Desk\"");
    assertHolds(data, "\"enabled_toggle\":false");
    PinRange status, desk;
    runTicks(f.led, 25, status, desk);
    TEST_ASSERT_EQUAL_INT_MESSAGE(128, status.lowest, "Status changed when Desk was chosen");
    TEST_ASSERT_EQUAL_INT_MESSAGE(128, status.highest, "Status changed when Desk was chosen");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, desk.highest, "Desk lit when chosen");
}

// Scenario: Lit LED chosen
// Given Desk steady at 200 from the application,
// When it is chosen,
// Then the page shows it on, 200, Solid, and neither LED changes.
// Clauses:
//  - Given the page added and opened, its effect set to Pulse while Status
//    (off) is selected: effect=Pulse posted, checked to succeed. So the
//    page's own effect is not Solid, and showing it instead of Desk's
//    fails the Solid check. Status stays dark (switched off).
//  - Given Desk lit from code after that: setLED(1, White, 200) returning
//    true.
//  - When chosen: led_select=Desk posted, checked to succeed.
//  - Then on, 200, Solid: the dashboard holds "led_select":"Desk",
//    "enabled_toggle":true (fails today: false), "brightness":200 (today
//    128), "effect":"Solid" (the page's own effect is Pulse).
//  - Neither LED changes: over 25 ticks the Desk pin stays at 200 and
//    the Status pin at 0.
// Cheapest wrong change: read on/off and brightness from Desk, keep the
// page's own effect; the Solid check fails on Pulse.
void test_choosing_a_lit_led_shows_it_on_and_changes_nothing(void) {
    Fixture f;
    f.addPage();
    f.openPage();
    assertSuccess(post(f.ui, "effect", "Pulse"));
    TEST_ASSERT_TRUE(f.led.setLED((size_t)1, LEDColor::White(), 200));

    assertSuccess(post(f.ui, "led_select", "Desk"));

    String data = f.ui.getWebUIData(String("led_dashboard"));
    assertHolds(data, "\"led_select\":\"Desk\"");
    assertHolds(data, "\"enabled_toggle\":true");
    assertHolds(data, "\"brightness\":200");
    assertHolds(data, "\"effect\":\"Solid\"");
    PinRange status, desk;
    runTicks(f.led, 25, status, desk);
    TEST_ASSERT_EQUAL_INT_MESSAGE(200, desk.lowest, "Desk changed when chosen");
    TEST_ASSERT_EQUAL_INT_MESSAGE(200, desk.highest, "Desk changed when chosen");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, status.highest, "Status lit when Desk was chosen");
}

// Scenario: Back to the first (kept as today)
// Given Status on at 77 with Pulse, set in the page,
// When Desk then Status are chosen,
// Then the page shows Status on, 77, Pulse.
// Clauses:
//  - Given set in the page: the page added and opened, then
//    enabled_toggle=true, brightness=77, effect=Pulse posted, each checked.
//  - When Desk then Status: led_select=Desk, then led_select=Status posted,
//    each checked to succeed.
//  - Then Status: "led_select":"Status"; on: "enabled_toggle":true;
//    77: "brightness":77; Pulse: "effect":"Pulse".
// Cheapest wrong change: show Desk's state left over after going back
// (off); the on and the brightness fail.
void test_going_back_to_the_first_led_shows_its_state(void) {
    Fixture f;
    f.addPage();
    f.openPage();
    assertSuccess(post(f.ui, "enabled_toggle", "true"));
    assertSuccess(post(f.ui, "brightness", "77"));
    assertSuccess(post(f.ui, "effect", "Pulse"));

    assertSuccess(post(f.ui, "led_select", "Desk"));
    assertSuccess(post(f.ui, "led_select", "Status"));

    String data = f.ui.getWebUIData(String("led_dashboard"));
    assertHolds(data, "\"led_select\":\"Status\"");
    assertHolds(data, "\"enabled_toggle\":true");
    assertHolds(data, "\"brightness\":77");
    assertHolds(data, "\"effect\":\"Pulse\"");
}

// Scenario: LED never lit (kept as today)
// Given a LED no code has lit,
// When the page is opened,
// Then it shows it off, and switching it on lights it at 128, as today.
// Clauses:
//  - Given never lit: fresh LEDs, no setLED nor setLEDEffect call.
//  - When opened: the page added, then the data of both contexts read.
//  - Then off: the dashboard holds "led_select":"Status" and
//    "enabled_toggle":false, the badge "state":"OFF".
//  - Switching on: enabled_toggle=true posted, checked to succeed.
//  - Lights it at 128: over 25 ticks the Status pin stays at 128.
// Cheapest wrong change: show a never-lit LED on (its component flag is
// enabled); the off check fails.
void test_a_led_never_lit_shows_off_and_lights_at_128(void) {
    Fixture f;
    f.addPage();
    String data = f.ui.getWebUIData(String("led_dashboard"));
    String badge = f.ui.getWebUIData(String("led_status"));

    assertHolds(data, "\"led_select\":\"Status\"");
    assertHolds(data, "\"enabled_toggle\":false");
    assertHolds(badge, "\"state\":\"OFF\"");

    assertSuccess(post(f.ui, "enabled_toggle", "true"));
    PinRange status, desk;
    runTicks(f.led, 25, status, desk);
    TEST_ASSERT_EQUAL_INT_MESSAGE(128, status.lowest, "switched on, Status is not at 128");
    TEST_ASSERT_EQUAL_INT_MESSAGE(128, status.highest, "switched on, Status is not at 128");
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_adding_the_page_keeps_a_blinking_led_blinking);
    RUN_TEST(test_adding_the_page_keeps_a_steady_led_at_200);
    RUN_TEST(test_opening_the_page_shows_a_led_lit_from_code);
    RUN_TEST(test_choosing_a_dark_led_shows_it_off_and_changes_nothing);
    RUN_TEST(test_choosing_a_lit_led_shows_it_on_and_changes_nothing);
    RUN_TEST(test_going_back_to_the_first_led_shows_its_state);
    RUN_TEST(test_a_led_never_lit_shows_off_and_lights_at_128);
    return UNITY_END();
}

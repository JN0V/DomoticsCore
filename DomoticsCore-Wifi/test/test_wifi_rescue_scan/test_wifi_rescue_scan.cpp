// The search beside the rescue AP, the scan parameters it sets (#555).
//
// Wifi_ESP32.h is not compiled natively; the parameters it gives the IDF come
// from WiFiHAL::RescueScanDwell, which this suite drives with a radio of its
// own: a struct laid out as ESP-IDF's wifi_scan_default_params_t, and get/set
// functions standing for esp_wifi_get/set_scan_parameters().

#include <unity.h>
#include <DomoticsCore/WifiRescueScan.h>

using DomoticsCore::HAL::WiFiHAL::RescueScanDwell;
using DomoticsCore::HAL::WiFiHAL::RESCUE_HOME_CHANNEL_DWELL_MS;

namespace {

struct FakeScanTime {
    struct { uint32_t min; uint32_t max; } active;
    uint32_t passive;
};
struct FakeScanParams {
    FakeScanTime scan_time;
    uint8_t home_chan_dwell_time;
};

// The radio's current parameters, and its calls.
FakeScanParams radio;
unsigned sets = 0;
bool setFails = false;
bool getFails = false;

bool get(FakeScanParams* p) {
    if (getFails) return false;
    *p = radio;
    return true;
}
bool set(const FakeScanParams* p) {
    ++sets;
    if (setFails) return false;
    radio = *p;
    return true;
}

// Parameters an application set for its own scans.
FakeScanParams appOwn() {
    FakeScanParams p = {};
    p.scan_time.active.min = 40;
    p.scan_time.active.max = 90;
    p.scan_time.passive = 200;
    p.home_chan_dwell_time = 50;
    return p;
}

void assertSame(const FakeScanParams& want, const FakeScanParams& got) {
    TEST_ASSERT_EQUAL_UINT32(want.scan_time.active.min, got.scan_time.active.min);
    TEST_ASSERT_EQUAL_UINT32(want.scan_time.active.max, got.scan_time.active.max);
    TEST_ASSERT_EQUAL_UINT32(want.scan_time.passive, got.scan_time.passive);
    TEST_ASSERT_EQUAL_UINT8(want.home_chan_dwell_time, got.home_chan_dwell_time);
}

} // namespace

void setUp(void) {
    radio = FakeScanParams{};
    sets = 0;
    setFails = false;
    getFails = false;
}
void tearDown(void) {}

// Given the IDF's defaults (all 0, 30 ms of home channel)
// When a search starts beside the rescue AP
// Then it returns to the AP's channel for 150 ms between two channels.
void test_a_search_beside_the_ap_stays_150_ms_on_its_channel(void) {
    RescueScanDwell<FakeScanParams> dwell;
    dwell.apply(true, get, set);
    TEST_ASSERT_EQUAL_UINT8(150, RESCUE_HOME_CHANNEL_DWELL_MS);
    TEST_ASSERT_EQUAL_UINT8(150, radio.home_chan_dwell_time);
    TEST_ASSERT_TRUE(dwell.on());
}

// Given parameters the application set itself
// When a rescue episode passes (a search beside the AP, then one without)
// Then only the dwell time changed meanwhile, and the application's own
//   parameters are back after it, not the IDF's defaults.
void test_the_application_own_parameters_come_back_after_the_ap(void) {
    radio = appOwn();
    RescueScanDwell<FakeScanParams> dwell;

    dwell.apply(true, get, set);
    FakeScanParams during = appOwn();
    during.home_chan_dwell_time = 150;
    assertSame(during, radio);

    dwell.apply(true, get, set); // the next search beside the AP
    assertSame(during, radio);
    TEST_ASSERT_EQUAL_UINT(1, sets);

    dwell.apply(false, get, set);
    assertSame(appOwn(), radio);
    TEST_ASSERT_FALSE(dwell.on());
}

// Given no AP open
// When the device searches
// Then the parameters are not touched.
void test_a_search_without_the_ap_touches_nothing(void) {
    radio = appOwn();
    RescueScanDwell<FakeScanParams> dwell;
    dwell.apply(false, get, set);
    dwell.apply(false, get, set);
    TEST_ASSERT_EQUAL_UINT(0, sets);
    assertSame(appOwn(), radio);
}

// Given the radio refuses
// Then nothing is held as set: the next search tries again, and a refused
//   read sets nothing (it would lose the application's parameters).
void test_a_refusal_is_tried_again(void) {
    radio = appOwn();
    RescueScanDwell<FakeScanParams> dwell;

    getFails = true;
    dwell.apply(true, get, set);
    TEST_ASSERT_EQUAL_UINT(0, sets);
    TEST_ASSERT_FALSE(dwell.on());
    getFails = false;

    setFails = true;
    dwell.apply(true, get, set);
    TEST_ASSERT_FALSE(dwell.on());
    setFails = false;

    dwell.apply(true, get, set);
    TEST_ASSERT_TRUE(dwell.on());
    TEST_ASSERT_EQUAL_UINT8(150, radio.home_chan_dwell_time);

    setFails = true;
    dwell.apply(false, get, set);
    TEST_ASSERT_TRUE(dwell.on());
    setFails = false;
    dwell.apply(false, get, set);
    assertSame(appOwn(), radio);
}

// Two rescue episodes: the second keeps what the application set between them.
void test_each_episode_keeps_what_is_in_place_when_it_starts(void) {
    RescueScanDwell<FakeScanParams> dwell;
    dwell.apply(true, get, set);
    dwell.apply(false, get, set);
    assertSame(FakeScanParams{}, radio);

    radio = appOwn();
    dwell.apply(true, get, set);
    TEST_ASSERT_EQUAL_UINT8(150, radio.home_chan_dwell_time);
    dwell.apply(false, get, set);
    assertSame(appOwn(), radio);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_a_search_beside_the_ap_stays_150_ms_on_its_channel);
    RUN_TEST(test_the_application_own_parameters_come_back_after_the_ap);
    RUN_TEST(test_a_search_without_the_ap_touches_nothing);
    RUN_TEST(test_a_refusal_is_tried_again);
    RUN_TEST(test_each_episode_keeps_what_is_in_place_when_it_starts);
    return UNITY_END();
}

// LO-10 — the connection status text in the ESP8266 core 3.1.2 numbering.
//
// Built with -DDOMOTICS_WIFI_STUB_ESP8266_STATUS (this project's
// platformio.ini): the stub's WL_* constants take the ESP8266 values, so a raw
// status of 6 is WL_WRONG_PASSWORD and 7 is WL_DISCONNECTED, as on the board.
// The ESP32 numbering is pinned by test_wifi_behaviour, in the component's own
// native environment.

#include <unity.h>
#include <DomoticsCore/Wifi.h>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

void setUp(void) { HAL::WiFiImpl::resetWifiStateForTest(); }
void tearDown(void) { HAL::WiFiImpl::resetWifiStateForTest(); }

static String statusFor(uint8_t raw) {
    WifiComponent wifi;
    HAL::WiFiImpl::setRawStatusForTest(raw);
    return wifi.getConnectionStatus();
}

void test_stub_takes_the_esp8266_numbering(void) {
    TEST_ASSERT_EQUAL_UINT8(6, WL_WRONG_PASSWORD);
    TEST_ASSERT_EQUAL_UINT8(7, WL_DISCONNECTED);
    TEST_ASSERT_EQUAL_UINT8(3, WL_CONNECTED);
}

void test_wrong_password_at_6_reads_wrong_password(void) {
    TEST_ASSERT_EQUAL_STRING("Wrong password", statusFor(6).c_str());
    TEST_ASSERT_EQUAL_STRING("Wrong password", statusFor(WL_WRONG_PASSWORD).c_str());
}

void test_disconnect_at_7_reads_disconnected(void) {
    TEST_ASSERT_EQUAL_STRING("Disconnected", statusFor(7).c_str());
    TEST_ASSERT_EQUAL_STRING("Disconnected", statusFor(WL_DISCONNECTED).c_str());
}

void test_connected_at_3_reads_connected(void) {
    TEST_ASSERT_EQUAL_STRING("Connected", statusFor(3).c_str());
}

void test_other_named_values_keep_their_text(void) {
    const char* byNumber[] = {"Idle", "SSID not available", "Scan completed", "Connected",
                              "Connection failed", "Connection lost"};
    for (uint8_t raw = 0; raw <= 5; ++raw) {
        TEST_ASSERT_EQUAL_STRING(byNumber[raw], statusFor(raw).c_str());
    }
}

void test_unnamed_value_reads_unknown(void) {
    TEST_ASSERT_EQUAL_STRING("Unknown (255)", statusFor(WL_NO_SHIELD).c_str());
    TEST_ASSERT_EQUAL_STRING("Unknown (8)", statusFor(8).c_str());
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_stub_takes_the_esp8266_numbering);
    RUN_TEST(test_wrong_password_at_6_reads_wrong_password);
    RUN_TEST(test_disconnect_at_7_reads_disconnected);
    RUN_TEST(test_connected_at_3_reads_connected);
    RUN_TEST(test_other_named_values_keep_their_text);
    RUN_TEST(test_unnamed_value_reads_unknown);
    return UNITY_END();
}

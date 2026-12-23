/**
 * @file test_ota_hand_check_answers.cpp
 * @brief Native tests for #408: keeping the restart message past the hourly
 *        check must not silence a check asked by hand, nor the automatic
 *        check when nothing awaits a restart.
 */

#include <unity.h>
#include <DomoticsCore/Core.h>
#include <DomoticsCore/OTA.h>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

namespace {
const char* const NO_URL = "No update URL configured";
}

void setUp() {}

void tearDown() {
    HAL::Platform::resetMillisForTest();
}

// Scenario: a check asked by hand still answers.
// Given a component with no update address and nothing installed, running
// past two hourly checks, when a check is asked by hand, then the status
// reads "No update URL configured".
void test_ota_hand_check_answers_with_no_address() {
    HAL::Platform::setMillisForTest(1000);
    OTAComponent ota;
    TEST_ASSERT_TRUE(ota.getConfig().updateUrl.isEmpty());
    TEST_ASSERT_TRUE(ota.getConfig().manifestUrl.isEmpty());
    ota.begin();
    ota.loop();
    TEST_ASSERT_EQUAL_STRING("Idle", ota.getLastResult().c_str());

    TEST_ASSERT_TRUE(ota.triggerImmediateCheck());
    HAL::Platform::advanceMillisForTest(10);
    ota.loop();
    TEST_ASSERT_EQUAL_STRING(NO_URL, ota.getLastResult().c_str());
}

// With nothing installed, the automatic check still reports the missing
// address after its hour, as before #408.
void test_ota_automatic_check_still_reports_when_nothing_installed() {
    HAL::Platform::setMillisForTest(1000);
    OTAComponent ota;
    ota.begin();
    HAL::Platform::advanceMillisForTest(3600001);
    ota.loop();
    TEST_ASSERT_EQUAL_STRING(NO_URL, ota.getLastResult().c_str());
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_ota_hand_check_answers_with_no_address);
    RUN_TEST(test_ota_automatic_check_still_reports_when_nothing_installed);
    return UNITY_END();
}

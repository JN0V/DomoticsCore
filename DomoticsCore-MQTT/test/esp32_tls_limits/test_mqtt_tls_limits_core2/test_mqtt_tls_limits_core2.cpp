/**
 * @file test_mqtt_tls_limits_core2.cpp
 * @brief The ESP32 MQTT client's TLS limits on Arduino core 2 (issue #515).
 *
 * The checks are in ../tls_limits_checks.h; this suite's esp_arduino_version.h
 * picks the core.
 */

#include <unity.h>  // here, so the library finder sees it
#include <esp_arduino_version.h>
static_assert(ESP_ARDUINO_VERSION_MAJOR == 2, "this suite's own esp_arduino_version.h");

#include "tls_limits_checks.h"

int main(int, char**) { return runTlsLimitsChecks(); }

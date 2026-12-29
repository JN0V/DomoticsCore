/**
 * @file test_mqtt_dns_cache_core3.cpp
 * @brief The broker's lookup and lwIP's DNS cache on Arduino core 3 (issue #577).
 *
 * The checks are in ../dns_cache_checks.h; this suite's esp_arduino_version.h
 * picks the core.
 */

#include <unity.h>  // here, so the library finder sees it
#include <esp_arduino_version.h>
static_assert(ESP_ARDUINO_VERSION_MAJOR == 3, "this suite's own esp_arduino_version.h");

#include "dns_cache_checks.h"

int main(int, char**) { return runDnsCacheChecks(); }

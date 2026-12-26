#pragma once

// Fake of the Arduino core's WiFiClient, for esp32_fakes.h's suites.

#include <cstddef>
#include <cstdint>
#include <esp_arduino_version.h>
#include "esp32_fakes.h"

class Client {
public:
    virtual ~Client() = default;
};

class WiFiClient : public Client {
public:
    int fd() const { return -1; }
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    // NetworkClient: the TCP wait, in ms.
    void setConnectionTimeout(uint32_t milliseconds) {
        esp32_fakes::calls.connectionTimeoutMs = static_cast<long>(milliseconds);
    }
    // Stream's: a read's wait, in ms; it does not reach the TCP connect.
    void setTimeout(unsigned long milliseconds) {
        esp32_fakes::calls.streamTimeoutMs = static_cast<long>(milliseconds);
    }
#else
    // Core 2.x hides Stream's: the TCP wait, in seconds.
    int setTimeout(uint32_t seconds) {
        esp32_fakes::calls.tcpTimeoutSeconds = static_cast<long>(seconds);
        return 0;
    }
#endif
};

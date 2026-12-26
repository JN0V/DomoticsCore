#pragma once

// Fake of the Arduino core's WiFiClientSecure, for esp32_fakes.h's suites.

#include <WiFiClient.h>

class WiFiClientSecure : public WiFiClient {
public:
    void setCACert(const char* rootCA) { esp32_fakes::calls.caCert = rootCA; }
    // In seconds on every core.
    void setHandshakeTimeout(unsigned long handshakeTimeout) {
        esp32_fakes::calls.handshakeTimeoutSeconds = static_cast<long>(handshakeTimeout);
    }
    int lastError(char* buf, const size_t size) {
        if (buf && size) buf[0] = '\0';
        return 0;
    }
};

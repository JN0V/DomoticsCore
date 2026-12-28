#pragma once

// Fake of PubSubClient, for esp32_fakes.h's suites: the calls MQTT_ESP32.h makes.

#include <cstdint>
#include <WiFiClient.h>
#include "esp32_fakes.h"

class PubSubClient {
public:
    explicit PubSubClient(Client& client) : client_(&client) {}
    bool connect(const char*) { return traceConnect(); }
    bool connect(const char*, const char*, const char*) { return traceConnect(); }
    bool connect(const char*, const char*, const char*, const char*, uint8_t, bool, const char*) { return traceConnect(); }
    void disconnect() {}
    bool loop() { return false; }
    bool publish(const char*, const uint8_t*, unsigned int, bool) { return false; }
    bool subscribe(const char*, uint8_t) { return false; }
    bool unsubscribe(const char*) { return false; }
    PubSubClient& setServer(const char*, uint16_t) { return *this; }
    PubSubClient& setCallback(void (*)(char*, uint8_t*, unsigned int)) { return *this; }
    PubSubClient& setKeepAlive(uint16_t) { return *this; }
    PubSubClient& setSocketTimeout(uint16_t timeout) {
        esp32_fakes::calls.socketTimeoutSeconds = timeout;
        return *this;
    }
    bool setBufferSize(uint16_t size) { bufferSize_ = size; return true; }
    uint16_t getBufferSize() { return bufferSize_; }
    int state() { return -1; }
    bool connected() { return false; }

private:
    // The real one asks the broker's name here, through the core's hostByName().
    bool traceConnect() {
        esp32_fakes::calls.trace += "connect ";
        return false;
    }
    Client* client_;
    uint16_t bufferSize_ = 256;
};

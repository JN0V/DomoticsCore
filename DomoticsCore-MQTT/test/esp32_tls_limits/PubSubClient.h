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
    PubSubClient& setServer(const char* domain, uint16_t port) {
        domain_ = domain;
        port_ = port;
        return *this;
    }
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
    // As PubSubClient 2.8: the transport connects to the broker's name; the
    // broker's CONNACK never comes here.
    bool traceConnect() {
        esp32_fakes::calls.trace += "connect ";
        if (!client_->connected() && domain_) client_->connect(domain_, port_);
        return false;
    }
    Client* client_;
    const char* domain_ = nullptr;
    uint16_t port_ = 0;
    uint16_t bufferSize_ = 256;
};

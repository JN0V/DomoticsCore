#pragma once

// Fake of the Arduino core's WiFiClient, for esp32_fakes.h's suites.

#include <cstddef>
#include <cstdint>
#include <string>
#include <esp_arduino_version.h>
#include "IPAddress.h"
#include "esp32_fakes.h"
#if ESP_ARDUINO_VERSION_MAJOR >= 3
#include "Network.h"
#endif

// Arduino's Client: the calls PubSubClient makes.
class Client {
public:
    virtual ~Client() = default;
    virtual int connect(IPAddress ip, uint16_t port) = 0;
    virtual int connect(const char* host, uint16_t port) = 0;
    virtual size_t write(uint8_t) = 0;
    virtual size_t write(const uint8_t* buf, size_t size) = 0;
    virtual int available() = 0;
    virtual int read() = 0;
    virtual int read(uint8_t* buf, size_t size) = 0;
    virtual int peek() = 0;
    virtual void flush() = 0;
    virtual void stop() = 0;
    virtual uint8_t connected() = 0;
    virtual operator bool() = 0;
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

    int connect(IPAddress ip, uint16_t port) override {
        esp32_fakes::calls.trace += "tcp(" + ip.toString() + ":" + std::to_string(port) + ") ";
        return 0;
    }
    // By name, as the core does it: its own lookup, then by address.
    int connect(const char* host, uint16_t port) override {
        IPAddress ip;
        if (!coreHostByName(host, ip)) return 0;
        return connect(ip, port);
    }
    size_t write(uint8_t) override { return 0; }
    size_t write(const uint8_t*, size_t) override { return 0; }
    int available() override { return 0; }
    int read() override { return -1; }
    int read(uint8_t*, size_t) override { return -1; }
    int peek() override { return -1; }
    void flush() override {}
    void stop() override {}
    uint8_t connected() override { return 0; }
    operator bool() override { return false; }

protected:
    static int coreHostByName(const char* host, IPAddress& ip) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
        return Network.hostByName(host, ip);
#else
        // WiFiGenericClass::hostByName(): no cache clear on core 2.
        if (ip.fromString(host)) return 1;
        esp32_fakes::calls.trace += std::string("hostByName2(") + host + ") ";
        if (esp32_fakes::calls.dnsFails) return 0;
        ip = IPAddress(esp32_fakes::kResolvedAddress);
        return 1;
#endif
    }
};

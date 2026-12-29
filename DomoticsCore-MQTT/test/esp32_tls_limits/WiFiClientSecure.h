#pragma once

// Fake of the Arduino core's WiFiClientSecure, for esp32_fakes.h's suites.

#include <WiFiClient.h>

class WiFiClientSecure : public WiFiClient {
public:
    void setCACert(const char* rootCA) {
        esp32_fakes::calls.caCert = rootCA;
        ca_ = rootCA;
    }
    // In seconds on every core.
    void setHandshakeTimeout(unsigned long handshakeTimeout) {
        esp32_fakes::calls.handshakeTimeoutSeconds = static_cast<long>(handshakeTimeout);
    }
    int lastError(char* buf, const size_t size) {
        if (buf && size) buf[0] = '\0';
        return 0;
    }

    // The TLS connect itself: the name, if any, is what the certificate is checked against.
    int connect(IPAddress ip, uint16_t port, const char* host, const char* CA_cert,
                const char*, const char*) {
        esp32_fakes::calls.trace += "tls(" + ip.toString() + ":" + std::to_string(port) + "," +
                                    (host ? host : "-") + "," + (CA_cert ? "ca" : "-") + ") ";
        return 0;
    }
    int connect(IPAddress ip, uint16_t port) override { return connect(ip, port, nullptr, ca_, nullptr, nullptr); }
    // By name, as the core does it: its own lookup, then by address with the name.
    int connect(const char* host, uint16_t port) override {
        IPAddress ip;
        if (!coreHostByName(host, ip)) return 0;
        return connect(ip, port, host, ca_, nullptr, nullptr);
    }

private:
    const char* ca_ = nullptr;
};

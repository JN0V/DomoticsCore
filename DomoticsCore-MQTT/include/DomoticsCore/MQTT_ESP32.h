#pragma once

/**
 * @file MQTT_ESP32.h
 * @brief ESP32 implementation of MQTT HAL using PubSubClient
 */

// ESP32-specific MQTT buffer size
// ESP32 has ~520KB RAM, so we can afford larger buffers
#ifndef MQTT_MAX_PACKET_SIZE
#define MQTT_MAX_PACKET_SIZE 2048
#endif

#include <esp_arduino_version.h>
#include <PubSubClient.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>
#include <lwip/sockets.h>
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
#include <string.h>
#include <lwip/netdb.h>
#include <lwip/dns.h>
#include <lwip/tcpip.h>
#endif

namespace DomoticsCore {
namespace HAL {
namespace MQTT {

// Bytes the publish queue may hold, topic, payload and entry included: an ESP32 has room to ride out a slow broker.
#ifndef DOMOTICS_MQTT_QUEUE_BYTES
#define DOMOTICS_MQTT_QUEUE_BYTES 32768
#endif
constexpr size_t kQueueByteBudget = DOMOTICS_MQTT_QUEUE_BYTES;

// A connection attempt runs inside loop(), which the loop watchdog (30 s by
// default) must see return. WiFiClientSecure waits 30 s for TCP and 120 s for
// the handshake by default, so a silent broker outlasted it; with these limits a
// TLS attempt ends within about 20 s (TCP, then handshake, then CONNACK), the
// broker's name lookup aside.
#ifndef DOMOTICS_MQTT_TLS_CONNECT_TIMEOUT_MS
#define DOMOTICS_MQTT_TLS_CONNECT_TIMEOUT_MS 5000
#endif
#ifndef DOMOTICS_MQTT_TLS_HANDSHAKE_TIMEOUT_S
#define DOMOTICS_MQTT_TLS_HANDSHAKE_TIMEOUT_S 10
#endif
#ifndef DOMOTICS_MQTT_TLS_SOCKET_TIMEOUT_S
#define DOMOTICS_MQTT_TLS_SOCKET_TIMEOUT_S 5
#endif
/** @brief Wait for the broker's TCP answer over TLS; also bounds each TLS write. */
constexpr uint32_t kTlsConnectTimeoutMs = DOMOTICS_MQTT_TLS_CONNECT_TIMEOUT_MS;
/** @brief Wait for the TLS handshake to complete, once TCP is up. */
constexpr unsigned long kTlsHandshakeTimeoutS = DOMOTICS_MQTT_TLS_HANDSHAKE_TIMEOUT_S;
/** @brief PubSubClient's wait for CONNACK, and for each byte of a packet, over TLS (its default is 15 s). */
constexpr uint16_t kTlsSocketTimeoutS = DOMOTICS_MQTT_TLS_SOCKET_TIMEOUT_S;

#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
/**
 * @brief Find the broker's address the way the Arduino core does, but never
 * through NetworkManager::hostByName() (issue #577).
 *
 * On cores 3 and later, hostByName() calls lwIP's dns_clear_cache() with no
 * lock the first time a name is asked after the interfaces' IPv4 or global IPv6
 * state changed: the first join, a Wi-Fi lost and back, an IPv6 address that
 * comes late. A literal returns before that check, so it cannot be run ahead.
 * The clear calls back each lookup still under way, and esp_sntp's callback
 * starts the next one at once; from loop(), with no lock, lwIP then asserts in
 * udp_new_ip_type() and the board restarts. esp_sntp has a lookup under way
 * most of the time the network is down or just back, and lwIP's sntp_stop()
 * does not withdraw it, so no moment for that clear is safe from loop().
 *
 * A literal is read as the core reads it. Before a name, lwIP's DNS cache is
 * cleared under lwIP's own lock (LOCK_TCPIP_CORE), so an address cached before
 * the Wi-Fi was lost or the addresses changed is asked again, as the core
 * meant, and the lookups the clear calls back restart under that lock, which
 * lwIP accepts. The lock is released before the lookup: the name is then
 * asked of lwIP's own getaddrinfo(), which runs the lookup in the TCP/IP
 * thread under its lock, as the core's does once the clear is past. It
 * prefers IPv4, as the core does unless an interface has a global IPv6
 * address (then the core asks for IPv6 first), and blocks loop() as long as
 * the lookup lasts, as the core's.
 */
inline void clearDnsCacheLocked() {
    LOCK_TCPIP_CORE();
    dns_clear_cache();
    UNLOCK_TCPIP_CORE();
}

inline bool resolveBroker(const char* host, IPAddress& result) {
    if (result.fromString(host)) return true;
    clearDnsCacheLocked();
    struct addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    struct addrinfo* res = nullptr;
    if (lwip_getaddrinfo(host, "0", &hints, &res) != 0 || res == nullptr) return false;
#if CONFIG_LWIP_IPV6
    if (res->ai_family == AF_INET6) {
        result = IPAddress(IPv6, reinterpret_cast<struct sockaddr_in6*>(res->ai_addr)->sin6_addr.s6_addr);
    } else
#endif
    {
        result = IPAddress(reinterpret_cast<struct sockaddr_in*>(res->ai_addr)->sin_addr.s_addr);
    }
    lwip_freeaddrinfo(res);
    return true;
}

/**
 * @brief The Client PubSubClient talks through: the plain or the TLS client,
 * with the broker's name resolved by resolveBroker().
 *
 * Over TLS the name still goes to the TLS client beside the address, so the
 * broker's certificate is checked against it as before.
 */
class BrokerTransport : public Client {
public:
    BrokerTransport(WiFiClient& inner, WiFiClientSecure* secure, const char* caCert)
        : inner_(inner), secure_(secure), caCert_(caCert) {}

    int connect(IPAddress ip, uint16_t port) override { return inner_.connect(ip, port); }
    int connect(const char* host, uint16_t port) override {
        IPAddress ip;
        if (!resolveBroker(host, ip)) return 0;
        if (secure_) return secure_->connect(ip, port, host, caCert_, nullptr, nullptr);
        return inner_.connect(ip, port);
    }
    size_t write(uint8_t b) override { return inner_.write(b); }
    size_t write(const uint8_t* buf, size_t size) override { return inner_.write(buf, size); }
    int available() override { return inner_.available(); }
    int read() override { return inner_.read(); }
    int read(uint8_t* buf, size_t size) override { return inner_.read(buf, size); }
    int peek() override { return inner_.peek(); }
    void flush() override { inner_.flush(); }
    void stop() override { inner_.stop(); }
    uint8_t connected() override { return inner_.connected(); }
    operator bool() override { return static_cast<bool>(inner_); }

private:
    WiFiClient& inner_;
    WiFiClientSecure* secure_;
    const char* caCert_;
};
#endif

/**
 * @brief ESP32 MQTT client implementation
 *
 * Wraps PubSubClient for ESP32 platform
 */
class MQTTClientImpl : public MQTTClient {
private:
    PubSubClient client;
    WiFiClient wifiClient;
    WiFiClientSecure wifiClientSecure;
    bool useTLS;
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
    BrokerTransport transport;
#endif

public:
    /**
     * @brief Construct MQTT client for ESP32
     * @param useTLS_ Use TLS/SSL connection
     * @param caCert PEM root CA; the secure client keeps the pointer, not a copy
     */
    explicit MQTTClientImpl(bool useTLS_ = false, const char* caCert = nullptr)
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
        : client(transport)
        , useTLS(useTLS_)
        , transport(useTLS_ ? (WiFiClient&)wifiClientSecure : wifiClient,
                    useTLS_ ? &wifiClientSecure : nullptr, caCert) {
#else
        : client(useTLS_ ? (Client&)wifiClientSecure : (Client&)wifiClient)
        , useTLS(useTLS_) {
#endif
        if (useTLS_ && caCert) wifiClientSecure.setCACert(caCert);
        if (useTLS_) {
            // Core 2.x sets the TCP wait in seconds through setTimeout(); cores 3
            // and later name it setConnectionTimeout(), in ms, and their
            // setTimeout() is Stream's, which would not reach it.
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
            wifiClientSecure.setConnectionTimeout(kTlsConnectTimeoutMs);
#else
            wifiClientSecure.setTimeout((kTlsConnectTimeoutMs + 999) / 1000);
#endif
            wifiClientSecure.setHandshakeTimeout(kTlsHandshakeTimeoutS);
            client.setSocketTimeout(kTlsSocketTimeoutS);
        }
    }

    bool connect(const char* id,
                const char* user = nullptr,
                const char* pass = nullptr,
                const char* willTopic = nullptr,
                uint8_t willQoS = 0,
                bool willRetain = false,
                const char* willMessage = nullptr) override {
        if (willTopic && willMessage) {
            return client.connect(id, user, pass, willTopic, willQoS, willRetain, willMessage);
        } else if (user && pass) {
            return client.connect(id, user, pass);
        } else {
            return client.connect(id);
        }
    }

    int lastTlsError(char* buf, size_t size) override {
        if (!useTLS) return MQTTClient::lastTlsError(buf, size);
        // -1 is the client's own code, not mbedTLS's: the TCP connection failing,
        // or the handshake outlasting kTlsHandshakeTimeoutS. It names no TLS
        // reason, so it is reported as none: the error stays "Connection failed".
        const int err = wifiClientSecure.lastError(buf, size);
        if (err == -1) return MQTTClient::lastTlsError(buf, size);
        return err;
    }

    // WiFiClient::write() waits in select() up to 1 s per retry while lwIP holds
    // too much unacknowledged data; asking first, with no wait, keeps loop() free.
    bool canWrite(size_t packetLength) override {
        (void)packetLength;
        if (useTLS) return true;
        const int fd = wifiClient.fd();
        if (fd < 0) return false;
        fd_set set;
        FD_ZERO(&set);
        FD_SET(fd, &set);
        struct timeval tv = {0, 0};
        return select(fd + 1, nullptr, &set, nullptr, &tv) > 0;
    }

    void disconnect() override {
        client.disconnect();
    }

    bool loop() override {
        return client.loop();
    }

    bool publish(const char* topic,
                const uint8_t* payload,
                unsigned int length,
                bool retained = false) override {
        return client.publish(topic, payload, length, retained);
    }

    bool subscribe(const char* topic, uint8_t qos = 0) override {
        return client.subscribe(topic, qos);
    }

    bool unsubscribe(const char* topic) override {
        return client.unsubscribe(topic);
    }

    void setServer(const char* domain, uint16_t port) override {
        client.setServer(domain, port);
    }

    void setCallback(void (*callback)(char*, uint8_t*, unsigned int)) override {
        client.setCallback(callback);
    }

    void setKeepAlive(uint16_t keepAlive) override {
        client.setKeepAlive(keepAlive);
    }

    bool setBufferSize(uint16_t size) override {
        return client.setBufferSize(size);
    }

    uint16_t getBufferSize() override {
        return client.getBufferSize();
    }

    int state() override {
        return client.state();
    }

    bool connected() override {
        return client.connected();
    }
};

} // namespace MQTT
} // namespace HAL
} // namespace DomoticsCore

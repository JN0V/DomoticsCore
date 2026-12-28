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
#include <Network.h>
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
/** @brief The literal asked under the lock: parsed in place, it never reaches DNS. */
constexpr const char* kDnsCacheCheckHost = "127.0.0.1";

/**
 * @brief Let the Arduino core clear lwIP's DNS cache under the TCP/IP core lock.
 *
 * On cores 3 and later, NetworkManager::hostByName() calls dns_clear_cache()
 * with no lock the first time a name is asked after the addresses changed (the
 * interfaces' global IPv6 state: a join, a loss, an address that comes late),
 * before it parses or looks up the name. Run from loop()
 * while esp_sntp's own lookup is under way, lwIP asserts in udp_new_ip_type()
 * and the board restarts (issue #577).
 *
 * Asking a literal first runs that check and that clear, and nothing else: the
 * literal is parsed before any lookup, so holding the lock cannot wait on the
 * TCP/IP thread. The broker's own lookup, right after, then finds the state
 * unchanged and leaves the cache alone. Every name DomoticsCore asks is the
 * broker's, through PubSubClient::connect().
 */
inline void clearDnsCacheUnderLock() {
    IPAddress ignored;
#if LWIP_TCPIP_CORE_LOCKING
    LOCK_TCPIP_CORE();
    Network.hostByName(kDnsCacheCheckHost, ignored);
    UNLOCK_TCPIP_CORE();
#else
    // Without core locking lwIP asserts no lock: nothing to take.
    Network.hostByName(kDnsCacheCheckHost, ignored);
#endif
}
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

public:
    /**
     * @brief Construct MQTT client for ESP32
     * @param useTLS_ Use TLS/SSL connection
     * @param caCert PEM root CA; the secure client keeps the pointer, not a copy
     */
    explicit MQTTClientImpl(bool useTLS_ = false, const char* caCert = nullptr)
        : client(useTLS_ ? (Client&)wifiClientSecure : (Client&)wifiClient)
        , useTLS(useTLS_) {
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
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
        clearDnsCacheUnderLock();
#endif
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

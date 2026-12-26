#ifndef DOMOTICS_CORE_WIFI_ESP32_H
#define DOMOTICS_CORE_WIFI_ESP32_H

/**
 * @file Wifi_ESP32.h
 * @brief ESP32-specific WiFi implementation.
 */

#if DOMOTICS_PLATFORM_ESP32

#include <WiFi.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>
#include "WifiScanDeadline.h"
#include <esp_arduino_version.h>

// Arduino core 3 and later (espressif32 8.0.0 on) add WL_STOPPED (254): the
// status of a station interface that is not started, which is what an ESP32
// in AP mode or with its radio off reports. Core 2 has no such constant.
// getConnectionStatusString() names it only where this is set.
#if ESP_ARDUINO_VERSION_MAJOR >= 3
#define DOMOTICS_WIFI_HAS_STOPPED 1
#endif

namespace DomoticsCore {
namespace HAL {
namespace WiFiImpl {

inline void init() {
    WiFi.mode(WIFI_MODE_NULL);
}

inline void setMode(WiFiHAL::Mode mode) {
    switch (mode) {
        case WiFiHAL::Mode::Off:         WiFi.mode(WIFI_OFF); break;
        case WiFiHAL::Mode::Station:     WiFi.mode(WIFI_STA); break;
        case WiFiHAL::Mode::AccessPoint: WiFi.mode(WIFI_AP); break;
        case WiFiHAL::Mode::StationAndAP: WiFi.mode(WIFI_AP_STA); break;
    }
}

inline void connect(const char* ssid, const char* password) {
    if (password && strlen(password) > 0) {
        WiFi.begin(ssid, password);
    } else {
        WiFi.begin(ssid);
    }
}

inline void disconnect() { WiFi.disconnect(); }

inline bool startAP(const char* ssid, const char* password) {
    if (password && strlen(password) > 0) {
        return WiFi.softAP(ssid, password);
    }
    return WiFi.softAP(ssid);
}

inline void stopAP() { WiFi.softAPdisconnect(true); }

inline WiFiHAL::Status getStatus() {
    switch (WiFi.status()) {
        case WL_CONNECTED:      return WiFiHAL::Status::Connected;
        case WL_DISCONNECTED:   return WiFiHAL::Status::Disconnected;
        case WL_CONNECT_FAILED: return WiFiHAL::Status::ConnectionFailed;
        default:                return WiFiHAL::Status::Connecting;
    }
}

inline bool isConnected() { return WiFi.status() == WL_CONNECTED; }
inline String getLocalIP() { return WiFi.localIP().toString(); }
inline String getAPIP() { return WiFi.softAPIP().toString(); }
inline String getSSID() { return WiFi.SSID(); }
inline int32_t getRSSI() { return WiFi.RSSI(); }
inline String getMacAddress() { return WiFi.macAddress(); }
inline void setHostname(const char* hostname) { WiFi.setHostname(hostname); }
inline void setAutoReconnect(bool enabled) { WiFi.setAutoReconnect(enabled); }
inline void setSleep(bool enabled) { WiFi.setSleep(enabled); }
inline uint32_t& asyncScanStartedAt() { static uint32_t t = 0; return t; }  // 0: none outstanding

inline int16_t scanNetworks(bool async) {
    const int16_t r = WiFi.scanNetworks(async);
    if (async) asyncScanStartedAt() = (r == WIFI_SCAN_RUNNING) ? (millis() | 1) : 0;
    return r;
}
inline String getScannedSSID(uint8_t index) { return WiFi.SSID(index); }
inline int32_t getScannedRSSI(uint8_t index) { return WiFi.RSSI(index); }

inline WiFiHAL::Mode getMode() {
    wifi_mode_t mode = WiFi.getMode();
    switch (mode) {
        case WIFI_OFF:    return WiFiHAL::Mode::Off;
        case WIFI_STA:    return WiFiHAL::Mode::Station;
        case WIFI_AP:     return WiFiHAL::Mode::AccessPoint;
        case WIFI_AP_STA: return WiFiHAL::Mode::StationAndAP;
        default:          return WiFiHAL::Mode::Off;
    }
}

inline String getAPSSID() { return WiFi.softAPSSID(); }
inline uint8_t getAPStationCount() { return WiFi.softAPgetStationNum(); }
inline int16_t scanComplete() {
    const int16_t r = WiFiHAL::maskEarlyScanFailure(WiFi.scanComplete(), asyncScanStartedAt(), millis());
    if (r != WIFI_SCAN_RUNNING) asyncScanStartedAt() = 0;
    return r;
}
inline void scanDelete() { WiFi.scanDelete(); asyncScanStartedAt() = 0; }
inline void disconnectAndOff() { WiFi.disconnect(true); WiFi.mode(WIFI_OFF); }
inline uint8_t getRawStatus() { return (uint8_t)WiFi.status(); }

} // namespace WiFiImpl

using NetworkClient = ::WiFiClient;
using SecureNetworkClient = ::WiFiClientSecure;

} // namespace HAL
} // namespace DomoticsCore

#endif // DOMOTICS_PLATFORM_ESP32

#endif // DOMOTICS_CORE_WIFI_ESP32_H

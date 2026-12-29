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
#include "WifiRescueScan.h"
#include <esp_arduino_version.h>
#include <esp_idf_version.h>
#include <esp_wifi.h>

// Arduino core 3 and later (espressif32 8.0.0 on) add WL_STOPPED (254): the
// status of a station interface that is not started, which is what an ESP32
// in AP mode or with its radio off reports. Core 2 has no such constant.
// getConnectionStatusString() names it only where this is set.
#if ESP_ARDUINO_VERSION_MAJOR >= 3
#define DOMOTICS_WIFI_HAS_STOPPED 1
#endif

// ESP-IDF 5.3 and later (Arduino core 3.1 on) let the station's default scan
// parameters be set, and they are the ones its connect search uses too:
// among them, how long the radio stays back on its home channel, the open
// AP's, between two channels it searches (30 ms by default, 150 ms at most).
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 3, 0)
#define DOMOTICS_WIFI_HAS_SCAN_DEFAULTS 1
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

// With an AP open beside the station, a search that sweeps every channel
// leaves the AP's channel for a few seconds; a client joining the AP then is
// often turned away (#555). Beside the rescue AP, the search returns to the
// AP's channel for RESCUE_HOME_CHANNEL_DWELL_MS (150 ms, 30 ms by default)
// between two channels: a join during a search works at the first try more
// often, but can still be refused (WifiRescueScan.h has the measures), and
// the search takes about 4.5 s instead of 2.9 s. The parameters in place
// before, the application's own included, come back as the AP closes
// (WifiComponent calls this with false then); ones the application sets
// while the AP is open are overwritten then. If the radio is busy as the AP
// closes (it ends during a search), the IDF refuses the change and they come
// back with the next connect() made with no AP open. A search already
// running is not changed. Without the API
// (core 2), nothing.
#if DOMOTICS_WIFI_HAS_SCAN_DEFAULTS
inline WiFiHAL::RescueScanDwell<wifi_scan_default_params_t>& rescueScanDwell() {
    static WiFiHAL::RescueScanDwell<wifi_scan_default_params_t> dwell;
    return dwell;
}
#endif

inline void keepAPHeardWhileSearching(bool on) {
#if DOMOTICS_WIFI_HAS_SCAN_DEFAULTS
    rescueScanDwell().apply(
        on,
        [](wifi_scan_default_params_t* p) { return esp_wifi_get_scan_parameters(p) == ESP_OK; },
        [](const wifi_scan_default_params_t* p) { return esp_wifi_set_scan_parameters(p) == ESP_OK; });
#else
    (void)on;
#endif
}

inline void connect(const char* ssid, const char* password, bool keepAPHeard) {
    keepAPHeardWhileSearching(keepAPHeard);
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
// Associated with its network: the IDF knows the AP it is on, address or not.
inline bool isLinked() {
    if (isConnected()) return true;
    wifi_ap_record_t info;
    return esp_wifi_sta_get_ap_info(&info) == ESP_OK;
}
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

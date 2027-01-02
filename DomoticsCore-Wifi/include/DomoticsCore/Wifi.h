#pragma once

/**
 * @file Wifi.h
 * @brief WiFi component for managing WiFi connectivity.
 * 
 * @example DomoticsCore-Wifi/examples/BasicWifi/src/main.cpp
 * @example DomoticsCore-Wifi/examples/WifiWithWebUI/src/main.cpp
 * 
 * @brief Declares the DomoticsCore WiFi component providing STA/AP management and async scanning.
 */

#include "Wifi_HAL.h"  // Hardware Abstraction Layer for WiFi
#include "DomoticsCore/Platform_HAL.h"  // For millis/delay abstractions
#include "INetworkProvider.h"
#include "DomoticsCore/IComponent.h"
#include "DomoticsCore/Logger.h"
#include "DomoticsCore/Timer.h"
#include "DomoticsCore/WifiEvents.h"
#include <ArduinoJson.h>
#include <cstdio>   // snprintf — both scan loops format their entries with it
#include <utility>  // std::move — scanNetworks() moves each entry into the vector

namespace DomoticsCore {
namespace Components {

// Use HAL WiFi abstraction for multi-platform support
// All calls use HAL::WiFiHAL:: prefix for clarity

/**
 * WiFi Component Configuration
 * 
 * Behavior:
 * - If ssid is empty: Device starts in AP mode (enableAP ignored, always true)
 * - If ssid is set: Device connects to WiFi, AP enabled only if enableAP=true
 */
struct WifiConfig {
    // Station (STA) mode settings
    String ssid = "";                   // WiFi network SSID (empty = AP-only mode)
    String password = "";               // WiFi network password
    bool autoConnect = true;            // Auto-connect on boot if SSID set
    
    // Access Point (AP) mode settings
    bool enableAP = false;              // Enable AP alongside STA (ignored if no SSID)
    String apSSID = "";                 // AP SSID (auto-generated if empty)
    String apPassword = "";             // AP password (open if empty)
    
    // Timing (0 keeps the current value)
    uint32_t reconnectInterval = 5000;  // Delay between connection attempts, in ms
    uint32_t connectionTimeout = 15000; // How long one attempt may take, in ms

    // Rescue access point (ESP32 only): once the station has been disconnected
    // this long without a break, the AP set up above (apSSID, apPassword of 8
    // characters or more) opens beside it, while the station keeps trying, and
    // closes when the network is back. Nothing is saved by it. In ms; 0 = off.
    uint32_t rescueAPDelay = 0;
};

/**
 * @class DomoticsCore::Components::WifiComponent
 * @brief Manages WiFi connectivity including STA/AP modes and async scanning.
 * Uses HAL abstraction for multi-platform support (ESP32, ESP8266).
 *
 * Handles connection lifecycle, reconnection strategies, and exposes helpers for enabling AP,
 * switching credentials, and collecting scan results without blocking the event loop. Can be
 * paired with a WebUI provider to expose runtime settings.
 */
/**
 * WiFi component providing network connectivity
 * 
 * Note: For WiFi-specific checks, use isSTAConnected() and isAPEnabled().
 * The INetworkProvider::isConnected() method is implemented as hasConnectivity()
 * which returns true if either STA or AP mode is active.
 */
class WifiComponent : public IComponent, public INetworkProvider {
private:
    String ssid;
    String password;
    Utils::NonBlockingDelay reconnectTimer;
    Utils::NonBlockingDelay statusTimer;
    Utils::NonBlockingDelay connectionTimer;
    
    bool shouldConnect;
    bool isConnecting;
    unsigned long connectionStartTime;
    bool pendingModeUpdate_ = false;  // Deferred updateWifiMode() for low-heap devices
    bool pendingConfigSave_ = false;   // Deferred config save — avoids NVS writes during HTTP handler (OOM)
    
    // STA-only fallback: when heap too low for AP+STA, temporarily drop AP for STA attempt.
    // If STA fails within timeout, AP is re-enabled and wifiEnabled set to false.
    Utils::NonBlockingDelay staFallbackTimer_;  // §X: use NonBlockingDelay, not raw millis
    
    // Reboot-to-STA: when heap too low for live STA switch (browser connected via AP),
    // save config and reboot. On restart, heap is higher and STA can connect.
    bool pendingReboot_ = false;
    Utils::NonBlockingDelay rebootTimer_;  // §X: NonBlockingDelay for deferred reboot
    
    // Config save callback (set by SystemWebUISetup for persistence)
    std::function<void(const WifiConfig&)> configSaveCallback_;
    
    // New API state
    bool wifiEnabled;
    bool apEnabled;
    String apSSID_;
    String apPassword_;
    // Non-blocking scan state
    bool scanInProgress = false;
    uint32_t scanStartedAt_ = 0;
    // Past this, an unanswered scan is given up so the next one can start.
    static constexpr uint32_t SCAN_DEADLINE_MS = 20000;
    String lastScanSummary_;
    unsigned long connectionTimeoutMs_ = 15000;

    // Rescue access point (WifiConfig::rescueAPDelay). Runtime state only:
    // apEnabled stays false and nothing is saved while it is open.
    uint32_t rescueAPDelayMs_ = 0;           // 0 = off
    Utils::NonBlockingDelay rescueTimer_;    // the outage being counted; disabled while connected
    bool rescueAPOpen_ = false;
    bool rescueWarned_ = false;              // the "no valid AP password" warning, once an outage
    bool rescueAttemptDue_ = false;          // new settings saved through the rescue AP: try them now
    uint32_t lastAttemptAt_ = 0;             // when the last station attempt started (getMillis)
    // While the rescue AP is open with nobody on it, a station attempt (a
    // search: the radio leaves the AP's channel for it, and a client joining
    // then can be turned away) starts at most once in this long, from the
    // start of the last one. A search that finds no network is over in
    // about 4.5 s (ESP32 and ESP32-C3, espressif32 8.0.0, with the 150 ms
    // returns to the AP's channel of WifiRescueScan.h) and the radio is
    // then back on the AP's channel by itself. On a real ESP32-C3 a join
    // started during a search was still refused about one time in two
    // (#555, 19 of 33), one started between two searches never (29 of 29):
    // so the searches are rare, 150 s apart, at most 4 in ten minutes
    // instead of 10, which leaves the AP's channel to itself about 97 % of
    // the time. A returning network is still joined within this period and
    // one attempt: within 3 minutes, as #555 allows while the AP is open.
    // 150 s is also the most that keeps 4 searches at most in ten minutes.
    static constexpr uint32_t RESCUE_SEARCH_PERIOD_MS = 150000;
    // The first search once the AP is open comes sooner, this long from the
    // last one before it, as before #555: a network back just as the AP
    // opened is found within a minute. With the 150 s after it, the searches
    // in the AP's first ten minutes are still 4 at most (60, 210, 360, 510 s).
    static constexpr uint32_t RESCUE_FIRST_SEARCH_MS = 60000;
    bool rescueSearchedSinceOpen_ = false;   // a search has started since the AP opened
    // The running search beside the rescue AP may be ended by a join: it
    // started with nobody on the AP, and the search before it was not ended
    // so. If a client joins the AP while it runs, before the station is
    // linked to its network, it ends at once (#555): the rest of the join
    // (its handshake, its address, the page) then happens with the radio on
    // the AP's channel, instead of in the gaps the search leaves.
    bool rescueSearchMayEnd_ = false;
    // The last search was ended so. The next one is due as soon as nobody is
    // on the AP (one rescue delay from the ended one's start while someone
    // is), and is never ended itself: a client that keeps joining and leaving
    // (a wrong password) cannot keep the device off its own network.
    bool rescueSearchEnded_ = false;
    String lastAttemptSsid_;                 // the name and password of that attempt
    String lastAttemptPassword_;

    // A network saved from a page in one save (saveSTASettings()): set at
    // once, stored and tried by the next loop(), after the save's mode update.
    bool staSettingsDue_ = false;
    uint32_t staSettingsAt_ = 0;             // when that save came (getMillis)
    // Its attempt waits this long after the save: the page's answer to the
    // save goes out after the handler returns, while loop() runs; leaving the
    // network at once cuts it off. Long enough for a slow link, well within
    // the 3 s in which the new network is to be tried.
    static constexpr uint32_t STA_SETTINGS_ANSWER_MS = 1000;
    bool staSettingsStored_ = false;         // stored; its attempt waits for the answer
    // A station attempt started since that save, so with its settings. A flag,
    // not a comparison of times: getMillis() turns every 49.7 days, and two
    // times more than 24.9 days apart cannot be ordered.
    bool attemptSinceSTASettings_ = false;

    // The station's connection as the component decides it (#621). The core
    // can leave its status at "connected" while the connection is gone: after
    // a disconnection with reason 2 ("authentication expired") the ESP32
    // core's STA.cpp does not change it, and the address becomes 0.0.0.0.
    // So a connection that had an address and lost it, the status still
    // "connected", is a loss: isSTAConnected() says disconnected, the station
    // tries again and the rescue AP counts the outage. Set by loop() while
    // the core says connected with an address; cleared once it says not
    // connected, so a status reported with no address ever seen (an address
    // the HAL does not give) is trusted as before.
    bool staHadAddress_ = false;
    bool staAddressLost_ = false;            // that loss, logged once
    
public:
    /**
     * Constructor
     * @param initialSsid Wifi network name (empty = configure later)
     * @param initialPassword Wifi password
     */
    WifiComponent(const String& initialSsid = "", const String& initialPassword = "")
        : ssid(initialSsid), password(initialPassword),
          reconnectTimer(5000), statusTimer(30000), connectionTimer(100),
          shouldConnect(true), isConnecting(false), connectionStartTime(0),
          staFallbackTimer_(30000),
          rebootTimer_(1500),
          wifiEnabled(true), apEnabled(false),
          rescueTimer_(0) {
        staFallbackTimer_.disable();  // Only enabled during STA fallback
        rebootTimer_.disable();       // Only enabled when reboot-to-STA is pending
        rescueTimer_.disable();       // Only enabled while an outage is counted
        // Initialize component metadata immediately for dependency resolution
        metadata.name = "Wifi";
        metadata.version = "1.9.1";  // x-release-please-version
        metadata.author = "DomoticsCore";
        metadata.description = "Wifi connectivity management component";
    }
    
    ComponentStatus begin() override {
        DLOG_I(LOG_WIFI, "Initializing...");
        
        // If no STA credentials
        if (ssid.isEmpty()) {
            // If AP was pre-enabled (e.g., by System with deviceName-based SSID), start AP-only with that SSID
            if (apEnabled && apSSID_.length() > 0) {
                DLOG_I(LOG_WIFI, "No STA credentials - starting preconfigured AP: %s", apSSID_.c_str());
                HAL::WiFiHAL::setMode(HAL::WiFiHAL::Mode::AccessPoint);
                HAL::WiFiHAL::startAP(apSSID_.c_str(), apPassword_.isEmpty() ? nullptr : apPassword_.c_str());
                DLOG_I(LOG_WIFI, "AP IP address: %s", HAL::WiFiHAL::getAPIP().c_str());
                // Reflect state in internal flags so UI initial values are correct
                wifiEnabled = false;
                setStatus(ComponentStatus::Success);
                // Emit events for AP mode
                emit(WifiEvents::EVENT_AP_ENABLED, true);
                emitNetworkReady(HAL::WiFiHAL::getAPIP());
                return ComponentStatus::Success;
            }
            // Otherwise, fall back to autogenerated AP (DomoticsCore-XXXXXX)
            DLOG_I(LOG_WIFI, "No STA credentials - starting default AP mode");
            ComponentStatus status = connectToWifi();
            setStatus(status);
            return status;
        }
        
        // Normal STA connection
        HAL::WiFiHAL::setMode(HAL::WiFiHAL::Mode::Station);
        HAL::WiFiHAL::setAutoReconnect(false);
        ComponentStatus status = connectToWifi();
        setStatus(status);
        return status;
    }
    
    /**
     * Called after all components ready - connect to WiFi if credentials were set late
     */
    void afterAllComponentsReady() override {
        // WiFi mode changes are handled via deferred mechanism:
        // setConfig() sets pendingModeUpdate_ = true → loop() executes updateWifiMode()
        // This ensures mode changes run AFTER all setup (callbacks, providers) is complete.
        if (pendingModeUpdate_) {
            DLOG_I(LOG_WIFI, "WiFi mode update pending — will execute in loop() (heap: %u)", (unsigned)HAL::Platform::getFreeHeap());
        }
    }
    
    void loop() override {
        trackStationAddress();

        // Reboot-to-STA: deferred reboot after HTTP response completes
        if (pendingReboot_ && rebootTimer_.isEnabled() && rebootTimer_.isReady()) {
            DLOG_I(LOG_WIFI, "Rebooting to apply WiFi settings (STA needs more heap)...");
            HAL::Platform::restart();
        }
        
        // Deferred mode update: runs after HTTP response is sent and TCP freed,
        // giving ~500-1000B more heap than during request handling.
        bool modeUpdated = false;
        if (pendingModeUpdate_) {
            pendingModeUpdate_ = false;
            modeUpdated = true;
            DLOG_I(LOG_WIFI, "Executing deferred WiFi mode update (heap: %u)", (unsigned)HAL::Platform::getFreeHeap());
            updateWifiMode();
        }
        
        // STA fallback timer: check if STA connected or timed out (§X: NonBlockingDelay)
        if (staFallbackTimer_.isEnabled()) {
            if (isSTAConnected()) {
                // STA connected — restart AP on STA's channel for AP+STA coexistence
                staFallbackTimer_.disable();
                isConnecting = false;
                setStatus(ComponentStatus::Success);
                DLOG_I(LOG_WIFI, "STA connected — IP: %s", HAL::WiFiHAL::getLocalIP().c_str());
                
                // Restart AP in AP+STA mode if heap can support AP overhead + HTTP serving.
                // AP costs ~2.5KB; HTTP needs ~4KB minimum (TCP + response buffers).
                // On memory-constrained devices, stay STA-only to keep WebUI functional.
                if (apEnabled) {
                    uint32_t heapNow = HAL::Platform::getFreeHeap();
                    const uint32_t apPlusHttpMin = 6500; // 2.5KB AP overhead + 4KB HTTP minimum
                    if (heapNow > apPlusHttpMin) {
                        HAL::WiFiHAL::setMode(HAL::WiFiHAL::Mode::StationAndAP);
                        HAL::WiFiHAL::startAP(apSSID_.c_str(), apPassword_.isEmpty() ? nullptr : apPassword_.c_str());
                        DLOG_I(LOG_WIFI, "AP restarted in AP+STA mode: %s (IP: %s)", apSSID_.c_str(), HAL::WiFiHAL::getAPIP().c_str());
                        emit(WifiEvents::EVENT_AP_ENABLED, true);
                    } else {
                        DLOG_W(LOG_WIFI, "Staying STA-only — heap %u too low for AP+STA+HTTP (need %u)", (unsigned)heapNow, (unsigned)apPlusHttpMin);
                    }
                }
                
                emit(WifiEvents::EVENT_STA_CONNECTED, true);
                emitNetworkReady(HAL::WiFiHAL::getLocalIP());
            } else if (staFallbackTimer_.isReady()) {
                // Timeout — restore AP, disable STA, save config to prevent boot loop
                staFallbackTimer_.disable();
                shouldConnect = false;
                isConnecting = false;
                wifiEnabled = false;
                
                HAL::WiFiHAL::disconnect();
                HAL::WiFiHAL::setMode(HAL::WiFiHAL::Mode::AccessPoint);
                HAL::WiFiHAL::startAP(apSSID_.c_str(), apPassword_.isEmpty() ? nullptr : apPassword_.c_str());
                DLOG_W(LOG_WIFI, "STA timeout — AP restored: %s (IP: %s)", apSSID_.c_str(), HAL::WiFiHAL::getAPIP().c_str());
                emit(WifiEvents::EVENT_AP_ENABLED, true);
                emitNetworkReady(HAL::WiFiHAL::getAPIP());
                
                if (configSaveCallback_) {
                    WifiConfig cfg = getConfig();   // keeps the timing fields
                    cfg.autoConnect = false;
                    cfg.enableAP = true;
                    configSaveCallback_(cfg);
                    DLOG_I(LOG_WIFI, "Config saved with autoConnect=false (prevents boot loop)");
                }
            }
        }
        
        // A network saved from a page: stored at the next loop, and tried
        // when the station is wanted, once the page's answer to the save has
        // had STA_SETTINGS_ANSWER_MS to leave on the network the device is
        // on. In a loop after the mode update of the same save: a station
        // that update reports connected (the STA fallback timer above) is
        // read, at this loop's event dispatch, as the one before the
        // attempt, never as the network saved.
        if (staSettingsDue_ && !modeUpdated) {
            if (!staSettingsStored_) {
                staSettingsStored_ = true;
                if (!ssid.isEmpty()) pendingConfigSave_ = true;
            }
            if ((uint32_t)(HAL::Platform::getMillis() - staSettingsAt_) >= STA_SETTINGS_ANSWER_MS) {
                staSettingsDue_ = false;
                staSettingsStored_ = false;
                applySTASettings();
            }
        }

        // Deferred config save: NVS writes deferred from HTTP handler to avoid OOM.
        // Runs after HTTP response sent → TCP buffers freed → more heap available.
        if (pendingConfigSave_ && configSaveCallback_) {
            pendingConfigSave_ = false;
            WifiConfig cfg = getConfig();
            configSaveCallback_(cfg);
            DLOG_I(LOG_WIFI, "Deferred config save complete (heap: %u)", (unsigned)HAL::Platform::getFreeHeap());
        }

        // Before the AP-mode return below: a scan started while provisioning has
        // no configured SSID, and would otherwise never be harvested.
        pollScanCompletion();

        // Skip Wifi connection logic if in AP mode (empty SSID)
        if (ssid.isEmpty()) {
            return; // AP-only mode handled; flags set in connectToWifi()
        }
        
        // A client joined the rescue AP during a search that may be ended
        // (rescueSearchMayEnd_), the station not yet linked: the search ends
        // now, so that the join completes on the AP's channel (#555). Checked
        // at every loop(), not with connectionTimer.
        if (isConnecting && rescueSearchMayEnd_ && rescueAPOpen_ &&
            HAL::WiFiHAL::getAPStationCount() > 0 && !HAL::WiFiHAL::isLinked()) {
            isConnecting = false;
            rescueSearchMayEnd_ = false;
            rescueSearchEnded_ = true;
            HAL::WiFiHAL::disconnect();
            DLOG_I(LOG_WIFI, "A client joined the rescue AP: search for %s ended", ssid.c_str());
        }

        // Handle ongoing connection attempt
        if (isConnecting) {
            if (connectionTimer.isReady()) {
                bool connected = isSTAConnected();
                
                if (connected) {
                    // Connection successful
                    isConnecting = false;
                    DLOG_I(LOG_WIFI, "Wifi connected successfully");
                    DLOG_I(LOG_WIFI, "IP address: %s", HAL::WiFiHAL::getLocalIP().c_str());
                    setStatus(ComponentStatus::Success);
                    // Emit events to trigger immediate WebUI update
                    emit(WifiEvents::EVENT_STA_CONNECTED, true);
                    emitNetworkReady(HAL::WiFiHAL::getLocalIP());
                } else if (HAL::Platform::getMillis() - connectionStartTime > connectionTimeoutMs_) {
                    // Connection timeout
                    isConnecting = false;
                    DLOG_E(LOG_WIFI, "Wifi connection timeout - status: %d", HAL::WiFiHAL::getRawStatus());
                    setStatus(ComponentStatus::TimeoutError);
                    emit(WifiEvents::EVENT_STA_CONNECTED, false);
                    // Beside the rescue AP, a failed attempt is ended here,
                    // so that nothing of it goes on until the next one.
                    if (rescueAPOpen_) HAL::WiFiHAL::disconnect();
                }
            }
        }
        
        // Handle reconnection attempts. An attempt moves the radio off the
        // rescue AP's channel: a phone on the AP can be cut off, and one
        // joining it can be turned away. So while the rescue AP is open the
        // automatic ones are spaced (rescueAPHoldsSearch()): with a phone on
        // it, one a rescue delay, so a phone that stays joined never keeps
        // the device off its own network; with nobody on it, one a
        // RESCUE_SEARCH_PERIOD_MS (150 s; the first one 60 s), or at once
        // after a search ended by a join.
        // Settings saved through the page are tried at once.
        if (rescueAttemptDue_ && !isConnecting && !isSTAConnected()) {
            rescueAttemptDue_ = false;
            DLOG_I(LOG_WIFI, "Trying the new WiFi settings beside the rescue AP");
            reconnectTimer.reset();
            startConnection();
        } else if (shouldConnect && !isConnecting && !isSTAConnected() && reconnectTimer.isReady() &&
                   !rescueAPHoldsSearch()) {
            DLOG_I(LOG_WIFI, "Attempting Wifi reconnection...");
            startConnection();
        }

        tickRescueAP();
        
        // Periodic status updates
        if (statusTimer.isReady()) {
            if (isSTAConnected()) {
                DLOG_D(LOG_WIFI, "Wifi connected - IP: %s, RSSI: %d dBm", 
                      HAL::WiFiHAL::getLocalIP().c_str(), HAL::WiFiHAL::getRSSI());
            } else {
                DLOG_D(LOG_WIFI, "Wifi disconnected - status: %s", 
                      getConnectionStatusString().c_str());
            }
        }

    }
    
    ComponentStatus shutdown() override {
        DLOG_I(LOG_WIFI, "Wifi Shutting down component...");
        // A scan in flight holds the SDK's result list and the flag that refuses
        // the next one; neither survives the component.
        if (scanInProgress) {
            HAL::WiFiHAL::scanDelete();
            scanInProgress = false;
            lastScanSummary_ = "";
        }
        shouldConnect = false;
        HAL::WiFiHAL::disconnectAndOff();
        setStatus(ComponentStatus::Success);
        return ComponentStatus::Success;
    }
    
    
    // Wifi-specific methods
    
    /**
     * @brief Check if STA (station) mode is connected to a WiFi network
     * @return true if connected as a station to a WiFi network, false otherwise
     * 
     * This checks actual WiFi network connectivity (STA mode): the core's
     * status, unless the connection has lost the address it had while that
     * status stayed "connected" (a disconnection with reason 2 on the ESP32,
     * #621), which is a loss.
     */
    bool isSTAConnected() const {
        if (!HAL::WiFiHAL::isConnected()) return false;
        return !(staHadAddress_ && !stationHasAddress());
    }
    
    /**
     * @brief Alias for isAPEnabled() for semantic clarity
     * @return true if AP mode is active, false otherwise
     */
    bool isAPConnected() const {
        return isAPEnabled();
    }
    
    /**
     * @brief Check if either STA or AP mode is active
     * @return true if STA connected OR AP enabled, false otherwise
     * 
     * Use this to check if WiFi subsystem has any connectivity.
     * For specific checks, use isSTAConnected() or isAPEnabled().
     */
    bool hasConnectivity() const {
        return isSTAConnected() || isAPEnabled();
    }
    
    // INetworkProvider interface implementation
    /**
     * @brief INetworkProvider interface: Check if network is available
     * @return true if WiFi has any connectivity (STA or AP), false otherwise
     * 
     * Note: For WiFi-specific checks, prefer isSTAConnected() or isAPEnabled().
     * This generic method returns true if WiFi subsystem has any connectivity.
     */
    bool isConnected() const override {
        return hasConnectivity();
    }
    
    String getLocalIP() const override {
        // In STA+AP mode, prioritize station IP for connectivity
        if (isSTAAPMode() && isSTAConnected()) {
            return HAL::WiFiHAL::getLocalIP();
        }
        // In AP-only mode, return AP IP
        else if (isAPMode()) {
            return HAL::WiFiHAL::getAPIP();
        }
        // In station mode, return station IP
        return HAL::WiFiHAL::getLocalIP();
    }
    
    String getSSID() const {
        // In STA+AP mode, prioritize station SSID for connectivity
        if (isSTAAPMode() && isSTAConnected()) {
            return HAL::WiFiHAL::getSSID();
        }
        // In AP-only mode, return AP SSID
        else if (isAPMode()) {
            return HAL::WiFiHAL::getAPSSID();
        }
        // In station mode, return station SSID
        return HAL::WiFiHAL::getSSID();
    }
    // Configured (target) SSID string (not necessarily connected)
    String getConfiguredSSID() const { return ssid; }
    
    int32_t getRSSI() const {
        return HAL::WiFiHAL::getRSSI();
    }
    
    String getMacAddress() const {
        return HAL::WiFiHAL::getMacAddress();
    }

    // Update credentials and (optionally) start reconnecting
    void setCredentials(const String& newSsid, const String& newPassword, bool reconnectNow = true) {
        ssid = newSsid;
        password = newPassword;
        if (reconnectNow) {
            shouldConnect = true;
            isConnecting = false;
            reconnectTimer.reset();
            startConnection();
        }
    }
    
    // INetworkProvider interface implementation
    String getNetworkType() const override {
        return "Wifi";
    }
    
    String getConnectionStatus() const override {
        return getConnectionStatusString();
    }
    
    String getNetworkInfo() const override {
        JsonDocument info;
        info["type"] = "Wifi";
        info["sta_connected"] = isSTAConnected();
        info["ap_enabled"] = isAPEnabled();
        
        if (isSTAConnected()) {
            info["ssid"] = getSSID().c_str();
            info["ip_address"] = getLocalIP().c_str();
            info["signal_strength"] = getRSSI();
            info["mac_address"] = getMacAddress().c_str();
        }

        // AP mode info
        bool apMode = isAPMode();
        info["ap_mode"] = apMode;
        if (apMode) {
            info["ap_ssid"] = HAL::WiFiHAL::getAPSSID().c_str();
            info["ap_ip"] = HAL::WiFiHAL::getAPIP().c_str();
        }
        
        String result;
        serializeJson(info, result);
        return result;
    }
    
    void disconnect() {
        shouldConnect = false;
        HAL::WiFiHAL::disconnect();
        DLOG_I(LOG_WIFI, "Wifi manually disconnected");
    }
    
    void reconnect() {
        shouldConnect = true;
        reconnectTimer.reset();
        if (!isConnecting) {
            startConnection();
        }
        DLOG_I(LOG_WIFI, "Wifi reconnection requested");
    }
    
    bool isConnectionInProgress() const {
        return isConnecting;
    }

    /**
     * @brief Whether the last station attempt this component started used
     * this name and password. A station can report connected with no attempt
     * on its current settings (still on the network it was on when they
     * changed): this tells a connection to them from that one.
     */
    bool lastAttemptUsed(const String& attemptSsid, const String& attemptPassword) const {
        return !lastAttemptSsid_.isEmpty() && lastAttemptSsid_ == attemptSsid &&
               lastAttemptPassword_ == attemptPassword;
    }
    
    String getDetailedStatus() const {
        String status;
        
        if (isAPMode()) {
            status = "Wifi Status: AP Mode Active";
            status += "\n  AP SSID: " + HAL::WiFiHAL::getAPSSID();
            status += "\n  AP IP: " + HAL::WiFiHAL::getAPIP();
            status += "\n  Clients: " + String(HAL::WiFiHAL::getAPStationCount());
            status += "\n  MAC: " + HAL::WiFiHAL::getMacAddress();
        } else {
            status = "Wifi Status: " + getConnectionStatusString();
            if (isSTAConnected()) {
                status += "\n  IP: " + HAL::WiFiHAL::getLocalIP();
                status += "\n  SSID: " + HAL::WiFiHAL::getSSID();
                status += "\n  RSSI: " + String(HAL::WiFiHAL::getRSSI()) + " dBm";
                status += "\n  MAC: " + HAL::WiFiHAL::getMacAddress();
            }
            if (isConnecting) {
                unsigned long elapsed = HAL::Platform::getMillis() - connectionStartTime;
                status += "\n  Connecting... (" + String(elapsed / 1000) + "s)";
            }
        }
        
        return status;
    }
    
    bool scanNetworks(std::vector<String>& networks) {
        // The SDK holds one scan at a time: a blocking one would restart the async one.
        if (scanInProgress) {
            DLOG_W(LOG_WIFI, "Scan refused: an async scan is running");
            return false;
        }
        int n = HAL::WiFiHAL::scanNetworks(false);
        networks.clear();
        networks.shrink_to_fit();

        // `n < 0`, not `n == -1`. WIFI_SCAN_FAILED is **-2** and reachable, and
        // the guard below it casts to size_t: a -2 reached the reserve() as
        // 4,294,967,294 entries on a board with 40 KB of heap. Pre-existing, and
        // fixed here because this function was being rewritten anyway.
        if (n < 0) {
            DLOG_E(LOG_WIFI, "Wifi scan failed (%d)", n);
            return false;
        }

        // getScannedSSID takes a uint8_t, so an index above 255 wraps to 0 and
        // the loop starts returning duplicates of the first networks. Also
        // pre-existing. 255 is the honest ceiling for the HAL as it stands;
        // widening it is a HAL signature change and out of this lot's scope.
        if (n > 255) {
            DLOG_W(LOG_WIFI, "Scan found %d networks; reporting the first 255 (HAL index is uint8_t)", n);
            n = 255;
        }

        networks.reserve(static_cast<size_t>(n));
        DLOG_I(LOG_WIFI, "Found %d Wifi networks", n);
        // MEM-2, the same expression as the async summary above and fixed the
        // same way — plus the copy this site made on top of it. `network` used
        // to be pushed as an lvalue, so every entry was built once and copied
        // once; the move makes the vector take the buffer that was just built.
        // The log moves ahead of the push because a moved-from String is empty.
        //
        // test_wifi_scan_esp8266 measures exactly that: it samples free heap
        // from inside the DLOG_D below on the last iteration, when the copy —
        // if it is still made — is live alongside the original.
        char entry[64];  // 32-char SSID + " (-100 dBm)", with headroom
        for (int i = 0; i < n; i++) {
            snprintf(entry, sizeof(entry), "%s (%ld dBm)",
                     HAL::WiFiHAL::getScannedSSID(static_cast<uint8_t>(i)).c_str(),
                     static_cast<long>(HAL::WiFiHAL::getScannedRSSI(static_cast<uint8_t>(i))));
            String network(entry);
            DLOG_D(LOG_WIFI, "  %s", network.c_str());
            networks.push_back(std::move(network));
        }
        // Everything the caller needs is in `networks`: release the SDK's list.
        DLOG_D(LOG_WIFI, "Scan listed %d networks, releasing the SDK list", n);
        HAL::WiFiHAL::scanDelete();
        return true;
    }

    // Start a non-blocking scan. Returns false when one is already running (the
    // SDK holds a single result set) or when the SDK refuses to start it.
    bool startScanAsync() {
        if (scanInProgress) return false;
        scanStartedAt_ = HAL::Platform::getMillis();   // before the flag: loop() reads both
        const int16_t started = HAL::WiFiHAL::scanNetworks(true /* async */);
        if (started == -2) {
            DLOG_W(LOG_WIFI, "Wifi async scan did not start");
            lastScanSummary_ = "Scan failed";
            return false;
        }
        lastScanSummary_ = "Scanning...";
        scanInProgress = true;
        DLOG_I(LOG_WIFI, "Started async WiFi scan");
        return true;
    }

    String getLastScanSummary() const { return lastScanSummary_; }
    
    bool isSTAAPMode() const {
        return HAL::WiFiHAL::getMode() == HAL::WiFiHAL::Mode::StationAndAP;
    }
    
    /**
     * Check if currently in AP mode
     * @return true if in AP mode
     */
    bool isAPMode() const {
        HAL::WiFiHAL::Mode mode = HAL::WiFiHAL::getMode();
        return (mode == HAL::WiFiHAL::Mode::AccessPoint || mode == HAL::WiFiHAL::Mode::StationAndAP);
    }
    
    /**
     * Get AP mode information
     * @return JSON string with AP details
     */
    String getAPInfo() const {
        JsonDocument info;
        
        if (isAPMode()) {
            info["active"] = true;
            info["ssid"] = HAL::WiFiHAL::getAPSSID().c_str();
            info["ip"] = HAL::WiFiHAL::getAPIP().c_str();
            info["clients"] = HAL::WiFiHAL::getAPStationCount();
        } else {
            info["active"] = false;
        }
        
        String result;
        serializeJson(info, result);
        return result;
    }
    
    // Simple Wifi and AP management - hides mode complexity
    bool enableWifi(bool enable = true) {
        wifiEnabled = enable;
        return updateWifiMode();
    }
    
    bool enableAP(const String& apSSID, const String& apPassword = "", bool enable = true) {
        if (enable) {
            apSSID_ = apSSID;
            apPassword_ = apPassword;
            apEnabled = true;
        } else {
            apEnabled = false;
        }
        return updateWifiMode();
    }
    
    /**
     * @brief Hold the AP's name and password without turning it on.
     * Lightweight: no mode update, enableAP is left as it is. They serve the
     * rescue access point (WifiConfig::rescueAPDelay) and an AP enabled later.
     */
    void setAPCredentials(const String& apSSID, const String& apPassword) {
        apSSID_ = apSSID;
        apPassword_ = apPassword;
    }

    bool disableAP() {
        return enableAP("", "", false);
    }
    
    // Status methods that work with the new API
    bool isWifiEnabled() const { return wifiEnabled; }
    bool isAPEnabled() const { return apEnabled; }
    String getAPSSID() const { return apSSID_; }
    /// The AP name the component makes itself when none is set: "DomoticsCore-" and the MAC's last 6 digits.
    static String generatedAPSSID() {
        String mac = HAL::WiFiHAL::getMacAddress();
        mac.replace(":", "");
        return "DomoticsCore-" + mac.substring(6);
    }
    /// True while the rescue access point (WifiConfig::rescueAPDelay) is open.
    bool isRescueAPOpen() const { return rescueAPOpen_; }
    /// The rescue access point's delay in ms (WifiConfig::rescueAPDelay); 0 = off.
    uint32_t getRescueAPDelay() const { return rescueAPDelayMs_; }

    /**
     * @brief Set the rescue access point's delay alone (WifiConfig::rescueAPDelay).
     * @param delayMs How long the station must stay disconnected, in ms; 0 = off.
     * Lightweight: no mode update. The outage already counted is kept.
     */
    void setRescueAPDelay(uint32_t delayMs) {
        rescueAPDelayMs_ = delayMs;
        rescueTimer_.setInterval(delayMs);
        rescueWarned_ = false;
    }
    
    /**
     * @brief Get current WiFi configuration
     * @return Current WifiConfig (constructed from internal state)
     */
    WifiConfig getConfig() const {
        WifiConfig cfg;
        cfg.ssid = ssid;
        cfg.password = password;
        cfg.autoConnect = shouldConnect;
        cfg.enableAP = apEnabled;
        cfg.apSSID = apSSID_;
        cfg.apPassword = apPassword_;
        cfg.reconnectInterval = reconnectTimer.getInterval();
        cfg.connectionTimeout = connectionTimeoutMs_;
        cfg.rescueAPDelay = rescueAPDelayMs_;
        return cfg;
    }
    
    /**
     * @brief Set WiFi configuration
     * @param cfg New configuration to apply
     */
    void setConfig(const WifiConfig& cfg) {
        ssid = cfg.ssid;
        password = cfg.password;
        shouldConnect = cfg.autoConnect;
        wifiEnabled = cfg.autoConnect;  // Sync wifiEnabled with autoConnect for WebUI display
        apEnabled = cfg.enableAP;
        apSSID_ = cfg.apSSID;
        apPassword_ = cfg.apPassword;
        // Zero would time every attempt out at once, or retry on every loop(): keep the current value.
        if (cfg.reconnectInterval) reconnectTimer.setInterval(cfg.reconnectInterval);
        if (cfg.connectionTimeout) connectionTimeoutMs_ = cfg.connectionTimeout;
        setRescueAPDelay(cfg.rescueAPDelay);  // 0 is a value here: off
        
        DLOG_I(LOG_WIFI, "Config updated: SSID=%s, autoConnect=%d, AP=%s (enabled=%d)", 
               ssid.c_str(), wifiEnabled, apSSID_.c_str(), apEnabled);
        
        // Schedule deferred mode update — runs in next loop() iteration,
        // after all setup (callbacks, providers) is complete.
        if (wifiEnabled || apEnabled) {
            pendingModeUpdate_ = true;
        }
    }
    
    // Set config save callback for persistence (called during STA fallback)
    void setConfigSaveCallback(std::function<void(const WifiConfig&)> callback) {
        configSaveCallback_ = callback;
    }
    
    
    // Schedule deferred mode update — runs in next loop() iteration
    // after HTTP response is sent and TCP buffers freed.
    void scheduleUpdateWifiMode() {
        pendingModeUpdate_ = true;
        DLOG_I(LOG_WIFI, "WiFi mode update scheduled for next loop (heap: %u)", (unsigned)HAL::Platform::getFreeHeap());
    }
    
    // Schedule deferred config save — NVS writes deferred from HTTP handler to loop()
    // to avoid OOM when heap is critical during request handling.
    void scheduleConfigSave() {
        pendingConfigSave_ = true;
    }
    
    // Lightweight STA credential setter — avoids constructing intermediate WifiConfig
    // (which allocates 6+ Strings) during HTTP handler when heap is critical.
    // Use instead of getConfig()/setConfig() pattern in low-heap paths.
    void setSTACredentials(const String& newSsid, const String& newPassword, bool enable) {
        ssid = newSsid;
        password = newPassword;
        shouldConnect = enable;
        wifiEnabled = enable;
        DLOG_I(LOG_WIFI, "STA credentials set: SSID='%s', enabled=%d (heap: %u)",
               ssid.c_str(), enable, (unsigned)HAL::Platform::getFreeHeap());
    }

    /**
     * @brief Set the station's network as one save from a page holds it.
     * @param newSsid The network name; never empty (the page refuses it).
     * @param newPassword The password typed in the save, or nullptr when none
     * was: then the same name keeps its password, and a new name is an open
     * network (the old network's password does not follow it).
     * Lightweight: set at once; the next loop() stores the configuration and,
     * when the station is wanted, a loop() STA_SETTINGS_ANSWER_MS (1 s) after
     * the save, once the page's answer has left, leaves the network it is on
     * and tries this one; while the rescue AP is open, the AP stays open beside the attempt
     * and closes when the network answers. A later save replaces it whole.
     */
    void saveSTASettings(const String& newSsid, const String* newPassword) {
        if (newPassword) password = *newPassword;
        else if (newSsid != ssid) password = "";
        ssid = newSsid;
        staSettingsDue_ = true;
        staSettingsStored_ = false;
        staSettingsAt_ = HAL::Platform::getMillis();
        attemptSinceSTASettings_ = false;
        DLOG_I(LOG_WIFI, "STA network saved: '%s' (heap: %u)", ssid.c_str(), (unsigned)HAL::Platform::getFreeHeap());
    }

    /// True from a page's save of the station's network until loop() tries it
    /// (STA_SETTINGS_ANSWER_MS after the save).
    bool isSTASettingsApplyPending() const { return staSettingsDue_; }

    // Lightweight STA switch — flips the enable flags only and keeps the
    // configured network name and password (nothing allocated).
    void setSTAEnabled(bool enable) {
        shouldConnect = enable;
        wifiEnabled = enable;
        DLOG_I(LOG_WIFI, "STA %s, SSID='%s' kept (heap: %u)",
               enable ? "enabled" : "disabled", ssid.c_str(), (unsigned)HAL::Platform::getFreeHeap());
    }

    // Update Wifi mode based on enabled features
    bool updateWifiMode() {
        // Guard: wifiEnabled with empty SSID is invalid (partial config from crash).
        // Disable STA to prevent useless connection attempts.
        if (wifiEnabled && ssid.isEmpty()) {
            DLOG_W(LOG_WIFI, "wifiEnabled=true but SSID empty — disabling STA (stale config)");
            wifiEnabled = false;
            shouldConnect = false;
        }
        
        // Any mode but station-only takes the AP over from the rescue logic.
        if (rescueAPOpen_ && !(wifiEnabled && !apEnabled)) {
            rescueAPOpen_ = false;
            rescueAttemptDue_ = false;
            rescueSearchEnded_ = false;
            HAL::WiFiHAL::keepAPHeardWhileSearching(false);   // as closeRescueAP()
        }

        DLOG_I(LOG_WIFI, "Updating Wifi mode - Wifi: %s, AP: %s", 
               wifiEnabled ? "enabled" : "disabled", 
               apEnabled ? "enabled" : "disabled");
        
        // Ultra-low heap guard: if heap is critically low, ANY WiFi SDK call
        // may crash. Disable STA and save config to break boot loops.
        if (wifiEnabled) {
            uint32_t heapNow = HAL::Platform::getFreeHeap();
            if (heapNow < 2000) {
                DLOG_W(LOG_WIFI, "CRITICAL: heap only %u — disabling WiFi STA to prevent crash", (unsigned)heapNow);
                wifiEnabled = false;
                shouldConnect = false;
                if (configSaveCallback_) {
                    WifiConfig cfg = getConfig();   // keeps the timing fields
                    cfg.autoConnect = false;
                    configSaveCallback_(cfg);
                    DLOG_I(LOG_WIFI, "Config saved with autoConnect=false (heap guard)");
                }
                return false;
            }
        }
        
        if (wifiEnabled && apEnabled) {
            uint32_t freeHeap = HAL::Platform::getFreeHeap();
            
            if (freeHeap < 3500) {
                // Not enough heap for simultaneous AP+STA (ESP8266 needs ~3.5KB+).
                if (HAL::WiFiHAL::getAPStationCount() > 0) {
                    // Runtime: browser connected via AP — heap too low for WiFi.begin().
                    // Config save already scheduled via pendingConfigSave_ in loop()
                    // (runs before reboot timer fires). No NVS writes here to avoid OOM.
                    DLOG_W(LOG_WIFI, "AP client connected, heap too low (%u) — rebooting to apply WiFi settings", (unsigned)freeHeap);
                    pendingReboot_ = true;
                    rebootTimer_.reset();
                    rebootTimer_.enable();
                    return true;
                }
                // Boot time: no AP clients — try STA-only with AP fallback.
                // Stop AP to free ~1.5KB, then attempt STA for 30s.
                // If STA fails, AP is re-enabled and autoConnect saved as false.
                DLOG_W(LOG_WIFI, "Heap low for AP+STA (%u) — trying STA-only with AP fallback (30s)", (unsigned)freeHeap);
                HAL::WiFiHAL::stopAP();
                emit(WifiEvents::EVENT_AP_ENABLED, false);
                HAL::WiFiHAL::setMode(HAL::WiFiHAL::Mode::Station);
                
                shouldConnect = true;
                reconnectTimer.reset();
                
                // Activate fallback timer (§X: NonBlockingDelay)
                staFallbackTimer_.reset();
                staFallbackTimer_.enable();
                return true;
            }
            
            // Sufficient heap: direct simultaneous AP+STA (the AP is not
            // restarted). The one radio is shared: once the station connects,
            // the AP moves to its network's channel.
            if (freeHeap >= 10000) {
                DLOG_I(LOG_WIFI, "Enabling STA+AP mode (heap: %u)", (unsigned)freeHeap);
                HAL::WiFiHAL::setMode(HAL::WiFiHAL::Mode::StationAndAP);
                HAL::Platform::yield();
                
                bool apSuccess = HAL::WiFiHAL::startAP(apSSID_.c_str(), apPassword_.isEmpty() ? nullptr : apPassword_.c_str());
                if (apSuccess) {
                    DLOG_I(LOG_WIFI, "AP started: %s (IP: %s)", apSSID_.c_str(), HAL::WiFiHAL::getAPIP().c_str());
                    emit(WifiEvents::EVENT_AP_ENABLED, true);
                    emitNetworkReady(HAL::WiFiHAL::getAPIP());
                }
                
                shouldConnect = true;
                reconnectTimer.reset();
                return apSuccess;
            }
            
            // Constrained heap (3.5–10KB): single-radio channel sync.
            // AP and STA share one channel — stop AP first so STA can connect
            // to the router's channel, then restart AP locked to that channel
            // via the fallback success handler in loop().
            DLOG_I(LOG_WIFI, "Stopping AP for STA connection (heap: %u, channel sync)", (unsigned)freeHeap);
            HAL::WiFiHAL::stopAP();
            emit(WifiEvents::EVENT_AP_ENABLED, false);
            HAL::WiFiHAL::setMode(HAL::WiFiHAL::Mode::Station);
            
            shouldConnect = true;
            reconnectTimer.reset();
            
            // Activate fallback timer (§X: NonBlockingDelay)
            staFallbackTimer_.reset();
            staFallbackTimer_.enable();
            return true;
        } else if (wifiEnabled && !apEnabled) {
            if (rescueAPOpen_) {
                // Settings saved through the rescue AP: keep it open for the
                // person on it, and try the station at once. It closes when
                // the station connects.
                DLOG_I(LOG_WIFI, "Rescue AP kept open while the station tries its settings");
                shouldConnect = true;
                rescueAttemptDue_ = true;
                return true;
            }
            // Only Wifi requested - use STA mode
            DLOG_I(LOG_WIFI, "Enabling station mode only");
            HAL::WiFiHAL::stopAP();
            emit(WifiEvents::EVENT_AP_ENABLED, false);
            HAL::Platform::yield();  // §X: non-blocking yield for WiFi stack
            HAL::WiFiHAL::setMode(HAL::WiFiHAL::Mode::Station);
            HAL::Platform::yield();
            shouldConnect = true;
            reconnectTimer.reset();
            return true;
        } else if (!wifiEnabled && apEnabled) {
            // Only AP requested - use AP mode
            shouldConnect = false;
            isConnecting = false;
            
            // Skip restart if AP is already running with correct SSID
            // (begin() already started it — restarting would cause brief AP dropout)
            if (HAL::WiFiHAL::getMode() == HAL::WiFiHAL::Mode::AccessPoint &&
                HAL::WiFiHAL::getAPSSID() == apSSID_) {
                DLOG_I(LOG_WIFI, "AP already active: %s (IP: %s) — no restart needed",
                       apSSID_.c_str(), HAL::WiFiHAL::getAPIP().c_str());
                return true;
            }
            
            DLOG_I(LOG_WIFI, "Enabling AP mode only");
            HAL::WiFiHAL::disconnect();
            HAL::WiFiHAL::setMode(HAL::WiFiHAL::Mode::AccessPoint);
            HAL::Platform::yield();  // §X: non-blocking yield for WiFi stack
            
            bool success = HAL::WiFiHAL::startAP(apSSID_.c_str(), apPassword_.isEmpty() ? nullptr : apPassword_.c_str());
            
            if (success) {
                DLOG_I(LOG_WIFI, "AP-only mode started: %s (IP: %s)", apSSID_.c_str(), HAL::WiFiHAL::getAPIP().c_str());
                emit(WifiEvents::EVENT_AP_ENABLED, true);
                emitNetworkReady(HAL::WiFiHAL::getAPIP());
            }

            return success;
        } else {
            // Both disabled - turn off Wifi
            DLOG_I(LOG_WIFI, "Disabling all Wifi features");
            shouldConnect = false;
            isConnecting = false;
            HAL::WiFiHAL::stopAP();
            HAL::WiFiHAL::disconnectAndOff();
            return true;
        }
    }

private:
    // The station's settings saved from a page: stored, and tried now when the
    // station is wanted (see saveSTASettings()).
    void applySTASettings() {
        if (ssid.isEmpty()) return;
        pendingConfigSave_ = true;
        if (!wifiEnabled) {
            DLOG_I(LOG_WIFI, "WiFi settings stored; the station is off, not tried");
            return;
        }
        shouldConnect = true;
        // An attempt started since the save (the rescue AP's, at the save's
        // mode update) already holds these settings: it is left to finish.
        if ((isConnecting || isSTAConnected()) && attemptSinceSTASettings_) {
            return;
        }
        isConnecting = false;
        HAL::WiFiHAL::disconnect();   // the station only: an AP beside it stays
        reconnectTimer.reset();
        if (rescueAPOpen_) {
            // Tried by loop() beside the rescue AP, which closes once connected
            rescueAttemptDue_ = true;
            return;
        }
        DLOG_I(LOG_WIFI, "Trying the new WiFi settings: %s", ssid.c_str());
        startConnection();
    }

    /**
     * @brief The rescue access point, run from loop() when an SSID is configured.
     *
     * Counts how long the station has been disconnected without a break, from
     * boot or from the loss. Past rescueAPDelayMs_ it opens the AP set up on
     * the component beside the station (StationAndAP), never as an open
     * network; the station keeps trying, and the AP closes once it connects.
     * Only when the station is wanted (autoConnect) and no permanent AP is
     * set (enableAP): that one is left to updateWifiMode(). Nothing is saved.
     * Not on the ESP8266, whose heap cannot hold AP+STA while it connects.
     */
    void tickRescueAP() {
#if DOMOTICS_PLATFORM_ESP8266
        return;
#else
        if (isSTAConnected()) {
            rescueTimer_.disable();   // the next outage starts a new count
            rescueWarned_ = false;
            if (rescueAPOpen_) closeRescueAP("the station is connected");
            return;
        }
        const bool wanted = rescueAPDelayMs_ > 0 && shouldConnect && !apEnabled &&
                            !staFallbackTimer_.isEnabled() && !pendingReboot_;
        if (!wanted) {
            rescueTimer_.disable();
            if (rescueAPOpen_) closeRescueAP("the rescue AP is no longer set");
            return;
        }
        if (!rescueTimer_.isEnabled()) {
            rescueTimer_.setInterval(rescueAPDelayMs_);
            rescueTimer_.reset();
            rescueTimer_.enable();
            return;
        }
        if (rescueAPOpen_ || !rescueTimer_.isReady()) return;

        // WPA2 asks 8 characters at least; a shorter one would make the SDK
        // refuse the AP or open it without one. Never an open network.
        if (apPassword_.length() < 8) {
            if (!rescueWarned_) {
                rescueWarned_ = true;
                DLOG_W(LOG_WIFI, "WiFi lost for %u s: no rescue AP, its password is missing or under 8 characters",
                       (unsigned)(rescueAPDelayMs_ / 1000));
            }
            return;
        }
        const String name = apSSID_.isEmpty() ? generatedAPSSID() : apSSID_;
        HAL::WiFiHAL::setMode(HAL::WiFiHAL::Mode::StationAndAP);
        HAL::Platform::yield();
        if (HAL::WiFiHAL::startAP(name.c_str(), apPassword_.c_str())) {
            rescueAPOpen_ = true;
            rescueSearchedSinceOpen_ = false;
            DLOG_I(LOG_WIFI, "WiFi lost for %u s: rescue AP open: %s (IP: %s)",
                   (unsigned)(rescueAPDelayMs_ / 1000), name.c_str(), HAL::WiFiHAL::getAPIP().c_str());
            emit(WifiEvents::EVENT_AP_ENABLED, true);
            emitNetworkReady(HAL::WiFiHAL::getAPIP());
        } else {
            // Tried again after another delay.
            HAL::WiFiHAL::setMode(HAL::WiFiHAL::Mode::Station);
            DLOG_E(LOG_WIFI, "Rescue AP did not start: %s", name.c_str());
        }
#endif
    }

    // The rescue AP is open and the last attempt is too young for the next
    // automatic one: younger than one rescue delay with a phone on the AP,
    // than RESCUE_SEARCH_PERIOD_MS with nobody on it (RESCUE_FIRST_SEARCH_MS
    // for the first one since the AP opened), unless a join ended it.
    bool rescueAPHoldsSearch() const {
        if (!rescueAPOpen_) return false;
        const uint32_t since = HAL::Platform::getMillis() - lastAttemptAt_;
        if (HAL::WiFiHAL::getAPStationCount() > 0) return since < rescueAPDelayMs_;
        if (rescueSearchEnded_) return false;
        return since < (rescueSearchedSinceOpen_ ? RESCUE_SEARCH_PERIOD_MS : RESCUE_FIRST_SEARCH_MS);
    }

    void closeRescueAP(const char* why) {
        rescueAPOpen_ = false;
        rescueAttemptDue_ = false;
        rescueSearchEnded_ = false;
        // The scan parameters in place before the AP opened come back now,
        // not at the next outage: the scans of a connected station (the
        // page's network list, the application's) run as before (#555). With
        // the radio busy (a search running), the IDF refuses it and they
        // come back with the next connect() made with no AP open.
        HAL::WiFiHAL::keepAPHeardWhileSearching(false);
        HAL::WiFiHAL::stopAP();
        HAL::WiFiHAL::setMode(HAL::WiFiHAL::Mode::Station);
        DLOG_I(LOG_WIFI, "Rescue AP closed: %s", why);
        emit(WifiEvents::EVENT_AP_ENABLED, false);
    }

    // Read back an async scan once the SDK has results, and release the flag.
    void pollScanCompletion() {
        if (scanInProgress) {
            int res = HAL::WiFiHAL::scanComplete();
            if (res == -1 && HAL::Platform::getMillis() - scanStartedAt_ > SCAN_DEADLINE_MS) {
                DLOG_W(LOG_WIFI, "Wifi async scan unanswered after %u ms", (unsigned)SCAN_DEADLINE_MS);
                HAL::WiFiHAL::scanDelete();
                lastScanSummary_ = "Scan failed";
                scanInProgress = false;
            } else if (res == -2) {  // WIFI_SCAN_FAILED
                DLOG_W(LOG_WIFI, "Wifi async scan failed");
                HAL::WiFiHAL::scanDelete();   // a result landing later is not kept
                lastScanSummary_ = "Scan failed";
                scanInProgress = false;
            } else if (res >= 0) {
                // One stack buffer and one reservation: 48 bytes an entry covers a
                // 32-character SSID, " (-100 dBm)" and the separator. The String
                // getScannedSSID() returns by value is the one allocation per
                // network this cannot avoid.
                const int shown = (res < 10) ? res : 10;
                char entry[64];  // 32-char SSID + " (-100 dBm)" + ", ", with headroom
                String summary;
                summary.reserve(static_cast<unsigned int>(shown) * 48);
                for (int i = 0; i < shown; ++i) {
                    // The String returned by getScannedSSID() lives until the end
                    // of this full expression, so c_str() is valid throughout.
                    snprintf(entry, sizeof(entry), "%s%s (%ld dBm)",
                             (i ? ", " : ""),
                             HAL::WiFiHAL::getScannedSSID(static_cast<uint8_t>(i)).c_str(),
                             static_cast<long>(HAL::WiFiHAL::getScannedRSSI(static_cast<uint8_t>(i))));
                    summary += entry;
                }
                // Copy, not move: the reservation above is a worst case, and the
                // member is held for the component's lifetime. Assignment
                // right-sizes it.
                lastScanSummary_ = res ? summary : String("No networks found");
                HAL::WiFiHAL::scanDelete();
                scanInProgress = false;
                DLOG_I(LOG_WIFI, "Async scan complete: %d networks", res);
            }
        }
    }

    /**
     * @brief Publish `network/ready` carrying the address as bytes.
     *
     * BUG-30. These seven call sites used to be
     * `emit(EVENT_NETWORK_READY, HAL::WiFiHAL::getAPIP())`, which handed the bus a
     * `String` **temporary**. `EventBus::publish`'s topic overload byte-copies its
     * argument — pointer, length, capacity — into a queue that dispatches later, by
     * which time the temporary is long destroyed and its buffer freed. On ESP8266
     * the small-string buffer holds a handful of characters, so any address of
     * eleven or more was a heap read after free: most of them, and the
     * `192.168.4.1` access-point default exactly.
     *
     * Taking the address by `const String&` keeps the temporary alive for the whole
     * call, and the sized overload deep-copies the bytes into an event that owns
     * them. Subscribers receive a NUL-terminated `const char*`; `length() + 1`
     * carries the NUL.
     */
    void emitNetworkReady(const String& address) {
        emit(WifiEvents::EVENT_NETWORK_READY, address.c_str(), address.length() + 1, false);
    }

    ComponentStatus connectToWifi() {
        if (ssid.isEmpty()) {
            DLOG_I(LOG_WIFI, "Wifi SSID not configured - starting in AP mode");
            
            // Generate AP SSID from MAC address for uniqueness
            String apSSID = generatedAPSSID();
            
            HAL::WiFiHAL::setMode(HAL::WiFiHAL::Mode::AccessPoint);
            HAL::WiFiHAL::startAP(apSSID.c_str()); // No password for easy access
            DLOG_I(LOG_WIFI, "AP mode started: %s (open network)", apSSID.c_str());
            DLOG_I(LOG_WIFI, "AP IP address: %s", HAL::WiFiHAL::getAPIP().c_str());
            // Reflect state in internal flags so UI initial values are correct
            apEnabled = true;
            wifiEnabled = false;
            apSSID_ = apSSID;
            // Emit events for AP mode
            emit(WifiEvents::EVENT_AP_ENABLED, true);
            emitNetworkReady(HAL::WiFiHAL::getAPIP());
            return ComponentStatus::Success;
        }
        
        // Start non-blocking connection
        startConnection();
        
        // Return pending status - actual result will be determined in loop()
        return ComponentStatus::Success;
    }
    
    void startConnection() {
        if (isConnecting) return; // Already connecting
        
        // Heap guard: WiFi.begin() + WPA handshake needs ~1.5-2KB.
        // Checked here (not in HTTP handler) because HTTP buffers are freed by now.
        uint32_t freeHeap = HAL::Platform::getFreeHeap();
        if (freeHeap < 2500) {
            DLOG_W(LOG_WIFI, "Deferring WiFi connect: heap too low (%u bytes, need 2500+)", (unsigned)freeHeap);
            return; // Will retry on next reconnectTimer tick
        }
        
        DLOG_I(LOG_WIFI, "Connecting to Wifi: %s (heap: %u)", ssid.c_str(), (unsigned)freeHeap);
        // The core still says connected to a connection that lost its
        // address (#621): the ESP32 core's begin() with the same settings
        // returns at once on a "connected" status, so the station leaves first.
        if (HAL::WiFiHAL::isConnected() && !isSTAConnected()) {
            HAL::WiFiHAL::disconnect();
        }
#ifdef DOMOTICS_WIFI_NO_SLEEP
        // Measurement build: modem sleep off, to compare upload speed/RTT/retransmissions.
        // Here, just before every station attempt, so credentials given at
        // construction and credentials arriving later (stored settings,
        // setCredentials(), the WebUI) all connect with sleep off.
        HAL::WiFiHAL::setSleep(false);
#endif
        // Beside the rescue AP, the search returns to the AP's channel for
        // 150 ms between the channels it searches, so a client joining the
        // AP during the search is refused less often (#555).
        HAL::WiFiHAL::connect(ssid.c_str(), password.c_str(), rescueAPOpen_);
        
        isConnecting = true;
        connectionStartTime = HAL::Platform::getMillis();
        lastAttemptAt_ = connectionStartTime;
        if (rescueAPOpen_) rescueSearchedSinceOpen_ = true;
        rescueSearchMayEnd_ = rescueAPOpen_ && HAL::WiFiHAL::getAPStationCount() == 0 && !rescueSearchEnded_;
        rescueSearchEnded_ = false;
        lastAttemptSsid_ = ssid;
        lastAttemptPassword_ = password;
        attemptSinceSTASettings_ = true;
        connectionTimer.reset();
    }
    
    // An address the station holds: the HALs give 0.0.0.0 for none (the
    // ESP8266 core's IPAddress "(IP unset)").
    static bool stationHasAddress() {
        const String ip = HAL::WiFiHAL::getLocalIP();
        return !ip.isEmpty() && ip != "0.0.0.0" && ip != "(IP unset)";
    }

    // Follows the station's address while the core says connected (#621):
    // see staHadAddress_.
    void trackStationAddress() {
        if (!HAL::WiFiHAL::isConnected()) {
            staHadAddress_ = false;
            staAddressLost_ = false;
            return;
        }
        if (stationHasAddress()) {
            staHadAddress_ = true;
            staAddressLost_ = false;
        } else if (staHadAddress_ && !staAddressLost_) {
            staAddressLost_ = true;
            DLOG_W(LOG_WIFI, "WiFi lost: the station has no address (status %s): trying again",
                   getConnectionStatusString().c_str());
        }
    }

    // Additional utility methods
    // Switches on the core's named constants, not on numbers: the cores do not
    // share one numbering. ESP32 has WL_DISCONNECTED = 6; ESP8266 core 3.x has
    // WL_WRONG_PASSWORD = 6 and WL_DISCONNECTED = 7. The HAL that defines
    // WL_WRONG_PASSWORD says so with DOMOTICS_WIFI_HAS_WRONG_PASSWORD
    // (Wifi_ESP8266.h; Wifi_Stub.h under DOMOTICS_WIFI_STUB_ESP8266_STATUS).
    // ESP32 core 3 and later add WL_STOPPED = 254, a station that is not
    // started; the HAL that has it says so with DOMOTICS_WIFI_HAS_STOPPED.
    String getConnectionStatusString() const {
        uint8_t status = HAL::WiFiHAL::getRawStatus();
        switch (status) {
            case WL_IDLE_STATUS:     return "Idle";
            case WL_NO_SSID_AVAIL:   return "SSID not available";
            case WL_SCAN_COMPLETED:  return "Scan completed";
            case WL_CONNECTED:       return "Connected";
            case WL_CONNECT_FAILED:  return "Connection failed";
            case WL_CONNECTION_LOST: return "Connection lost";
#if DOMOTICS_WIFI_HAS_WRONG_PASSWORD
            case WL_WRONG_PASSWORD:  return "Wrong password";
#endif
            case WL_DISCONNECTED:    return "Disconnected";
#if DOMOTICS_WIFI_HAS_STOPPED
            case WL_STOPPED:         return "Stopped";
#endif
            default: return "Unknown (" + String(status) + ")";
        }
    }
};


} // namespace Components
} // namespace DomoticsCore

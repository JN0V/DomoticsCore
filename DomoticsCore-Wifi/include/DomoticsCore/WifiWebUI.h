#pragma once

#include "DomoticsCore/Wifi.h"
#include "DomoticsCore/IWebUIProvider.h"
#include "DomoticsCore/Logger.h"
#include <functional>

#define LOG_WIFI_WEBUI "WIFI_WEBUI"

namespace DomoticsCore {
namespace Components {

namespace WebUI {

class WifiWebUI : public CachingWebUIProvider {
    WifiComponent* wifi; // non-owning
    std::function<void(const Components::WifiConfig&)> onConfigChanged; // unified callback for config persistence
    // Pending AP SSID typed while AP is disabled (applied on next enable)
    String pendingApSsid;
    // A network name or password sent alone was refused: the client is a page
    // opened before #465 (or a script like it), which sends a save one field
    // a request, the name and password first, the ticks last. The fields it
    // sends next belong to that refused save and are refused with it, so its
    // ticks never close the AP or turn the station on without the network
    // they went with. A whole save ("save" request) ends it; so does a restart.
    bool splitSaveRefused = false;

    // ============================================================================
    // State tracking using LazyState helper for timing-independent initialization
    // ============================================================================
    
    // BADGE STATES (Simple bool for header badges)
    LazyState<bool> wifiStatusState;     // STA badge: connected?
    LazyState<bool> apStatusState;       // AP badge: active?
    
    // COMPONENT CARD STATES (Runtime details for Components tab)
    struct STAComponentState {
        bool connected;
        String ssid;      // Currently connected network
        String ip;
        
        bool operator==(const STAComponentState& other) const {
            return connected == other.connected && ssid == other.ssid && ip == other.ip;
        }
        bool operator!=(const STAComponentState& other) const { return !(*this == other); }
    };
    LazyState<STAComponentState> staComponentState;
    
    // SETTINGS CARD STATES (Configuration for Settings tab)
    struct STASettingsState {
        bool enabled;
        String ssid;      // Configured/target network
        
        bool operator==(const STASettingsState& other) const {
            return enabled == other.enabled && ssid == other.ssid;
        }
        bool operator!=(const STASettingsState& other) const { return !(*this == other); }
    };
    LazyState<STASettingsState> staSettingsState;
    
    struct APSettingsState {
        bool enabled;
        String ssid;      // Configured AP SSID
        
        bool operator==(const APSettingsState& other) const {
            return enabled == other.enabled && ssid == other.ssid;
        }
        bool operator!=(const APSettingsState& other) const { return !(*this == other); }
    };
    LazyState<APSettingsState> apSettingsState;

    // SCAN CARD STATE (the component's summary, which this provider only reads)
    LazyState<String> scanSummaryState;

    static constexpr uint32_t MAX_RESCUE_DELAY_MIN = 1440;  // a day
    
public:
    explicit WifiWebUI(WifiComponent* c) : wifi(c) {
        // State will be lazily initialized on first hasDataChanged() call
        // to ensure WiFi component is fully initialized
    }

    // Set callback for config persistence (optional) - unified callback
    void setConfigSaveCallback(std::function<void(const Components::WifiConfig&)> callback) {
        onConfigChanged = callback;
    }

    String getWebUIName() const override { return wifi ? wifi->metadata.name : String("Wifi"); }
    String getWebUIVersion() const override { return wifi ? wifi->metadata.version : String(); }

protected:
    // CachingWebUIProvider: build contexts once, they're cached.
    // Each one costs an entry and its fields on the heap, which is why the
    // settings of both modes share a card.
    void buildContexts(std::vector<WebUIContext>& ctxs) override {
        DLOG_I(LOG_WIFI_WEBUI, "Building WiFi WebUI contexts, wifi=%p", (void*)wifi);
        if (!wifi) {
            DLOG_W(LOG_WIFI_WEBUI, "WiFi pointer is null, skipping context build");
            return;
        }

        // Single header badge showing network status (STA or AP)
        ctxs.push_back(WebUIContext::statusBadge("wifi_status", "Network", "dc-wifi").withRealTime(2000));

        // Components tab - compact status display
        ctxs.push_back(WebUIContext{
            "wifi_component", "WiFi", "dc-wifi", WebUILocation::ComponentDetail
        }
        .withField(WebUIField("mode", "Mode", WebUIFieldType::Display, "AP", "", true))
        .withField(WebUIField("ssid_now", "Network", WebUIFieldType::Display, "", "", true))
        .withField(WebUIField("ip", "IP", WebUIFieldType::Display, "0.0.0.0", "", true))
        .withRealTime(2000));

        // Unified settings - STA and AP in one card with clear sections
        ctxs.push_back(WebUIContext::settings("wifi_settings", "WiFi Configuration")
            // STA Mode
            .withField(WebUIField("wifi_enabled", "Connect to Network", WebUIFieldType::Boolean, "false"))
            .withField(WebUIField("ssid", "Network SSID", WebUIFieldType::Text, ""))
            .withField(WebUIField("sta_password", "Password", WebUIFieldType::Password, ""))
            // AP Mode  
            .withField(WebUIField("ap_enabled", "Enable Access Point", WebUIFieldType::Boolean, "true"))
            .withField(WebUIField("ap_ssid", "AP Name", WebUIFieldType::Text, "DomoticsCore-AP"))
#if !DOMOTICS_PLATFORM_ESP8266
            // The rescue AP (ESP32 only): minutes of lost network before the AP opens
            .withField(WebUIField("rescue_delay", "Rescue AP after (min, 0 = off)", WebUIFieldType::Number, "0"))
#endif
            .withAPI("/api/wifi")
            .withRealTime(5000)
            // One Save is one request: the name, the password and the ticks
            // are taken together, never one by one (#465).
            .withSaveTogether()
        );

        // The scan has its own always-interactive card: in a normal settings
        // card every control is locked until Edit is pressed, and the update
        // tick skips a card being edited — so the result could never be drawn
        // at the moment it arrives.
        ctxs.push_back(WebUIContext::settings("wifi_scan", "WiFi Networks", "dc-wifi")
            .withAlwaysInteractive()
            .withField(WebUIField("scan_networks", "Scan Networks", WebUIFieldType::Button, ""))
            .withField(WebUIField("scan_result", "Networks", WebUIFieldType::Display, "No scan yet", "", true))
            .withAPI("/api/wifi")
            .withRealTime(3000)
        );
    }

public:

    String handleWebUIRequest(const String& contextId, const String& endpoint, const String& method, const std::map<String, String>& params) override {
        if (!wifi) return "{\"success\":false,\"error\":\"Component not available\"}";
        if (method != "POST") return "{\"success\":false,\"error\":\"Method not allowed\"}";
        // Backward compatibility: accept the legacy context id as STA settings
        if (contextId != "wifi_settings" && contextId != "wifi_sta_settings" &&
            contextId != "wifi_scan") {
            return "{\"success\":false,\"error\":\"Unknown context\"}";
        }
        auto f = params.find("field");
        auto v = params.find("value");
        if (f == params.end() || v == params.end()) return "{\"success\":false,\"error\":\"Invalid request\"}";
        const String& field = f->second;
        const String& value = v->second;
        // The scan card declares one field and answers for that one only.
        if (contextId == "wifi_scan") {
            if (field != "scan_networks") return "{\"success\":false,\"error\":\"Unknown field\"}";
            return startScan();
        }
        if (field == "scan_networks") return startScan();

        CardSave save;
        if (field == "save") {
            splitSaveRefused = false;
            // One Save of the card (withSaveTogether()): a JSON object of the
            // fields it changed, taken together or refused together.
            JsonDocument doc;
            if (deserializeJson(doc, value) || !doc.is<JsonObject>()) {
                return "{\"success\":false,\"error\":\"Invalid request\"}";
            }
            for (JsonPair kv : doc.as<JsonObject>()) {
                if (!save.take(String(kv.key().c_str()), jsonText(kv.value()))) {
                    return "{\"success\":false,\"error\":\"Unknown field\"}";
                }
            }
        } else if (field == "ssid" || field == "sta_password" || splitSaveRefused) {
            // The network's name or password alone is half a save: a page
            // opened before #465, or a script, sends the other half as
            // another request. Refused, so nothing of it is tried nor stored;
            // a network is saved whole, in one "save" request. The fields
            // such a client sends after it are the rest of that save: its
            // ticks, refused too (splitSaveRefused).
            if (!save.take(field, value)) return "{\"success\":false,\"error\":\"Unknown field\"}";
            splitSaveRefused = true;
            DLOG_W(LOG_WIFI_WEBUI, "'%s' sent alone refused: the network is saved in one save", field.c_str());
            staSettingsState.reset();
            return String("{\"success\":false,\"error\":\"The network name and password are saved together: reload the page\",\"field\":\"") +
                   field + "\"}";
        } else if (!save.take(field, value)) {
            // Another field alone, as a client of the API sends it: a save of that field.
            return "{\"success\":false,\"error\":\"Unknown field\"}";
        }
        return applySave(save);
    }

private:
    // What one save of the settings card holds: each field it changed.
    struct CardSave {
        bool hasSsid = false, hasPassword = false, hasEnabled = false;
        bool hasApEnabled = false, hasApSsid = false, hasRescue = false;
        bool enabled = false, apEnabled = false;
        String ssid, password, apSsid, rescue;

        static bool isOn(const String& v) { return v == "true" || v == "1" || v == "on"; }

        // False for a field the card does not hold.
        bool take(const String& name, const String& value) {
            if (name == "ssid") { hasSsid = true; ssid = value; }
            else if (name == "sta_password") { hasPassword = true; password = value; }
            else if (name == "wifi_enabled") { hasEnabled = true; enabled = isOn(value); }
            else if (name == "ap_enabled") { hasApEnabled = true; apEnabled = isOn(value); }
            else if (name == "ap_ssid") { hasApSsid = true; apSsid = value; }
#if !DOMOTICS_PLATFORM_ESP8266
            else if (name == "rescue_delay") { hasRescue = true; rescue = value; }
#endif
            else return false;
            return true;
        }
    };

    // A value of a save as the field's own request carries it: a string as
    // it is; a tick or a number as its JSON text ("true", "10").
    static String jsonText(JsonVariantConst v) {
        if (v.is<const char*>()) return String(v.as<const char*>());
        char buf[24];
        serializeJson(v, buf, sizeof(buf));
        return String(buf);
    }

    String startScan() {
        if (!wifi->startScanAsync()) {
            return wifi->getLastScanSummary() == "Scan failed"
                ? "{\"success\":false,\"error\":\"Scan did not start\"}"
                : "{\"success\":false,\"error\":\"Scan already running\"}";
        }
        return "{\"success\":true}";
    }

    // A save of the card: every field checked first, so a refusal takes
    // nothing of it; then each taken, the station's network in one step.
    String applySave(const CardSave& save) {
        // An empty name: refused, the network and its password kept.
        if (save.hasSsid && save.ssid.isEmpty()) {
            DLOG_W(LOG_WIFI_WEBUI, "Empty SSID refused: the network is kept");
            staSettingsState.reset();
            return "{\"success\":false,\"error\":\"SSID required\",\"field\":\"ssid\",\"refresh\":true}";
        }
        const String& newSsid = save.hasSsid ? save.ssid : wifi->getConfiguredSSID();
        // Validate: cannot enable STA without SSID
        if (save.hasEnabled && save.enabled && newSsid.isEmpty()) {
            DLOG_W(LOG_WIFI_WEBUI, "Cannot enable WiFi: no SSID configured");
            staSettingsState.reset();
            return "{\"success\":false,\"error\":\"SSID required\",\"field\":\"wifi_enabled\",\"refresh\":true}";
        }
#if !DOMOTICS_PLATFORM_ESP8266
        // Minutes, up to a day; 0 turns the rescue AP off. Its name and
        // password are the AP's own.
        uint32_t minutes = 0;
        if (save.hasRescue) {
            if (!webUIParseUnsigned(save.rescue, minutes) || minutes > MAX_RESCUE_DELAY_MIN) {
                DLOG_W(LOG_WIFI_WEBUI, "Invalid rescue AP delay '%s'", save.rescue.c_str());
                return "{\"success\":false,\"error\":\"Invalid delay\",\"field\":\"rescue_delay\"}";
            }
            // Never an open network: without an AP password of 8
            // characters the rescue AP cannot open, so say so here.
            if (minutes > 0 && wifi->getConfig().apPassword.length() < 8) {
                DLOG_W(LOG_WIFI_WEBUI, "Rescue AP delay refused: no AP password of 8 characters or more");
                return "{\"success\":false,\"error\":\"The rescue AP cannot open: it needs an AP password of 8 characters or more\",\"field\":\"rescue_delay\"}";
            }
        }
#endif

        // The station's network: name and password set together, stored and
        // tried by the component's next loop() (WifiComponent::saveSTASettings()),
        // tick or no tick. No password typed: the same name keeps its own, a
        // new name is an open network.
        if (save.hasSsid || save.hasPassword) {
            if (save.hasPassword) {
                DLOG_D(LOG_WIFI_WEBUI, "Updated password (length: %d)", save.password.length());
            }
            DLOG_D(LOG_WIFI_WEBUI, "Updated SSID to: '%s'", newSsid.c_str());
            const String ssidCopy = newSsid;   // newSsid may be the component's own
            wifi->saveSTASettings(ssidCopy, save.hasPassword ? &save.password : nullptr);
            staSettingsState.reset();
        }
#if !DOMOTICS_PLATFORM_ESP8266
        if (save.hasRescue) {
            wifi->setRescueAPDelay(minutes * 60000UL);
            wifi->scheduleConfigSave();
        }
#endif
        if (save.hasApSsid) {
            // Update AP SSID immediately if AP enabled
            String newAp = save.apSsid;
            if (newAp.isEmpty()) newAp = "DomoticsCore-AP";
            if (wifi->isAPEnabled()) {
                // Use Get → Override → Set pattern
                Components::WifiConfig cfg = wifi->getConfig();
                cfg.apSSID = newAp;
                wifi->setConfig(cfg);
                wifi->scheduleUpdateWifiMode();
                // Defer config save to loop()
                wifi->scheduleConfigSave();
            } else {
                // Store for when AP gets enabled later
                pendingApSsid = newAp;
            }
        }
        if (save.hasEnabled) {
            // Lightweight path: flip the flags only. The network of this save
            // is already set on the component.
            if (save.enabled) {
                DLOG_I(LOG_WIFI_WEBUI, "Enabling WiFi with SSID='%s' (heap: %u)", wifi->getConfiguredSSID().c_str(), (unsigned)HAL::Platform::getFreeHeap());
            } else {
                // The saved network name and password are kept for the next switch-on
                DLOG_I(LOG_WIFI_WEBUI, "Disabling WiFi");
            }
            wifi->setSTAEnabled(save.enabled);
            wifi->scheduleUpdateWifiMode();
            wifi->scheduleConfigSave();
            wifiStatusState.reset();
            apStatusState.reset();
            staComponentState.reset();
            staSettingsState.reset();
        }
        if (save.hasApEnabled) {
            // Use Get → Override → Set pattern
            Components::WifiConfig cfg = wifi->getConfig();
            if (save.apEnabled) {
                // Use pending AP SSID if set; otherwise current configured AP SSID; else default
                String apName = pendingApSsid.length() ? pendingApSsid : (cfg.apSSID.length() ? cfg.apSSID : String("DomoticsCore-AP"));
                cfg.enableAP = true;
                cfg.apSSID = apName;
                // Clear pending once applied
                pendingApSsid = "";
            } else {
                cfg.enableAP = false;
                // When disabling AP, the station takes over its network
                // (the network of this save is already set)
                if (cfg.ssid.length()) {
                    cfg.autoConnect = true;
                    DLOG_I(LOG_WIFI_WEBUI, "Applying STA credentials: SSID='%s'", cfg.ssid.c_str());
                }
            }
            // Apply config — deferred to next loop()
            wifi->setConfig(cfg);
            wifi->scheduleUpdateWifiMode();
            // Defer config save to loop()
            wifi->scheduleConfigSave();
            // Force next delta update for header badges and cards
            wifiStatusState.reset();
            apStatusState.reset();
            staComponentState.reset();
            apSettingsState.reset();
        }
        return "{\"success\":true}";
    }

public:
    String getWebUIData(const String& contextId) override {
        if (!wifi) return "{}";
        if (contextId == "wifi_component") {
            JsonDocument doc;
            // Determine mode: STA, AP, or STA+AP
            bool sta = wifi->isSTAConnected();
            bool ap = wifi->isAPEnabled() || wifi->isRescueAPOpen();
            doc["mode"] = sta && ap ? "STA+AP" : (sta ? "STA" : (ap ? "AP" : "Off"));
            doc["ssid_now"] = sta ? wifi->getSSID() : wifi->getAPSSID();
            doc["ip"] = wifi->getLocalIP();
            String json; serializeJson(doc, json); return json;
        }
        if (contextId == "wifi_settings" || contextId == "wifi_sta_settings") {
            JsonDocument doc;
            // STA fields
            doc["wifi_enabled"] = wifi->isWifiEnabled() ? "true" : "false";
            doc["ssid"] = wifi->getConfiguredSSID();
            doc["sta_password"] = ""; // never echo back
            // AP fields
            doc["ap_enabled"] = wifi->isAPEnabled() ? "true" : "false";
            doc["ap_ssid"] = wifi->getAPSSID().length() ? wifi->getAPSSID() : (pendingApSsid.length() ? pendingApSsid : String("DomoticsCore-AP"));
#if !DOMOTICS_PLATFORM_ESP8266
            doc["rescue_delay"] = (unsigned long)(wifi->getRescueAPDelay() / 60000UL);
#endif
            String json; serializeJson(doc, json); return json;
        }
        if (contextId == "wifi_scan") {
            JsonDocument doc;
            String summary = wifi->getLastScanSummary();
            // Empty means no scan has run; a finished scan always says something.
            doc["scan_result"] = summary.length() ? summary : String("No scan yet");
            String json; serializeJson(doc, json); return json;
        }
        if (contextId == "wifi_status") {
            JsonDocument doc;
            bool sta = wifi->isSTAConnected();
            bool ap = wifi->isAPEnabled() || wifi->isRescueAPOpen();
            // State for badge color
            doc["state"] = (sta || ap) ? "ON" : "OFF";
            // Icon for dynamic switching (uses existing CSS icons)
            doc["icon"] = sta && ap ? "dc-wifi-both" : (sta ? "dc-wifi" : (ap ? "dc-wifi-ap" : "dc-wifi-off"));
            // Tooltip: mode + network name with fallbacks
            if (sta && ap) {
                String ssid = wifi->getSSID();
                doc["tooltip"] = ssid.length() ? ssid.c_str() : "WiFi+AP";
            } else if (sta) {
                String ssid = wifi->getSSID();
                doc["tooltip"] = ssid.length() ? ssid.c_str() : "Connected";
            } else if (ap) {
                String apSsid = wifi->getAPSSID();
                doc["tooltip"] = apSsid.length() ? apSsid.c_str() : "AP Mode";
            } else {
                doc["tooltip"] = "Off";
            }
            String json; serializeJson(doc, json); return json;
        }
        return "{}";
    }
    
    bool hasDataChanged(const String& contextId) override {
        if (!wifi) return false;
        
        // Use LazyState helper for timing-independent change tracking
        if (contextId == "wifi_status") {
            // Track both STA and AP status changes
            bool current = wifi->isSTAConnected() || wifi->isAPEnabled() || wifi->isRescueAPOpen();
            return wifiStatusState.hasChanged(current);
        }
        else if (contextId == "wifi_component") {
            STAComponentState current = {
                wifi->isSTAConnected(),
                wifi->getSSID(),
                wifi->getLocalIP()
            };
            return staComponentState.hasChanged(current);
        }
        else if (contextId == "wifi_settings" || contextId == "wifi_sta_settings") {
            // Unified settings - track both STA and AP changes
            STASettingsState current = {
                wifi->isWifiEnabled(),
                wifi->getConfiguredSSID()
            };
            bool staChanged = staSettingsState.hasChanged(current);
            APSettingsState apCurrent = {
                wifi->isAPEnabled(),
                wifi->getAPSSID()
            };
            bool apChanged = apSettingsState.hasChanged(apCurrent);
            return staChanged || apChanged;
        }
        else if (contextId == "wifi_scan") {
            return scanSummaryState.hasChanged(wifi->getLastScanSummary());
        }
        else {
            // Unknown context, always send
            return true;
        }
    }
};

} // namespace WebUI
} // namespace Components
} // namespace DomoticsCore

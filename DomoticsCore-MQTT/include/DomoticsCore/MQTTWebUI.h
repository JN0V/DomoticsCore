#pragma once

#include "DomoticsCore/MQTT.h"
#include "DomoticsCore/IWebUIProvider.h"
#include "DomoticsCore/WebUI.h"
#include "DomoticsCore/BaseWebUIComponents.h"
#include <ArduinoJson.h>

namespace DomoticsCore {
namespace Components {
namespace WebUI {

/**
 * @brief WebUI provider for MQTT component
 * 
 * Provides web interface for MQTT configuration, monitoring, and testing.
 * Uses composition pattern - holds non-owning pointer to MQTT component.
 * 
 * UI Contexts:
 * - mqtt_status: Header badge showing connection status
 * - mqtt_settings: Settings card for configuration
 * - mqtt_detail: Component detail with statistics and test interface
 * 
 * @example Usage
 * ```cpp
 * auto* webui = core.getComponent<WebUIComponent>("WebUI");
 * auto* mqtt = core.getComponent<MQTTComponent>("MQTT");
 * if (webui && mqtt) {
 *     webui->registerProviderWithComponent(new MQTTWebUI(mqtt), mqtt);
 * }
 * ```
 */
class MQTTWebUI : public CachingWebUIProvider {
public:
    /**
     * @brief Construct WebUI provider
     * @param component Non-owning pointer to MQTT component
     */
    explicit MQTTWebUI(MQTTComponent* component)
        : mqtt(component) {}

    /**
     * @brief Set callback for MQTT configuration persistence (optional)
     */
    void setConfigSaveCallback(std::function<void(const MQTTConfig&)> callback) {
        onConfigSaved = callback;
    }

    // ========== IWebUIProvider Interface ==========

    String getWebUIName() const override {
        return mqtt ? mqtt->metadata.name : String("MQTT");
    }

    String getWebUIVersion() const override {
        return mqtt ? mqtt->metadata.version : String();
    }

protected:
    void buildContexts(std::vector<WebUIContext>& contexts) override {
        if (!mqtt) return;

        // One field per statement, each context moved into the list: a chain
        // of withField(WebUIField(...)) keeps every temporary field alive to
        // the end of its expression, and they summed to 1.8 KB of the
        // ESP8266's 4 KB stack (#302).

        // Header status badge - placeholder values, real values from getWebUIData()
        WebUIContext status = WebUIContext::statusBadge("mqtt_status", "MQTT", "dc-mqtt");
        status.withField(WebUIField("state", "State", WebUIFieldType::Status, "OFF"));
        status.withRealTime(2000).withAPI("/api/mqtt/status");
        contexts.push_back(std::move(status));

        // Settings card - placeholder values
        WebUIContext settings = WebUIContext::settings("mqtt_settings", "MQTT Configuration");
        settings.withField(WebUIField("enabled", "MQTT Enabled", WebUIFieldType::Boolean, "false"));
        settings.withField(WebUIField("broker", "Broker Address", WebUIFieldType::Text, ""));
        settings.withField(WebUIField("port", "Port", WebUIFieldType::Number, "1883"));
        settings.withField(WebUIField("username", "Username", WebUIFieldType::Text, ""));
        settings.withField(WebUIField("password", "Password", WebUIFieldType::Text, ""));
        settings.withField(WebUIField("client_id", "Client ID", WebUIFieldType::Text, ""));
        settings.withField(WebUIField("use_tls", "Use TLS/SSL", WebUIFieldType::Boolean, "false"));
        settings.withField(WebUIField("lwt_enabled", "Last Will Enabled", WebUIFieldType::Boolean, "false"));
        settings.withField(WebUIField("lwt_topic", "LWT Topic", WebUIFieldType::Text, ""));
        settings.withField(WebUIField("lwt_message", "LWT Message", WebUIFieldType::Text, ""));
        settings.withAPI("/api/mqtt/settings");
        contexts.push_back(std::move(settings));

        // Component detail with statistics - placeholder values
        WebUIContext detail = WebUIContext("mqtt_detail", "MQTT Client", "dc-mqtt",
                                          WebUILocation::ComponentDetail);
        detail.withField(WebUIField("broker_addr", "Broker", WebUIFieldType::Text, ""));
        detail.withField(WebUIField("state", "Connection State", WebUIFieldType::Status, "Disconnected"));
        detail.withField(WebUIField("uptime", "Uptime", WebUIFieldType::Text, "0s"));
        detail.withField(WebUIField("detail_client_id", "Client ID", WebUIFieldType::Text, ""));
        detail.withField(WebUIField("publish_count", "Messages Published", WebUIFieldType::Number, "0"));
        detail.withField(WebUIField("receive_count", "Messages Received", WebUIFieldType::Number, "0"));
        detail.withField(WebUIField("subscription_count", "Active Subscriptions", WebUIFieldType::Number, "0"));
        detail.withField(WebUIField("queue_size", "Queued Messages", WebUIFieldType::Number, "0"));
        detail.withField(WebUIField("reconnect_count", "Reconnections", WebUIFieldType::Number, "0"));
        detail.withField(WebUIField("error_count", "Publish Errors", WebUIFieldType::Number, "0"));
        detail.withRealTime(1000).withAPI("/api/mqtt/detail");
        contexts.push_back(std::move(detail));
    }

public:
    
    String getWebUIData(const String& contextId) override {
        if (!mqtt) return "{}";
        
        JsonDocument doc;
        
        if (contextId == "mqtt_status") {
            const String label = mqtt->getStateString();
            // Primary state used by app.js to toggle 'active' class (true/false)
            doc["state"] = mqtt->isConnected() ? "true" : "false";
            // Provide normalized code + human label additionally
            String code = "unknown";
            if (label == "Connected") code = "connected";
            else if (label == "Connecting") code = "connecting";
            else if (label == "Disconnected") code = "disconnected";
            else if (label == "Error") code = "error";
            doc["state_label"] = label;
            doc["connected"] = mqtt->isConnected();
            doc["state_code"] = code;
            
        } else if (contextId == "mqtt_settings") {
            const MQTTConfig& cfg = mqtt->getConfig();
            doc["enabled"] = cfg.enabled;
            doc["broker"] = cfg.broker;
            doc["port"] = cfg.port;
            doc["username"] = cfg.username;
            doc["client_id"] = cfg.clientId;
            doc["use_tls"] = cfg.useTLS;
            doc["lwt_enabled"] = cfg.enableLWT;
            doc["lwt_topic"] = cfg.lwtTopic;
            doc["lwt_message"] = cfg.lwtMessage;
            doc["connected"] = mqtt->isConnected();
            
        } else if (contextId == "mqtt_detail") {
            const MQTTConfig& cfg = mqtt->getConfig();
            const auto& stats = mqtt->getStatistics();
            
            doc["broker_addr"] = cfg.broker + ":" + String(cfg.port);
            doc["state"] = mqtt->getStateString();
            doc["uptime"] = stats.uptime;
            doc["client_id"] = cfg.clientId;
            doc["publish_count"] = stats.publishCount;
            doc["receive_count"] = stats.receiveCount;
            doc["subscription_count"] = stats.subscriptionCount;
            doc["queue_size"] = mqtt->getQueuedMessageCount();
            doc["reconnect_count"] = stats.reconnectCount;
            doc["error_count"] = stats.publishErrors;
            
            // Add subscription list
            JsonArray subs = doc["subscriptions"].to<JsonArray>();
            for (const auto& topic : mqtt->getActiveSubscriptions()) {
                subs.add(topic);
            }
        }

        return webUIContextData(doc);
    }

    bool hasDataChanged(const String& contextId) override {
        if (!mqtt) return false;
        if (contextId == "mqtt_status") {
            // Only push status updates when the connection state string changes
            return statusState.hasChanged(mqtt->getStateString());
        }
        return true; // default behavior for other contexts
    }
    
    String handleWebUIRequest(const String& contextId, const String& /*endpoint*/, 
                              const String& method, const std::map<String, String>& params) override {
        if (!mqtt) {
            return "{\"success\":false,\"error\":\"Component not available\"}";
        }
        
        if (method == "GET") {
            return "{\"success\":true}";
        }
        
        if (method != "POST") {
            return "{\"success\":false,\"error\":\"Method not allowed\"}";
        }
        
        // Handle settings updates
        if (contextId == "mqtt_settings") {
            auto fieldIt = params.find("field");
            auto valueIt = params.find("value");
            
            MQTTConfig cfg = mqtt->getConfig();
            
            // Handle field updates
            if (fieldIt != params.end() && valueIt != params.end()) {
                const String& field = fieldIt->second;
                const String& value = valueIt->second;
                
                if (field == "enabled") {
                    bool newEnabled = (value == "true" || value == "1");
                    bool wasEnabled = cfg.enabled;
                    cfg.enabled = newEnabled;

                    // Disabling: leave the broker first. setConfig() keeps
                    // enabled=true for a live session (a reload from flash must
                    // not drop it), and the reconnection in loop() would then
                    // bring the device back on the broker. switchOff() also
                    // covers a link the broker dropped before loop() noticed.
                    if (wasEnabled && !newEnabled) {
                        mqtt->switchOff();
                    }

                    mqtt->setConfig(cfg);

                    // Persist the change
                    if (onConfigSaved) {
                        onConfigSaved(cfg);
                    }

                    if (!wasEnabled && newEnabled) {
                        // Enabling: connect
                        mqtt->connect();
                    }
                    return "{\"success\":true}";
                } else if (field == "broker") {
                    cfg.broker = value;
                } else if (field == "port") {
                    // Digits only, then the range: toInt() is atol(), so a
                    // range check alone lets "8883x" and "abc" through, and a
                    // value past 65535 wraps into a port nothing can open.
                    uint32_t port = 0;
                    if (!webUIParseUnsigned(value, port) || port < 1 || port > 65535) {
                        DLOG_W(LOG_MQTT, "[WebUI] invalid port '%s'", value.c_str());
                        return "{\"success\":false,\"error\":\"Invalid port\"}";
                    }
                    cfg.port = (uint16_t)port;
                } else if (field == "username") {
                    cfg.username = value;
                } else if (field == "password") {
                    if (!value.isEmpty()) {  // Only update if not empty
                        cfg.password = value;
                    }
                } else if (field == "client_id") {
                    cfg.clientId = value;
                } else if (field == "use_tls") {
                    const bool on = (value == "true" || value == "1");
                    // The CA comes with the firmware: without one, TLS would take
                    // the device off the broker until the field is turned back off.
                    if (on && !cfg.caCert) {
                        return "{\"success\":false,\"error\":\"TLS needs a CA certificate in the firmware\"}";
                    }
                    cfg.useTLS = on;
                } else if (field == "lwt_enabled") {
                    cfg.enableLWT = (value == "true" || value == "1");
                } else if (field == "lwt_topic") {
                    // A HomeAssistant component handed an availability topic by
                    // the application moves the will onto it: an edit here would
                    // be undone at the next connection. Otherwise HomeAssistant
                    // adopts the will's topic, so the edit stands.
                    if (mqtt->isLwtTopicOwned()) {
                        return "{\"success\":false,\"error\":\"The Last Will topic is set in the application's code (the HomeAssistant availability topic): it cannot be changed from this page\"}";
                    }
                    cfg.lwtTopic = value;
                } else if (field == "lwt_message") {
                    cfg.lwtMessage = value;
                } else {
                    // An unknown field leaves the copy below unmodified, so
                    // saying no is the only answer that matches what happens.
                    DLOG_W(LOG_MQTT, "[WebUI] Unknown field: %s", field.c_str());
                    return "{\"success\":false,\"error\":\"Unknown field\"}";
                }

                mqtt->setConfig(cfg);

                // Persist what the component applied: setConfig() may have filled
                // the client id or moved the default will topic.
                if (onConfigSaved) {
                    onConfigSaved(mqtt->getConfig());
                }
                
                return "{\"success\":true}";
            }
        }
        
        return "{\"success\":false,\"error\":\"Unknown request\"}";
    }

private:
    MQTTComponent* mqtt;  // Non-owning pointer
    std::function<void(const MQTTConfig&)> onConfigSaved;  // Callback for persistence
    LazyState<String> statusState;
};

} // namespace WebUI
} // namespace Components
} // namespace DomoticsCore

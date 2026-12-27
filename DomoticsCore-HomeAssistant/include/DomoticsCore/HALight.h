#pragma once

#include "HAEntity.h"
#include <DomoticsCore/Logger.h>

namespace DomoticsCore {
namespace Components {
namespace HomeAssistant {

/**
 * @brief Home Assistant Light entity
 * 
 * Controllable light with optional brightness support
 */
class HALight : public HAEntity {
public:
    HALight(const String& id, const String& name)
        : HAEntity(id, name, "light") {}

    bool supportsBrightness = true;
    bool optimistic = false;
    // The last state and brightness published by the application
    // (publishStateJson()) or commanded by Home Assistant (handleCommand()),
    // whichever came last. A published document lacking a key leaves its field.
    bool state = false;
    uint8_t brightness = 0;
    
    void buildDiscoveryPayload(JsonDocument& doc, const String& nodeId,
                              const String& discoveryPrefix,
                              const JsonObject& device,
                              const String& availabilityTopic) const override {
        // Call base implementation
        HAEntity::buildDiscoveryPayload(doc, nodeId, discoveryPrefix, device, availabilityTopic);
        
        // Add light-specific fields
        char buf[HA_TOPIC_BUF_SIZE];
        getCommandTopic(buf, sizeof(buf), nodeId.c_str(), discoveryPrefix.c_str());
        doc["cmd_t"] = buf;
        doc["stat_val_tpl"] = "{{ value_json.state }}";

        // brightness_scale defaults to 255; "brightness" belongs to the JSON schema.
        if (supportsBrightness) {
            getStateTopic(buf, sizeof(buf), nodeId.c_str(), discoveryPrefix.c_str());
            doc["bri_stat_t"] = buf;
            // brightness_command_topic is the same as command_topic
            doc["bri_cmd_t"] = doc["cmd_t"];
            doc["bri_val_tpl"] = "{{ value_json.brightness }}";
            doc["on_cmd_type"] = "brightness";
        }
        
        if (optimistic) {
            doc["opt"] = true;
        }
        // Four topics under one base: written from "~" (#531).
        useBaseTopic(doc, nodeId.c_str(), discoveryPrefix.c_str());
    }
    
    /**
     * @brief Handle command from Home Assistant
     * @param payload JSON command payload or simple ON/OFF
     * @return true if command was valid and processed, false for invalid/garbage payloads
     */
    bool handleCommand(const String& payload) override {
        // The default schema sends a brightness as a bare number on the command topic.
        if (isDigits(payload)) {
            if (payload.length() > 3 || payload.toInt() > 255) return false;
            brightness = (uint8_t)payload.toInt();
            state = brightness > 0;
            return true;
        }

        // Parse JSON command
        JsonDocument cmdDoc;
        DeserializationError error = deserializeJson(cmdDoc, payload);

        if (error || !cmdDoc.is<JsonObject>()) {
            // Try simple ON/OFF
            if (payload == "ON" || payload == "OFF") {
                state = (payload == "ON");
                brightness = state ? 255 : 0;
                return true;
            }
            // Invalid payload (not JSON, not ON/OFF)
            DLOG_W(LOG_HA, "Invalid light command payload: %s", payload.c_str());
            return false;
        }

        // Extract state and brightness from JSON; a brightness off the scale is refused
        JsonVariant bri = cmdDoc["brightness"];
        if (!bri.isNull() && (!bri.is<int>() || bri.as<int>() < 0 || bri.as<int>() > 255)) return false;
        String stateStr = cmdDoc["state"] | String("ON");
        brightness = bri.isNull() ? 255 : (uint8_t)bri.as<int>();
        state = (stateStr == "ON");
        return true;
    }

    using HAEntity::recordPublishedState;  // the other form stays the default
    // Read in place from the document publishStateJson() was given, never parsed
    // again. A key the document lacks, or a value off its scale, leaves the field.
    void recordPublishedState(const JsonDocument& doc) override {
        JsonVariantConst st = doc["state"];
        if (st.is<const char*>()) {
            const char* s = st.as<const char*>();
            if (strcmp(s, "ON") == 0) state = true;
            else if (strcmp(s, "OFF") == 0) state = false;
        }
        JsonVariantConst bri = doc["brightness"];
        if (bri.is<int>() && bri.as<int>() >= 0 && bri.as<int>() <= 255) {
            brightness = (uint8_t)bri.as<int>();
        }
    }

private:
    static bool isDigits(const String& s) {
        if (s.isEmpty()) return false;
        for (size_t i = 0; i < s.length(); i++) if (s[i] < '0' || s[i] > '9') return false;
        return true;
    }
};

} // namespace HomeAssistant
} // namespace Components
} // namespace DomoticsCore

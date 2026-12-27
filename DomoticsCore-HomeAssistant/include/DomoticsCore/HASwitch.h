#pragma once

#include "HAEntity.h"

namespace DomoticsCore {
namespace Components {
namespace HomeAssistant {

/**
 * @brief Home Assistant Switch entity
 * 
 * Controllable on/off device (relay, socket, etc.)
 */
class HASwitch : public HAEntity {
public:
    HASwitch(const String& id, const String& name,
             const String& icon = "")
        : HAEntity(id, name, "switch") {
        this->icon = icon;
    }

    String payloadOn = HAPayload::ON;
    String payloadOff = HAPayload::OFF;

    // publishState(id, bool) sends these, so true or false reads as declared.
    String boolStatePayload(bool on) const override { return on ? payloadOn : payloadOff; }
    bool optimistic = false;    // If true, HA assumes state changes immediately
    bool autoPublishState = true;  // If true, auto-publishes state back to HA after command
    // The last state published by the application (publishState()) or commanded
    // by Home Assistant (handleCommand()), whichever came last: true when that
    // payload was payloadOn.
    bool state = false;
    
    void buildDiscoveryPayload(JsonDocument& doc, const String& nodeId,
                              const String& discoveryPrefix,
                              const JsonObject& device,
                              const String& availabilityTopic) const override {
        // Call base implementation
        HAEntity::buildDiscoveryPayload(doc, nodeId, discoveryPrefix, device, availabilityTopic);
        
        // Add switch-specific fields
        char buf[HA_TOPIC_BUF_SIZE];
        getCommandTopic(buf, sizeof(buf), nodeId.c_str(), discoveryPrefix.c_str());
        doc["cmd_t"] = buf;
        // Home Assistant reads an absent state_on/state_off as the command payload.
        addUnlessDefault(doc, "pl_on", payloadOn, HAPayload::ON);
        addUnlessDefault(doc, "pl_off", payloadOff, HAPayload::OFF);
        
        if (optimistic) {
            doc["opt"] = true;
        }
        useBaseTopic(doc, nodeId.c_str(), discoveryPrefix.c_str());
    }
    
    /**
     * @brief Handle command from Home Assistant
     * @param payload Command payload (ON/OFF)
     * @return true (switch commands are always valid)
     */
    bool handleCommand(const String& payload) override {
        state = (payload == payloadOn);
        return true;
    }

    bool echoesCommandAsState() const override { return !optimistic && autoPublishState; }

    using HAEntity::recordPublishedState;  // the other form stays the default
    // A state the application publishes reads as a command's would.
    void recordPublishedState(const String& payload) override {
        state = (payload == payloadOn);
    }
};

} // namespace HomeAssistant
} // namespace Components
} // namespace DomoticsCore

#pragma once

#include "HAEntity.h"

namespace DomoticsCore {
namespace Components {
namespace HomeAssistant {

/**
 * @brief Home Assistant Binary Sensor entity
 * 
 * Read-only on/off states (motion, door, window, etc.)
 */
class HABinarySensor : public HAEntity {
public:
    HABinarySensor(const String& id, const String& name,
                   const String& deviceClass = "", const String& icon = "")
        : HAEntity(id, name, "binary_sensor") {
        this->deviceClass = deviceClass;
        this->icon = icon;
    }
    
    String payloadOn = HAPayload::ON;
    String payloadOff = HAPayload::OFF;

    // publishState(id, bool) sends these, so true or false reads as declared.
    String boolStatePayload(bool on) const override { return on ? payloadOn : payloadOff; }
    
    void buildDiscoveryPayload(JsonDocument& doc, const String& nodeId,
                              const String& discoveryPrefix,
                              const JsonObject& device,
                              const String& availabilityTopic) const override {
        // Call base implementation
        HAEntity::buildDiscoveryPayload(doc, nodeId, discoveryPrefix, device, availabilityTopic);
        
        // Add binary sensor-specific fields
        addUnlessDefault(doc, "pl_on", payloadOn, HAPayload::ON);
        addUnlessDefault(doc, "pl_off", payloadOff, HAPayload::OFF);
    }
};

} // namespace HomeAssistant
} // namespace Components
} // namespace DomoticsCore

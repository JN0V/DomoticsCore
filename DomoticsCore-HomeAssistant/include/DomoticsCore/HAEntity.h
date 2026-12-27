#pragma once

#include <DomoticsCore/Platform_HAL.h>  // String on the host
#include <DomoticsCore/ArduinoJsonString.h>
#include <ArduinoJson.h>
#include "HAEvents.h"

namespace DomoticsCore {
namespace Components {
namespace HomeAssistant {

/**
 * @brief Base class for Home Assistant entities
 * 
 * Provides common functionality for all entity types:
 * - Discovery topic generation
 * - State/command topic generation
 * - Device information
 * - Availability
 */
// Matches MQTTPublishEvent::topic, the field every topic crosses on its way to
// the broker. A larger buffer here would only move the cut one step later.
static constexpr size_t HA_TOPIC_BUF_SIZE = 128;

// The payloads Home Assistant assumes when a document omits the key. A document
// states a payload only where it differs; the Last Will must publish these.
namespace HAPayload {
    constexpr const char* AVAILABLE     = "online";
    constexpr const char* NOT_AVAILABLE = "offline";
    constexpr const char* ON            = "ON";
    constexpr const char* OFF           = "OFF";
    constexpr const char* PRESS         = "PRESS";
}

class HAEntity {
public:
    HAEntity(const String& id, const String& name, const String& component)
        : id(id), name(name), component(component) {}
    
    virtual ~HAEntity() = default;
    
    // Entity properties
    String id;                  // Unique entity ID (e.g., "temperature")
    String name;                // Display name (e.g., "Temperature")
    String component;           // HA component type (sensor, switch, etc.)
    String icon;                // mdi:icon-name
    String deviceClass;         // HA device class
    bool retained = true;       // Retain MQTT messages

    // Discovery fields emitted only when set (OBS-5). A shared state topic with
    // a value_template lets several entities read one JSON payload; an entity
    // that must stay readable while the device is down opts out of availability.
    String entityCategory;      // "diagnostic" or "config"
    String stateTopicOverride;  // replaces the generated state topic
    String valueTemplate;       // applied to the state topic's payload
    String jsonAttributesTopic; // a JSON payload that becomes the entity's attributes
    bool useAvailability = true;

    // Set by the component once attributes were published (or held) for this
    // entity: from then on the document names the generated attributes topic
    // too. An entity that never publishes attributes keeps a document without
    // the key, so its size is unchanged.
    bool attributesPublished = false;
    // Set by the component when that first publish found the document already
    // sent: the next loop() turn without a discovery pass sends it again, one
    // entity a turn, and any document built for the entity clears it.
    bool attributesAnnouncePending = false;

    // Topic generation (zero-heap: snprintf into caller-provided buffer).
    // Each returns the length the topic needed, so a caller can tell a fit from
    // a cut with one compare — a cut topic is never the topic that was meant.
    int getDiscoveryTopic(char* buf, size_t len, const char* nodeId, const char* discoveryPrefix = "homeassistant") const {
        return buildTopic(buf, len, discoveryPrefix, nodeId, "config");
    }

    // The override wins here too, so a state published through the component
    // lands where the discovery config told Home Assistant to read.
    int getStateTopic(char* buf, size_t len, const char* nodeId, const char* discoveryPrefix = "homeassistant") const {
        if (!stateTopicOverride.isEmpty()) return snprintf(buf, len, "%s", stateTopicOverride.c_str());
        return buildTopic(buf, len, discoveryPrefix, nodeId, "state");
    }

    int getCommandTopic(char* buf, size_t len, const char* nodeId, const char* discoveryPrefix = "homeassistant") const {
        return buildTopic(buf, len, discoveryPrefix, nodeId, "set");
    }

    int getAttributesTopic(char* buf, size_t len, const char* nodeId, const char* discoveryPrefix = "homeassistant") const {
        if (!jsonAttributesTopic.isEmpty()) return snprintf(buf, len, "%s", jsonAttributesTopic.c_str());
        return buildTopic(buf, len, discoveryPrefix, nodeId, "attributes");
    }

    /** @brief Home Assistant accepts two categories; anything else makes it reject the whole config. */
    bool entityCategoryIsValid() const {
        return entityCategory.isEmpty() || entityCategory == "diagnostic" || entityCategory == "config";
    }

    // Unique ID for HA (zero-heap)
    void getUniqueId(char* buf, size_t len, const char* nodeId) const {
        snprintf(buf, len, "%s_%s", nodeId, id.c_str());
    }
    
    // Discovery payload - to be implemented by derived classes.
    // Keys are Home Assistant's documented abbreviations (BUG-38): a config crosses
    // the EventBus in a 699-character field and PubSubClient's 768-byte buffer on
    // ESP8266, and the long spellings put an alarm control panel over both.
    virtual void buildDiscoveryPayload(JsonDocument& doc, const String& nodeId,
                                      const String& discoveryPrefix,
                                      const JsonObject& device,
                                      const String& availabilityTopic) const {
        char buf[HA_TOPIC_BUF_SIZE];
        doc["name"] = name;
        getUniqueId(buf, sizeof(buf), nodeId.c_str());
        doc["uniq_id"] = buf;
        getStateTopic(buf, sizeof(buf), nodeId.c_str(), discoveryPrefix.c_str());   // the override, when set
        doc["stat_t"] = buf;
        
        if (!icon.isEmpty()) {
            doc["ic"] = icon;
        }
        
        if (!deviceClass.isEmpty()) {
            doc["dev_cla"] = deviceClass;
        }
        
        // Add device info
        doc["dev"] = device;
        
        addAvailability(doc, availabilityTopic);

        addEntityCategory(doc);
        if (!valueTemplate.isEmpty()) doc["val_tpl"] = valueTemplate;
        addAttributesTopic(doc, nodeId.c_str(), discoveryPrefix.c_str());
        useBaseTopic(doc, nodeId.c_str(), discoveryPrefix.c_str());
    }

    /**
     * @brief Write the generated topics from Home Assistant's base topic "~"
     *        where that makes the document shorter.
     *
     * A document naming the entity's generated base topic
     * (`<prefix>/<component>/<node>/<id>`) twice or more carries it once, as
     * `"~"`, and writes those topics as `~/state`, `~/set`, `~/attributes`:
     * Home Assistant puts the base back in front of a topic value starting with
     * `~`. A document naming it once keeps the full topic, since `"~"` would
     * only add bytes. A topic set by hand (stateTopicOverride,
     * jsonAttributesTopic) and the availability topic are always written in
     * full. Each override calls it last, after its own topics; it can run again
     * on a document already written this way (after a key was removed, say)
     * and puts back the full topics when the base no longer pays.
     */
    void useBaseTopic(JsonDocument& doc, const char* nodeId, const char* discoveryPrefix) const {
        char base[HA_TOPIC_BUF_SIZE];
        const int baseLen = snprintf(base, sizeof(base), "%s/%s/%s/%s",
                                     discoveryPrefix, component.c_str(), nodeId, id.c_str());
        if (baseLen <= 0 || (size_t)baseLen >= sizeof(base)) return;  // a cut base is no base
        JsonObject root = doc.as<JsonObject>();
        if (root.isNull()) return;

        int uses = 0;
        for (JsonPair kv : root) {
            if (!isGeneratedTopicKey(kv.key().c_str())) continue;
            const char* value = kv.value().as<const char*>();
            if (!value) continue;
            if (strncmp(value, "~/", 2) == 0
                || (strncmp(value, base, baseLen) == 0 && value[baseLen] == '/')) uses++;
        }

        char full[HA_TOPIC_BUF_SIZE];
        bool stillUsed = false;  // a "~/" value that could not be written in full
        for (JsonPair kv : root) {
            if (!isGeneratedTopicKey(kv.key().c_str())) continue;
            const char* value = kv.value().as<const char*>();
            if (!value) continue;
            if (uses >= 2 && strncmp(value, base, baseLen) == 0 && value[baseLen] == '/') {
                kv.value().set(String("~") + (value + baseLen));
            } else if (uses < 2 && strncmp(value, "~/", 2) == 0) {
                const int n = snprintf(full, sizeof(full), "%s%s", base, value + 1);
                if (n > 0 && (size_t)n < sizeof(full)) kv.value().set(String(full));
                else stillUsed = true;
            }
        }
        // Always the last key, so a document reads the same whichever call wrote "~".
        doc.remove("~");
        if (uses >= 2 || stillUsed) doc["~"] = (const char*)base;
    }

    /**
     * @brief Handle command from Home Assistant (virtual dispatch)
     * @param payload Raw MQTT command payload
     * @return true if command was valid and processed, false to skip EventBus emission
     */
    virtual bool handleCommand(const String& payload) { return true; }

    // After a valid command: what the entity parsed, beyond the raw payload.
    virtual void describeCommand(HAEvents::HACommandEvent& /*ev*/) const {}

    // After a valid command: whether the component publishes the payload back as state.
    virtual bool echoesCommandAsState() const { return false; }

    // Before the application's publishState() / publishStateJson() publishes (or
    // holds) a state: an entity with a state field records it here, so the field
    // reads what was published as well as what was commanded. Empty by default.
    virtual void recordPublishedState(const String& /*payload*/) {}
    virtual void recordPublishedState(const JsonDocument& /*doc*/) {}

    // What publishState(id, bool) sends: the entity's own on/off payloads where
    // it declares them (HASwitch, HABinarySensor), else HAPayload::ON / OFF.
    virtual String boolStatePayload(bool on) const { return on ? HAPayload::ON : HAPayload::OFF; }

protected:
    // The payloads are Home Assistant's defaults (HAPayload), so only the topic is stated.
    void addAvailability(JsonDocument& doc, const String& availabilityTopic) const {
        if (useAvailability && !availabilityTopic.isEmpty()) doc["avty_t"] = availabilityTopic;
    }

    // Optional fields every entity takes, state topic or not.
    void addEntityCategory(JsonDocument& doc) const {
        if (!entityCategory.isEmpty() && entityCategoryIsValid()) doc["ent_cat"] = entityCategory;
    }
    // The topic set by hand, else the generated one once attributes were
    // published there: Home Assistant reads attributes only where told to.
    void addAttributesTopic(JsonDocument& doc, const char* nodeId, const char* discoveryPrefix) const {
        if (!jsonAttributesTopic.isEmpty()) {
            doc["json_attr_t"] = jsonAttributesTopic;
            return;
        }
        if (!attributesPublished) return;
        char buf[HA_TOPIC_BUF_SIZE];
        const int needed = getAttributesTopic(buf, sizeof(buf), nodeId, discoveryPrefix);
        // A cut topic is not where the attributes went: name none rather than a wrong one.
        if (needed > 0 && (size_t)needed < sizeof(buf)) doc["json_attr_t"] = buf;
    }

    // Writes the key only where the value differs from what an absent key means.
    static void addUnlessDefault(JsonDocument& doc, const char* key, const String& value, const char* dflt) {
        if (value != dflt) doc[key] = value;
    }

    // A topic key (`*_t`) whose value this entity generates under its base
    // topic: never the availability topic, nor a topic set by hand.
    bool isGeneratedTopicKey(const char* key) const {
        const size_t n = strlen(key);
        if (n < 2 || key[n - 2] != '_' || key[n - 1] != 't') return false;
        if (strcmp(key, "avty_t") == 0) return false;
        if (!stateTopicOverride.isEmpty()
            && (strcmp(key, "stat_t") == 0 || strcmp(key, "bri_stat_t") == 0)) return false;
        if (!jsonAttributesTopic.isEmpty() && strcmp(key, "json_attr_t") == 0) return false;
        return true;
    }

    int buildTopic(char* buf, size_t len, const char* discoveryPrefix, const char* nodeId, const char* suffix) const {
        return snprintf(buf, len, "%s/%s/%s/%s/%s", discoveryPrefix, component.c_str(), nodeId, id.c_str(), suffix);
    }
};

} // namespace HomeAssistant
} // namespace Components
} // namespace DomoticsCore

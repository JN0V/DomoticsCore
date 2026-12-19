<!-- workline
sources: [DomoticsCore-Core/include/DomoticsCore/Core.h, DomoticsCore-Core/include/DomoticsCore/IComponent.h, DomoticsCore-System/include/DomoticsCore/System.h]
checked: 500862d
judged-in-parts: 894d731
-->

Part of [Creating Custom Components](custom-components.md).

## Event Bus Communication

The Event Bus allows components to communicate without direct coupling.

### Publishing Events

```cpp
struct SensorData {
    float temperature;
    int humidity;
    uint32_t timestamp;
};

void loop() override {
    // Read sensor
    SensorData data;
    data.temperature = readTemperature();
    data.humidity = readHumidity();
    data.timestamp = millis();
    
    // Publish to other components
    emit("sensor/data", data, false);  // Non-sticky

    // Or publish sticky (last value cached for late subscribers)
    emit("sensor/temperature", data.temperature, true);
}
```

### Subscribing to Events

```cpp
ComponentStatus begin() override {
    // Subscribe to sensor data
    on<SensorData>("sensor/data", [](const SensorData& data) {
        DLOG_I("MyComponent", "Temp: %.1f°C, Humidity: %d%%", 
               data.temperature, data.humidity);
    });
    
    // Subscribe to temperature only
    on<float>("sensor/temperature", [](const float& temp) {
        DLOG_D("MyComponent", "Temperature updated: %.1f°C", temp);
    }, true);  // Replay last value immediately
    
    return ComponentStatus::Success;
}
```

### System Events

DomoticsCore components emit standard events that you can subscribe to:

**WiFi Component:**
- `wifi/sta/connected` (bool) - Station connected/disconnected
- `wifi/ap/enabled` (bool) - Access Point enabled/disabled

**MQTT Component:**
- `mqtt/connected` (bool) - MQTT broker connected
- `mqtt/disconnected` (bool) - MQTT broker disconnected

**NTP Component:**
- `ntp/synced` (bool) - Time synchronized successfully
- `ntp/sync_failed` (bool) - Time synchronization failed

**HomeAssistant Component:**
- `ha/discovery_published` (int) - Discovery published (entity count)
- `ha/entity_added` (String) - Entity added (entity ID)

### Subscribing to System Events

```cpp
void setup() {
    System system(config);
    system.begin();
    
    // React to MQTT connection
    system.getCore().getEventBus().subscribe("mqtt/connected", 
        [](const void*) {
            DLOG_I(LOG_APP, "MQTT is now available!");
            // Start publishing data, enable features, etc.
        }
    );
    
    // Monitor NTP sync
    system.getCore().getEventBus().subscribe("ntp/synced", 
        [](const void*) {
            DLOG_I(LOG_APP, "Time synchronized!");
        }
    );
    
    // Monitor Home Assistant entity additions
    system.getCore().getEventBus().subscribe("ha/entity_added", 
        [](const void* payload) {
            String id = payload ? *static_cast<const String*>(payload) : "";
            DLOG_I(LOG_APP, "New HA entity: %s", id.c_str());
        }
    );
}
```

### System.h Orchestration

The `System` class uses the Event Bus for intelligent orchestration of components:

```cpp
// WiFi → MQTT: Trigger connection when network available
core.getEventBus().subscribe("wifi/sta/connected", [mqttComp](const void* payload) {
    bool connected = payload ? *static_cast<const bool*>(payload) : false;
    if (connected) {
        mqttComp->connect();
    }
});

// HomeAssistant: log when discovery has been published
core.getEventBus().subscribe("ha/discovery_published", [](const void* payload) {
    int count = payload ? *static_cast<const int*>(payload) : 0;
    DLOG_I(LOG_SYSTEM, "Home Assistant discovery published (%d entities)", count);
});
```

This ensures proper timing: WiFi must be up before MQTT connects.

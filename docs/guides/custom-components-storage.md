<!-- workline
sources: [DomoticsCore-Core/include/DomoticsCore/Core.h, DomoticsCore-Core/include/DomoticsCore/IComponent.h, DomoticsCore-Storage/include/DomoticsCore/Storage.h]
checked: 500862d
judged-in-parts: 894d731
-->

Part of [Creating Custom Components](custom-components.md).

## Storage Patterns

### Storing Simple Types

```cpp
void loop() override {
    auto* storage = getCore()->getComponent<StorageComponent>("Storage");
    if (!storage) return;
    
    // Store different types
    storage->putInt("counter", 42);
    storage->putString("device_name", "MyDevice");
    storage->putFloat("temperature", 23.5);
    storage->putBool("enabled", true);
    
    // Retrieve with defaults
    int counter = storage->getInt("counter", 0);
    String name = storage->getString("device_name", "Unknown");
    float temp = storage->getFloat("temperature", 0.0);
    bool enabled = storage->getBool("enabled", false);
}
```

### Storing uint64_t (Native Support)

```cpp
ComponentStatus begin() override {
    auto* storage = getCore()->getComponent<StorageComponent>("Storage");
    if (!storage) return ComponentStatus::DependencyError;
    
    // Load uint64_t value
    uint64_t pulseCount = storage->getULong64("pulse_count", 0);
    DLOG_I("MyComponent", "Loaded pulse count: %llu", pulseCount);
    
    return ComponentStatus::Success;
}

void savePulseCount(uint64_t count) {
    auto* storage = getCore()->getComponent<StorageComponent>("Storage");
    if (storage) {
        storage->putULong64("pulse_count", count);
        DLOG_D("MyComponent", "Saved pulse count: %llu", count);
    }
}
```

### Storing Binary Data (Structs)

```cpp
struct DeviceConfig {
    int sensorPin;
    float calibration;
    bool enabled;
};

void saveConfig(const DeviceConfig& cfg) {
    auto* storage = getCore()->getComponent<StorageComponent>("Storage");
    if (storage) {
        storage->putBlob("device_config", (const uint8_t*)&cfg, sizeof(DeviceConfig));
        DLOG_I("MyComponent", "Config saved");
    }
}

bool loadConfig(DeviceConfig& cfg) {
    auto* storage = getCore()->getComponent<StorageComponent>("Storage");
    if (!storage) return false;
    
    uint8_t buffer[sizeof(DeviceConfig)];
    size_t read = storage->getBlob("device_config", buffer, sizeof(buffer));
    
    if (read == sizeof(DeviceConfig)) {
        memcpy(&cfg, buffer, sizeof(DeviceConfig));
        DLOG_I("MyComponent", "Config loaded");
        return true;
    }
    
    return false;
}
```

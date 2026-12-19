<!-- workline
sources: [DomoticsCore-Core/include/DomoticsCore/IComponent.h, DomoticsCore-Core/include/DomoticsCore/Timer.h, DomoticsCore-Storage/include/DomoticsCore/Storage.h]
checked: 500862d
judged-in-parts: 894d731
-->

Part of [Creating Custom Components](custom-components.md).

## Complete Example: Water Meter Component

Here's a real-world example combining all the patterns:

```cpp
#include <DomoticsCore/IComponent.h>
#include <DomoticsCore/Timer.h>

namespace {
    // ISR globals (ESP32 requirement)
    volatile uint64_t g_pulseCount = 0;
    volatile bool g_newPulse = false;
}

void IRAM_ATTR pulseISR() {
    g_pulseCount++;
    g_newPulse = true;
}

class WaterMeterComponent : public DomoticsCore::Components::IComponent {
private:
    const int PULSE_PIN = 4;
    const float LITERS_PER_PULSE = 1.0;
    
    Utils::NonBlockingDelay saveTimer{60000};     // Save every minute
    Utils::NonBlockingDelay publishTimer{10000};   // Publish every 10 seconds
    
    uint64_t lastSavedCount_ = 0;
    
public:
    ComponentStatus begin() override {
        // Load saved count from storage
        auto* storage = getCore()->getComponent<StorageComponent>("Storage");
        if (storage) {
            g_pulseCount = storage->getULong64("pulse_count", 0);
            lastSavedCount_ = g_pulseCount;
            DLOG_I("WaterMeter", "Loaded count: %llu pulses", g_pulseCount);
        }
        
        // Setup hardware
        pinMode(PULSE_PIN, INPUT_PULLUP);
        attachInterrupt(digitalPinToInterrupt(PULSE_PIN), pulseISR, FALLING);
        
        DLOG_I("WaterMeter", "Initialized on pin %d", PULSE_PIN);
        return ComponentStatus::Success;
    }
    
    void loop() override {
        // Handle new pulses
        if (g_newPulse) {
            g_newPulse = false;
            float liters = g_pulseCount * LITERS_PER_PULSE;
            DLOG_D("WaterMeter", "Pulse! Total: %.1f L", liters);
        }
        
        // Auto-save periodically
        if (saveTimer.isReady() && g_pulseCount != lastSavedCount_) {
            saveCount();
        }
        
        // Publish to MQTT
        if (publishTimer.isReady()) {
            publishUsage();
        }
    }
    
    void saveCount() {
        auto* storage = getCore()->getComponent<StorageComponent>("Storage");
        if (storage) {
            storage->putULong64("pulse_count", g_pulseCount);
            lastSavedCount_ = g_pulseCount;
            DLOG_I("WaterMeter", "Saved count: %llu", g_pulseCount);
        }
    }
    
    void publishUsage() {
        float liters = g_pulseCount * LITERS_PER_PULSE;
        
        struct UsageData {
            uint64_t pulses;
            float liters;
        };
        
        UsageData data = {g_pulseCount, liters};
        emit("watermeter/usage", data, true);  // Sticky for late subscribers
    }
    
    ComponentStatus shutdown() override {
        detachInterrupt(digitalPinToInterrupt(PULSE_PIN));
        saveCount();  // Save before shutdown
        return ComponentStatus::Success;
    }
    
    std::vector<Dependency> getDependencies() const override {
        return {{"Storage", false}};  // Optional dependency
    }
};
```

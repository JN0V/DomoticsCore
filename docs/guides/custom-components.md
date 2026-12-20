<!-- workline
sources: [DomoticsCore-Core/include/DomoticsCore/ComponentConfig.h, DomoticsCore-Core/include/DomoticsCore/Core.h, DomoticsCore-Core/include/DomoticsCore/CoreLog_HAL.h, DomoticsCore-Core/include/DomoticsCore/IComponent.h, DomoticsCore-Core/include/DomoticsCore/Platform_Stub.h, DomoticsCore-Core/include/DomoticsCore/Timer.h, DomoticsCore-System/include/DomoticsCore/System.h, DomoticsCore-System/include/DomoticsCore/SystemConfig.h, DomoticsCore-Storage/include/DomoticsCore/Storage.h]
checked: 500862d
verified: agent:documentalist
judged-in-parts: 3a4db78
-->

# Creating Custom Components

This guide shows how to create custom components for DomoticsCore, including best practices for ESP32 hardware interaction, dependency management, and storage patterns.

## Table of Contents
- [Basic Component Structure](#basic-component-structure)
- [Accessing Other Components](#accessing-other-components)
- [Understanding Dependencies](custom-components-dependencies.md#understanding-dependencies)
- [ISR Best Practices (ESP32 Specific)](custom-components-isr.md#isr-best-practices-esp32-specific)
- [Storage Patterns](custom-components-storage.md#storage-patterns)
- [Event Bus Communication](custom-components-events.md#event-bus-communication)
- [Non-Blocking Timers](custom-components-timers.md#non-blocking-timers)

---

## Basic Component Structure

Every custom component must inherit from `IComponent` and implement the required methods:

```cpp
#include <DomoticsCore/IComponent.h>

class MyComponent : public DomoticsCore::Components::IComponent {
public:
    MyComponent() {
        metadata.name = "MyComponent";
        metadata.version = "1.0.0";
    }

    ComponentStatus begin() override {
        // Initialize your hardware/state here
        pinMode(LED_PIN, OUTPUT);

        DLOG_I("MyComponent", "Initialized successfully");
        return ComponentStatus::Success;
    }

    void loop() override {
        // Your periodic logic here
        // This is called continuously in the main loop
    }

    ComponentStatus shutdown() override {
        // Cleanup resources here
        digitalWrite(LED_PIN, LOW);

        DLOG_I("MyComponent", "Shutdown complete");
        return ComponentStatus::Success;
    }
};
```

**Usage in main.cpp:**
```cpp
#include <DomoticsCore/System.h>
#include "MyComponent.h"

using namespace DomoticsCore;

System* domotics = nullptr;
MyComponent* myComp = nullptr;

void setup() {
    SystemConfig config = SystemConfig::fullStack();
    config.deviceName = "MyDevice";
    
    domotics = new System(config);
    
    // Add custom component
    myComp = new MyComponent();
    domotics->getCore().addComponent(std::unique_ptr<MyComponent>(myComp));
    
    domotics->begin();
}

void loop() {
    domotics->loop();
}
```

---

## Accessing Other Components

Components can access other registered components through the automatically injected `Core` reference:

```cpp
class MyComponent : public IComponent {
private:
    // Component dependencies cached after initialization
    StorageComponent* storage_ = nullptr;
    NTPComponent* ntp_ = nullptr;
    
public:
    ComponentStatus begin() override {
        // Access Core automatically injected by framework
        Core* core = getCore();
        
        if (!core) {
            DLOG_E("MyComponent", "Core not available!");
            return ComponentStatus::DependencyError;
        }
        
        // Get other components
        storage_ = core->getComponent<StorageComponent>("Storage");
        ntp_ = core->getComponent<NTPComponent>("NTP");
        
        if (!storage_) {
            DLOG_W("MyComponent", "Storage component not available");
        }
        
        if (storage_) {
            // Use storage component
            int value = storage_->getInt("my_counter", 0);
            DLOG_I("MyComponent", "Loaded counter: %d", value);
        }
        
        return ComponentStatus::Success;
    }
    
    void loop() override {
        if (storage_) {
            // Use cached component reference
            storage_->putInt("my_counter", millis() / 1000);
        }
    }
    
    // Declare dependencies for automatic initialization ordering
    std::vector<Dependency> getDependencies() const override {
        return {{"Storage", false}, {"NTP", false}};  // Optional dependencies
    }
};
```

**Key Points:**
- Use `getCore()` to access the automatically injected Core instance
- Cache component pointers in `begin()` for efficiency
- Check for `nullptr` - components may not be registered
- Use `getDependencies()` carefully (see next section)

---

Declaring required and optional dependencies, and the initialization timeline, are in [Understanding Dependencies](custom-components-dependencies.md).

---

Attaching interrupts on ESP32 is in [ISR Best Practices (ESP32 Specific)](custom-components-isr.md).

---

Storing simple types, uint64_t values and structs is in [Storage Patterns](custom-components-storage.md).

---

The `setConfig()` pattern for loading configuration from Storage is in [Component Configuration and Persistence](custom-components-config.md).

---

Publishing, subscribing and system events are in [Event Bus Communication](custom-components-events.md).

---

Periodic tasks with `NonBlockingDelay` are in [Non-Blocking Timers](custom-components-timers.md).

---

A real-world example combining all the patterns is in [Complete Example: Water Meter Component](custom-components-water-meter.md).

---

## Summary

**Component Lifecycle:**
1. Constructor - Set metadata
2. `begin()` - Initialize hardware, load storage, get dependencies
3. `loop()` - Process events, handle timers, update state
4. `shutdown()` - Cleanup, save state

**Best Practices:**
- ✅ Use `getCore()` to access other components (automatically injected)
- ✅ ISRs must be global functions (ESP32 limitation)
- ✅ Use `NonBlockingDelay` instead of `delay()`
- ✅ Cache component references in `begin()`
- ✅ Check for `nullptr` when accessing components
- ✅ Use Event Bus for decoupled communication
- ✅ Declare dependencies with `getDependencies()`
- ✅ Use native uint64_t storage methods when available
- ❌ Don't use `delay()` in `loop()`
- ❌ Don't make ISRs class static members

**For More Examples:**
- See `examples/` directory for complete working projects
- Check component headers in `DomoticsCore-*/include/` for API reference
- WaterMeter project demonstrates all patterns in production use

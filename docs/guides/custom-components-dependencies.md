<!-- workline
sources: [DomoticsCore-Core/include/DomoticsCore/Core.h, DomoticsCore-Core/include/DomoticsCore/IComponent.h, DomoticsCore-System/include/DomoticsCore/System.h, DomoticsCore-Storage/include/DomoticsCore/Storage.h]
checked: 500862d
judged-in-parts: fc048b7
-->

Part of [Creating Custom Components](custom-components.md).

## Understanding Dependencies

### Optional vs Required Dependencies

`getDependencies()` supports both required and optional dependencies:

```cpp
class MyComponent : public IComponent {
private:
    StorageComponent* storage_ = nullptr;
    MQTTComponent* mqtt_ = nullptr;
    
public:
    // Declare dependencies with optional flag
    std::vector<Dependency> getDependencies() const override {
        return {
            {"Storage", false},  // Optional - won't fail if missing
            {"MQTT", false},     // Optional
            {"MyCustomComp", true}  // Required - init fails if missing
        };
    }
    
    ComponentStatus begin() override {
        // Internal initialization only
        pinMode(PIN, INPUT);
        return ComponentStatus::Success;
    }
    
    void afterAllComponentsReady() override {
        // Get components - framework already logged if optional missing
        storage_ = getCore()->getComponent<StorageComponent>("Storage");
        mqtt_ = getCore()->getComponent<MQTTComponent>("MQTT");
        
        // Load from storage if available
        if (storage_) {
            uint64_t count = storage_->getULong64("pulse_count", 0);
            DLOG_I("MyComponent", "Loaded count: %llu", count);
        }
    }
    
    void loop() override {
        // Always check before using optional components
        if (storage_) {
            storage_->putULong64("pulse_count", currentCount);
        }
        
        if (mqtt_ && mqtt_->isConnected()) {
            mqtt_->publish("sensor/data", payload);
        }
    }
};
```

### Simple Dependencies (All Required)

For simple cases where all dependencies are required, use implicit conversion:

```cpp
class ComponentB : public IComponent {
    std::vector<Dependency> getDependencies() const override {
        return {"ComponentA"};  // Implicit required=true
    }
    
    void afterAllComponentsReady() override {
        auto* compA = getCore()->getComponent<ComponentA>("ComponentA");
        // compA is guaranteed to exist (framework fails if missing)
    }
};
```

### When to Use `getDependencies()`

**✅ Use for:**
- Custom → custom component dependencies (required or optional)
- Built-in components (Storage, MQTT, etc.) as optional dependencies
- Explicit declaration of what your component needs

**💡 Tips:**
- Use `required=false` for built-in components (they might not be configured)
- Use `required=true` for critical custom dependencies
- Framework logs INFO when optional dep missing, ERROR for required
- Access components in `afterAllComponentsReady()`: a required dependency is present there; an optional one that is not registered is skipped by the registry, so `getComponent()` returns `nullptr` for it: check before use

### Component Initialization Timeline

```
1. setup() {
   2. Create System
   3. Register custom components
   4. begin() {
      5. Register built-in components
      6. Resolve dependencies (optional deps OK if missing)
      7. initializeAll() in dependency order
         → begin() called on each component
         → afterAllComponentsReady() called on each component
      }
   }
}
```

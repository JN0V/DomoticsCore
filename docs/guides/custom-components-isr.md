<!-- workline
sources: [DomoticsCore-Core/include/DomoticsCore/IComponent.h, DomoticsCore-Core/include/DomoticsCore/CoreLog_HAL.h]
checked: 500862d
judged: 27880c0
-->

Part of [Creating Custom Components](custom-components.md).

## ISR Best Practices (ESP32 Specific)

ESP32 has a specific limitation: **C++ class static members cannot be placed in IRAM**, which is required for interrupt service routines (ISRs).

### ❌ DON'T: Static ISR in class (causes linker errors)
```cpp
class MyComponent : public IComponent {
private:
    static volatile uint64_t count_;
    
    static void IRAM_ATTR myISR() {
        count_++;  // Error: "dangerous relocation: l32r"
    }
};
```

### ✅ DO: Global ISR outside class
```cpp
namespace {
    // Use anonymous namespace for file-local globals
    volatile uint64_t g_pulseCount = 0;
    volatile bool g_newPulse = false;
}

// ISR must be a global function to be placed in IRAM
void IRAM_ATTR pulseISR() {
    g_pulseCount++;
    g_newPulse = true;
}

class MyComponent : public IComponent {
private:
    const int PULSE_PIN = 4;
    
public:
    ComponentStatus begin() override {
        pinMode(PULSE_PIN, INPUT_PULLUP);
        attachInterrupt(digitalPinToInterrupt(PULSE_PIN), pulseISR, FALLING);
        
        DLOG_I("MyComponent", "ISR attached to pin %d", PULSE_PIN);
        return ComponentStatus::Success;
    }
    
    void loop() override {
        if (g_newPulse) {
            DLOG_D("MyComponent", "Pulse detected! Count: %llu", g_pulseCount);
            g_newPulse = false;
            
            // Process the pulse event
            handlePulse();
        }
    }
    
    void handlePulse() {
        // Your pulse handling logic
        // Maybe emit an event or update storage
    }
    
    ComponentStatus shutdown() override {
        detachInterrupt(digitalPinToInterrupt(PULSE_PIN));
        return ComponentStatus::Success;
    }
};
```

**Why?** ESP32 toolchain limitation with C++ member functions in IRAM.  
**Solution:** ISR must be a global function, use anonymous namespace for variables.

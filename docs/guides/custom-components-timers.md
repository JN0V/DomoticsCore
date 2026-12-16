<!-- workline
sources: [DomoticsCore-Core/include/DomoticsCore/IComponent.h, DomoticsCore-Core/include/DomoticsCore/Timer.h, DomoticsCore-Storage/include/DomoticsCore/Storage.h]
checked: 500862d
-->

Part of [Creating Custom Components](custom-components.md).

## Non-Blocking Timers

Use `NonBlockingDelay` for periodic tasks without blocking the main loop:

```cpp
#include <DomoticsCore/Timer.h>

class MyComponent : public IComponent {
private:
    Utils::NonBlockingDelay statusTimer{5000};    // 5 seconds
    Utils::NonBlockingDelay saveTimer{60000};     // 1 minute
    Utils::NonBlockingDelay publishTimer{10000};  // 10 seconds
    
public:
    void loop() override {
        // Check status every 5 seconds
        if (statusTimer.isReady()) {
            printStatus();
            // Timer auto-resets after isReady() returns true
        }
        
        // Save to storage every minute
        if (saveTimer.isReady()) {
            saveToStorage();
        }
        
        // Publish to MQTT every 10 seconds
        if (publishTimer.isReady()) {
            publishData();
        }
    }
    
    void printStatus() {
        DLOG_I("MyComponent", "Uptime: %lu seconds", millis() / 1000);
    }
    
    void saveToStorage() {
        auto* storage = getCore()->getComponent<StorageComponent>("Storage");
        if (storage) {
            storage->putInt("last_save", millis());
        }
    }
    
    void publishData() {
        // Your publish logic
    }
};
```

**Key Points:**
- No `delay()` calls - keeps the main loop responsive
- Timers automatically reset after `isReady()` returns true
- Multiple timers can run independently
- Very low overhead (just one `millis()` check per timer)

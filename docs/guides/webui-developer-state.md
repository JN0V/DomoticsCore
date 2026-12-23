<!-- workline
sources: [DomoticsCore-WebUI/include/DomoticsCore/IWebUIProvider.h, DomoticsCore-WebUI/include/DomoticsCore/WebUI.h]
checked: b17f0a1
-->
Part of the [WebUI Developer Guide](webui-developer.md).

## State Tracking with LazyState

### Why State Tracking?

WebSocket updates are sent periodically (every 1-5 seconds). Without state tracking, you send the same data repeatedly even when nothing changed, wasting bandwidth and CPU.

### The LazyState Solution

`LazyState<T>` provides automatic change detection with zero boilerplate:

```cpp
template<typename T>
struct LazyState {
    bool hasChanged(const T& current);     // Check if value changed
    const T& getValue() const;             // Get stored value
    bool isInitialized() const;            // Check initialization
    void reset();                          // Reset state
};
```

### Pattern 1: Simple State

```cpp
class MyWebUI : public IWebUIProvider {
private:
    LazyState<bool> enabledState;
    LazyState<int> valueState;
    LazyState<String> statusState;
    
public:
    bool hasDataChanged(const String& contextId) override {
        if (!component) return false;
        
        if (contextId == "status") {
            return enabledState.hasChanged(component->isEnabled());
        }
        else if (contextId == "dashboard") {
            // Multiple states - return true if ANY changed
            bool changed = false;
            changed |= valueState.hasChanged(component->getValue());
            changed |= statusState.hasChanged(component->getStatus());
            return changed;
        }
        
        return false;  // Unknown context, don't send
    }
};
```

### Pattern 2: Composite State

For tracking multiple related values together:

```cpp
class WifiWebUI : public IWebUIProvider {
private:
    struct ConnectionState {
        bool connected;
        String ssid;
        String ip;
        
        bool operator==(const ConnectionState& other) const {
            return connected == other.connected && 
                   ssid == other.ssid && 
                   ip == other.ip;
        }
        bool operator!=(const ConnectionState& other) const {
            return !(*this == other);
        }
    };
    
    LazyState<ConnectionState> connState;
    
public:
    bool hasDataChanged(const String& contextId) override {
        if (contextId == "wifi_info") {
            ConnectionState current = {
                wifi->isConnected(),
                wifi->getSSID(),
                wifi->getLocalIP()
            };
            return connState.hasChanged(current);
        }
        return false;
    }
};
```

**Key Points:**
- ✅ First call returns `false` (no false positives)
- ✅ Works regardless of initialization order
- ✅ No manual `initialized` flag needed
- ✅ Type-safe with compile-time checking

---

## WebSocket Updates

### Update Flow

1. **WebUIComponent** calls `hasDataChanged()` on schedule (per context interval)
2. If `true`, calls `getWebUIData()` to get fresh JSON
3. Broadcasts JSON to all connected WebSocket clients
4. Browser JavaScript updates the UI dynamically

### Update Intervals

```cpp
// Fast updates (1 second) - for time, sensors
context.withRealTime(1000);

// Medium updates (5 seconds) - for status, connection info
context.withRealTime(5000);

// Slow updates (30 seconds) - for statistics, configuration
context.withRealTime(30000);
```

### Optimization Tips

1. **Use LazyState** - Only send when data actually changes
2. **Choose appropriate intervals** - Don't update static data every second
3. **Minimize JSON size** - Only send necessary fields
4. **Batch related data** - Combine related values in one context

---

## Best Practices

### ✅ **DO:**

- **Use LazyState for all state tracking** - Prevents false positives and saves bandwidth
- **Define equality operators** - For composite state structs
- **Choose appropriate update intervals** - Match data volatility
- **Return minimal JSON** - Only include changed/relevant fields
- **Use non-owning pointers** - WebUI providers don't own components
- **Register after core.begin()** - Ensures component is initialized (if using constructor init)
- **Handle null components** - Always check `if (!component) return ...`

### ❌ **DON'T:**

- **Don't initialize state in constructor** - Use LazyState (unless provider created after init)
- **Don't track initialized flags manually** - LazyState handles it
- **Don't send updates too frequently** - Wastes bandwidth and CPU
- **Don't use pointers as state types** - Use values for LazyState
- **Don't call getValue() before isInitialized()** - In validation code
- **Don't return huge JSON documents** - Keep WebSocket messages small

---

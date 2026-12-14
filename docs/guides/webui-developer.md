<!-- workline
sources: [DomoticsCore-WebUI/include/DomoticsCore/IWebUIProvider.h, DomoticsCore-WebUI/include/DomoticsCore/WebUI.h]
checked: b17f0a1
verified: agent:documentalist
-->
# WebUI Developer Guide

## Table of Contents

1. [Overview](#overview)
2. [Architecture](#architecture)
3. [Creating a WebUI Provider](webui-developer-provider.md#creating-a-webui-provider)
4. [State Tracking with LazyState](webui-developer-state.md#state-tracking-with-lazystate)
5. [UI Contexts](webui-developer-contexts.md#ui-contexts)
6. [WebSocket Updates](webui-developer-state.md#websocket-updates)
7. [Best Practices](webui-developer-state.md#best-practices)
8. [Complete Examples](webui-developer-examples.md#complete-examples)

---

## Overview

The DomoticsCore WebUI system provides a modular, component-based web interface for ESP32 applications. Each component can expose its functionality through a **WebUI Provider** that defines how the component appears in different parts of the UI.

### Key Features

- **Multi-context support**: Components can display in Dashboard, Settings, Status badges, etc.
- **Real-time updates**: WebSocket-based live data streaming
- **Optimized bandwidth**: State tracking prevents unnecessary updates
- **Type-safe**: Template-based LazyState helper for change detection
- **Modular**: Each component provides its own UI independently

---

## Architecture

### Component Hierarchy

```
WebUIComponent (Core)
    ├── IWebUIProvider (Interface)
    │   ├── WifiWebUI
    │   ├── NTPWebUI
    │   ├── MQTTWebUI
    │   └── [Your Custom WebUI]
    │
    └── WebUI Server (AsyncWebServer)
        ├── HTTP Routes
        ├── WebSocket Handler
        └── Update Scheduler
```

### Data Flow

```
Component State Change
    ↓
hasDataChanged() called (LazyState check)
    ↓
if changed → getWebUIData() called
    ↓
JSON serialization
    ↓
WebSocket broadcast to clients
    ↓
Browser updates UI
```

---

- [Creating a WebUI Provider](webui-developer-provider.md)
- [State Tracking with LazyState](webui-developer-state.md), with [WebSocket Updates](webui-developer-state.md#websocket-updates) and [Best Practices](webui-developer-state.md#best-practices)
- [UI Contexts](webui-developer-contexts.md)
- [Complete Examples](webui-developer-examples.md)

## API Reference

### IWebUIProvider Interface

```cpp
class IWebUIProvider {
public:
    // Required methods
    virtual std::vector<WebUIContext> getWebUIContexts() = 0;
    virtual String getWebUIData(const String& contextId) = 0;
    virtual String handleWebUIRequest(const String& contextId, const String& endpoint,
                                     const String& method, 
                                     const std::map<String, String>& params) = 0;
    virtual String getWebUIName() const = 0;
    virtual String getWebUIVersion() const = 0;
    
    // Optional optimization
    virtual bool hasDataChanged(const String& contextId) { return true; }
    
    // Helper methods
    virtual WebUIContext getWebUIContext(const String& contextId);
    virtual bool isWebUIEnabled() { return true; }
};
```

### LazyState<T> API

```cpp
template<typename T>
struct LazyState {
    // Main method - check if value changed, update internal state
    bool hasChanged(const T& current);
    
    // Get current stored value (undefined if not initialized)
    const T& getValue() const;
    
    // Check if state has been initialized
    bool isInitialized() const;
    
    // Initialize/get value with lazy loading
    T& get(std::function<T()> initializer);
    
    // Reset to uninitialized state
    void reset();
};
```

---

## Troubleshooting

### Issue: WebSocket updates not appearing

**Solution:**
1. Check `hasDataChanged()` returns `true` when data changes
2. Verify `getWebUIData()` returns valid JSON
3. Check WebSocket connection in browser console
4. Verify update interval is appropriate

### Issue: False-positive updates (always sends data)

**Solution:**
1. Implement `hasDataChanged()` with LazyState
2. Don't return `true` for unknown contexts
3. Ensure equality operators are correctly implemented for composite states

### Issue: State mismatch errors

**Solution:**
1. Use LazyState instead of manual initialization
2. Don't initialize state in constructor if provider created before component init
3. Check that state types match component return types

### Issue: Settings changes not persisting

**Solution:**
1. Implement `handleWebUIRequest()` properly
2. Save settings to Preferences/EEPROM in the handler
3. Return proper success/failure JSON response

---

## Related Documentation

- **IWebUIProvider.h**: Base interface definition
- **WifiWebUI.h**: Complete reference implementation
- **NTPWebUI.h**: Time-based data example
- **WebUIComponent**: Core WebUI server implementation

---

**Version:** DomoticsCore v2.0+  
**Last Updated:** 2025-10-05

<!-- workline
sources: [library.json, DomoticsCore-Core/library.json, DomoticsCore-HomeAssistant/library.json, DomoticsCore-LED/library.json, DomoticsCore-MQTT/library.json, DomoticsCore-NTP/library.json, DomoticsCore-OTA/library.json, DomoticsCore-RemoteConsole/library.json, DomoticsCore-Storage/library.json, DomoticsCore-System/library.json, DomoticsCore-SystemInfo/library.json, DomoticsCore-WebUI/library.json, DomoticsCore-Wifi/library.json, DomoticsCore-System/include/DomoticsCore/System.h, DomoticsCore-System/include/DomoticsCore/SystemConfig.h, DomoticsCore-Core/include/DomoticsCore/ComponentRegistry.h, DomoticsCore-MQTT/include/DomoticsCore/MQTT.h, DomoticsCore-MQTT/include/DomoticsCore/MQTT_impl.h, tools/check_versions.py, release-please-config.json]
checked: 4b811cd
verified: agent:documentalist
judged: 6fb0b14
judged-in-parts: 6fb0b14
-->

# DomoticsCore Architecture

**Version:** 2.13.0
**Status:** Production Ready

---

## Overview

DomoticsCore is a modular IoT framework for ESP32 with a clean component architecture and "batteries included" System component for rapid development.

---

## Header-Only Design

**Rationale:** Most components are header-only (`.h` files only) for simplicity and optimization.

### Why Header-Only?

✅ **Advantages:**
1. **No Linking Issues** - PlatformIO automatically includes headers, no manual library configuration
2. **Better Optimization** - Compiler can inline everything, reducing overhead
3. **Simpler Build** - No precompiled libraries (.a files), no linking errors
4. **Zero Overhead** - Unused functions are eliminated at compile-time
5. **ESP32 Friendly** - Embedded systems benefit from aggressive inlining

❌ **Exceptions (have .cpp files):**
- **DomoticsCore-Core** - Complex logic, reduce compilation time
- **DomoticsCore-OTA** - Large implementation, better in .cpp

### Implementation Pattern

Most components use a clean header-only approach:

```cpp
// LED.h (typical header-only component)
class LEDComponent : public IComponent {
    void begin() override {
        // Implementation directly in header
    }
};
```

**MQTT Pattern (header-only with separation):**

Some components separate declaration/implementation while staying header-only:

```cpp
// MQTT.h (declaration)
class MQTTComponent : public IComponent {
    ComponentStatus begin() override;  // Declared
};

#include "MQTT_impl.h"  // ← Include implementation at end

// MQTT_impl.h (implementation)
inline ComponentStatus MQTTComponent::begin() {
    // Implementation here
}
```

**Why `MQTT_impl.h` instead of `MQTT.cpp`?**
- Keeps it header-only (no compilation unit)
- Separates interface from implementation (readability)
- Still gets inlining benefits
- Avoids `.cpp` linking in PlatformIO

**This is NOT ESP32-specific** - it's a C++ pattern commonly used in template-heavy or embedded libraries (Boost, Eigen, etc.).

---

## Current Architecture

```
ComponentRegistry (Core)
    ↓ (Coordinates: dependency resolution, lifecycle)
    ↓
  System Component
    ↓ (Provides: WiFi, LED, Console, State Management)
    ↓ (Optional: WebUI, MQTT, HA, NTP, OTA, Storage)
    ↓
  Developer
    ↓ (Focus on application logic only)
```

**Clear Responsibilities:**
- **ComponentRegistry**: Coordinates components (dependencies, init order, lifecycle)
- **System**: High-level API, automatic setup, state management
- **Developer**: Application logic only

---

## Component List

### Core Components (12 total)

```
DomoticsCore/
├── DomoticsCore-Core/              ← Foundation (ComponentRegistry)
├── DomoticsCore-System/            ← All-in-one (Recommended)
├── DomoticsCore-LED/               ← LED effects & patterns
├── DomoticsCore-RemoteConsole/     ← Telnet debugging
├── DomoticsCore-Wifi/              ← WiFi with AP fallback
├── DomoticsCore-MQTT/              ← Message broker
├── DomoticsCore-WebUI/             ← Web interface
├── DomoticsCore-HomeAssistant/     ← HA auto-discovery
├── DomoticsCore-NTP/               ← Time sync
├── DomoticsCore-OTA/               ← Remote updates
├── DomoticsCore-Storage/           ← Persistent config
└── DomoticsCore-SystemInfo/        ← System monitoring
```

---

## System Component (Batteries Included)

### Preset Configurations

**Minimal** (WiFi, LED, Console):
```cpp
SystemConfig config = SystemConfig::minimal();
config.deviceName = "MyDevice";
System domotics(config);
domotics.begin();  // Everything automatic!
```

**Standard** (+ WebUI, NTP, Storage):
```cpp
SystemConfig config = SystemConfig::standard();
```

**FullStack** (+ MQTT, HA, OTA, SystemInfo):
```cpp
SystemConfig config = SystemConfig::fullStack();
config.mqttBroker = "192.168.1.100";
```

### Built-in State Management

```cpp
enum class SystemState {
    BOOTING,           // Initial boot
    WIFI_CONNECTING,   // Connecting to WiFi
    WIFI_CONNECTED,    // WiFi established
    SERVICES_STARTING, // Starting services
    READY,             // All services operational
    ERROR,             // Critical error
    OTA_UPDATE,        // Firmware update
    SHUTDOWN           // Graceful shutdown
};
```

**Automatic LED Patterns:**
- BOOTING → Fast blink (200ms)
- WIFI_CONNECTING → Slow blink (1s)
- WIFI_CONNECTED → Heartbeat (2s)
- READY → Breathing (3s)
- ERROR → Fast blink (300ms)

### Developer Experience

**Before (100+ lines):**
```cpp
// Manual LED setup
auto led = std::make_unique<LEDComponent>();
led->addSingleLED(2, "status");
core.addComponent(std::move(led));

// Manual WiFi
WiFi.begin(ssid, password);
// ... connection logic ...

// Manual console
auto console = std::make_unique<RemoteConsoleComponent>(config);
core.addComponent(std::move(console));

core.begin();
```

**After (10 lines):**
```cpp
SystemConfig config = SystemConfig::minimal();
config.deviceName = "MyDevice";
System domotics(config);
domotics.begin();  // Everything automatic!
```

---

## 1. Repository Structure

### Current: Monorepo ✅ RECOMMENDED

**Structure:**
```
DomoticsCore/
├── library.json (meta-package)
├── DomoticsCore-Core/
├── DomoticsCore-System/          ← NEW: All-in-one component
├── DomoticsCore-LED/
├── DomoticsCore-RemoteConsole/
├── DomoticsCore-Wifi/
├── DomoticsCore-MQTT/
├── DomoticsCore-WebUI/
├── DomoticsCore-HomeAssistant/
├── DomoticsCore-NTP/
├── DomoticsCore-OTA/
├── DomoticsCore-Storage/
└── DomoticsCore-SystemInfo/
```

### Monorepo Structure

**Rationale:**

✅ **Advantages:**
1. **Atomic Changes** - Update multiple components in a single commit
2. **Easier Testing** - Test inter-component dependencies immediately
3. **Simplified Versioning** - Coordinated releases across all components
4. **Developer Experience** - Clone once, get everything
5. **Cross-component Refactoring** - Make breaking changes across components safely
6. **Shared CI/CD** - Single build pipeline for all components
7. **Documentation Consistency** - Central docs generation

✅ **Current Success:**
- Examples work seamlessly across components
- Build system optimized for monorepo
- No dependency version conflicts

❌ **Multi-repo Drawbacks:**
- Version hell (Component A v1.2 needs MQTT v2.1 but Core v0.3...)
- Coordination overhead (breaking changes require PRs across repos)
- Testing complexity (integration tests scattered)
- Documentation fragmentation
- Release coordination nightmares

### Top-Level library.json

**Current Status:** ✅ **CORRECT - Fully functional meta-package**

```json
{
  "name": "DomoticsCore",
  "version": "2.13.0",
  "description": "ESP32/ESP8266 domotics framework with WiFi, MQTT, web interface, Home Assistant integration, and persistent storage",
  "frameworks": ["arduino"],
  "platforms": ["espressif32", "espressif8266"],
  "dependencies": [
    { "owner": "bblanchon", "name": "ArduinoJson", "version": "^7.0.0" },
    { "owner": "ESP32Async", "name": "ESPAsyncWebServer", "version": "^3.11.2" },
    { "owner": "ESP32Async", "name": "AsyncTCP", "version": "^3.4.8" },
    { "owner": "knolleary", "name": "PubSubClient", "version": "^2.8" }
  ]
}
```

**Purpose:**
1. **Meta-package** - Represents the entire framework
2. **PlatformIO Registry** - Searchable package name (`jn0v/DomoticsCore`)
3. **Version Coordination** - Single version for the framework (currently 2.13.0)
4. **Documentation Landing** - Entry point for users

**Build Configuration:**
The root `library.json` also defines:
- **Include paths**: `-IDomoticsCore-*/include` for all 12 components
- **Source filter**: `+<DomoticsCore-*/src/*>` collects all `.cpp` files
- **Extra script**: `DomoticsCore-WebUI/embed_webui.py` for WebUI asset compilation
- **`lib_archive: false`**: Prevents PlatformIO from archiving the library (needed for monorepo)

**Users can reference either:**
- `jn0v/DomoticsCore` (gets everything via the meta-package)
- `DomoticsCore-Core` (just the core)
- `DomoticsCore-MQTT` (specific component with its own dependencies)

---

## 2. Alternative: Multi-repo Consideration

### When to Split (Future):

**Only if:**
1. **Independent Release Cycles** - Components evolve completely independently
2. **External Adoption** - Core becomes library for non-IoT ESP32 projects
3. **Team Size >10** - Separate teams own different components
4. **Licensing Differences** - Some components need different licenses

**Current Recommendation:** **DON'T SPLIT**

Your project is:
- ✅ Cohesive ecosystem
- ✅ Designed to work together
- ✅ Manageable size (<20 components)
- ✅ Single maintainer/small team

---

## 3. Publishing Strategy

### PlatformIO Library Registry

**Individual Publishing:**
Each component is independently publishable:

```bash
# Publish individually
pio pkg publish DomoticsCore-Core
pio pkg publish DomoticsCore-MQTT
pio pkg publish DomoticsCore-HomeAssistant
```

**Benefits:**
- ✅ Users can cherry-pick components
- ✅ Each component has its own version
- ✅ Dependencies managed per component
- ✅ Still in one repo for development

---

## 4. Versioning Strategy

**Recommendation:** Synchronized major/minor, independent patches

```
DomoticsCore          v2.13.0
├── Core              v1.14.0
├── System            v1.4.1
├── Wifi              v1.4.1
├── WebUI             v1.5.0
├── MQTT              v1.11.0
├── HomeAssistant     v2.0.0
├── NTP               v1.3.0
├── OTA               v1.4.1
├── Storage           v1.4.2
├── LED               v1.4.0
├── RemoteConsole     v1.4.1
└── SystemInfo        v1.4.0
```

**Rules:**
1. **Root version** (2.13.0) represents the framework release
2. **Component versions** are independently maintained
3. **Patch versions** diverge for bug fixes
4. Use semantic versioning strictly
5. Versions move through release-please's release pull request (never manual edits)
6. `tools/check_versions.py` validates consistency across all `library.json` files

---

## 5. System Component Design

### "Batteries Included" Approach

**Rationale:**

The `System` component provides a high-level API that handles common setup automatically.

**Design Principles:**

1. **Preset Configurations**
   - `minimal()` - WiFi, LED, Console
   - `standard()` - + WebUI, NTP, Storage
   - `fullStack()` - + MQTT, HA, OTA, SystemInfo

2. **Automatic Setup**
   - State management built-in
   - LED patterns automatic
   - WiFi with AP fallback
   - Component initialization

3. **Progressive Enhancement**
   - Start simple (minimal)
   - Add features as needed (standard)
   - Full stack when required (fullStack)

**Benefits:**
- ✅ 10x less boilerplate code
- ✅ Consistent developer experience
- ✅ Production-ready defaults
- ✅ Still extensible for advanced users

---

## Summary

| Aspect | Decision | Status |
|--------|----------|--------|
| Repository Structure | Monorepo | ✅ Keep |
| Top-level library.json | Meta-package | ✅ Keep |
| Component Independence | Separate library.json per component | ✅ Current |
| Publishing | Individual + Meta-package | ✅ Implement |
| Versioning | Synchronized major/minor | ✅ Adopt |
| Coordinator Component | Removed, merged into System | ✅ Done |
| System Component | Batteries included approach | ✅ Implemented |

**Component Count:** 12 components (Core, System, WiFi, WebUI, MQTT, HomeAssistant, NTP, OTA, Storage, LED, RemoteConsole, SystemInfo)

**Current Status:**
1. Monorepo structure maintained
2. Root `library.json` acts as meta-package with external dependencies
3. Individual components publishable to PlatformIO registry
4. Versions moved by release-please (`release-please-config.json`), checked by `tools/check_versions.py`
5. Component interdependencies documented in each component's `library.json`
6. `CHANGELOG.md` maintained at root level

<!-- workline
sources: [DomoticsCore-System/include/DomoticsCore/System.h, DomoticsCore-System/include/DomoticsCore/SystemConfig.h, DomoticsCore-System/include/DomoticsCore/SystemPersistence.h, DomoticsCore-System/include/DomoticsCore/SystemTelemetry.h, DomoticsCore-System/include/DomoticsCore/SystemWebUISetup.h, DomoticsCore-System/library.json]
checked: 5adaa1e
judged: 6c5691b
verified: agent:documentalist
-->
# DomoticsCore-System -- Technical Reference

> **All development MUST comply with the [DomoticsCore Constitution](../../../.specify/memory/constitution.md).**

This document is the exhaustive API and behavior reference for the `DomoticsCore-System` component (v1.12.1). It covers every public class, struct, enum, method, configuration field, LED pattern, state transition, persistence key, event orchestration rule, and WebUI integration detail.

**Last verified against source:** 2026-03-10

---

## Table of Contents

1. [System Class](#system-class)
2. [SystemConfig Struct](#systemconfig-struct)
3. [Configuration Presets](#configuration-presets)
4. [SystemState Enum and Transitions](#systemstate-enum-and-transitions)
5. [LED Status Patterns](#led-status-patterns)
6. [Component Orchestration](#component-orchestration)
7. [Optional Component Integration](#optional-component-integration)
8. [Custom Console Commands](#custom-console-commands)
9. [Configuration Persistence (SystemPersistence)](#configuration-persistence)
10. [WebUI Setup (SystemWebUISetup)](#webui-setup)
11. [Boot Diagnostics](#boot-diagnostics)
12. [Heap Guards](#heap-guards)
13. [Built-in Console Commands](#built-in-console-commands)

---

## System Class

**Header:** `<DomoticsCore/System.h>`
**Namespace:** `DomoticsCore`

The `System` class is the top-level orchestrator. It owns a `Core` instance, creates and registers all components based on `SystemConfig`, manages the system lifecycle, and provides accessor methods for runtime interaction.

### Constructor

```cpp
System(const SystemConfig& cfg = SystemConfig());
```

Accepts a `SystemConfig` struct. If none is provided, default values are used (equivalent to `SystemConfig::minimal()` with empty WiFi credentials, which triggers AP mode).

### Destructor

```cpp
~System();
```

Calls `webUIProviders.cleanup()` to free all heap-allocated WebUI provider objects.

### Public Methods

| Method | Signature | Description |
|--------|-----------|-------------|
| `begin` | `bool begin()` | Initializes the entire system. Registers components, initializes Core, loads persisted configs, sets up event orchestration, initializes boot diagnostics, and transitions to `READY`. Returns `false` on Core initialization failure. Calling `begin()` twice is safe (logs a warning and returns `true`). |
| `loop` | `void loop()` | Runs `core.loop()`, feeds the loop watchdog, and runs the telemetry tick when one is due. Call this in the Arduino `loop()` function. |
| `getCore` | `Core& getCore()` | Returns a reference to the internal `Core` instance. Use this to add custom components or access the event bus. |
| `getState` | `SystemState getState() const` | Returns the current `SystemState`. |
| `getConsole` | `RemoteConsoleComponent* getConsole()` | Returns a pointer to the RemoteConsole component, or `nullptr` if console is disabled. |
| `getWiFi` | `WifiComponent* getWiFi()` | Returns a pointer to the WiFi component. |
| `onStateChange` | `void onStateChange(std::function<void(SystemState, SystemState)> callback)` | Registers a callback invoked on every state transition. Parameters are `(oldState, newState)`. Multiple callbacks are supported. |
| `registerCommand` | `void registerCommand(const String& name, std::function<String(const String&)> handler)` | Registers a custom telnet command. Delegates to `RemoteConsoleComponent::registerCommand()`. No-op if console is disabled. |
| `lastDeath` | `const SystemHelpers::CrashSummary& lastDeath() const` | The last death as the crash topic reports it, filled by `begin()` from the persisted `bootdiag` record when Storage holds one, from the flight recorder's RTC record otherwise. |
| `telemetry` | `const SystemHelpers::SystemTelemetry& telemetry() const` | The publisher: its topics, whether it is enabled, and its sent/skipped/failed counters. |

### Initialization Sequence (`begin()`)

The `begin()` method follows this exact order:

1. Print startup banner with device name and firmware version.
2. Auto-detect chip model via `HAL::getChipModel()` if `config.model` is empty.
3. Set state to `BOOTING`.
4. Register components in order: LED (early init), Storage, WiFi, RemoteConsole, then optional components (WebUI, NTP, MQTT+HA, OTA, SystemInfo).
5. Call `core.begin()`. If this fails, state transitions to `ERROR` and `begin()` returns `false`.
6. Load all persisted configurations from Storage (heap-guarded, 3072 bytes minimum).
7. Register WebUI providers with persistence callbacks (heap-guarded).
8. Set up event orchestration between components (heap-guarded).
9. Initialize boot diagnostics persistence (heap-guarded).
10. Transition to `READY` and print the ready banner with IP address and service URLs.

---

## SystemConfig Struct

**Header:** `<DomoticsCore/SystemConfig.h>`
**Namespace:** `DomoticsCore`

All fields have sensible defaults. Fields are grouped by functional area.

### Device Identity

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `deviceName` | `String` | `"DomoticsCore"` | Human-readable name shown in banners, WebUI, and HA discovery |
| `manufacturer` | `String` | `"DomoticsCore"` | Manufacturer identifier for HA device registry |
| `model` | `String` | `""` (auto) | Chip model. Auto-detected via `HAL::getChipModel()` if left empty |
| `firmwareVersion` | `String` | `"1.0.0"` | Firmware version reported in status and HA discovery |

### WiFi

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `wifiAutoConfig` | `bool` | `true` | Enables automatic AP mode when no SSID is configured |
| `wifiSSID` | `String` | `""` | Station mode SSID. Empty triggers AP mode if `wifiAutoConfig` is true. Set, it is the network the device tries at every boot, unless a network saved from the WiFi page has been joined: see [The Network Saved from the Page](#the-network-saved-from-the-page) |
| `wifiPassword` | `String` | `""` | Station mode password |
| `wifiAPSSID` | `String` | `""` | AP SSID. Empty means `{deviceName}-{XXXXXXXX}`: the name cut to 23 characters, then eight upper-case hex digits of the chip id (its upper word on ESP32, the whole 32-bit id on ESP8266). A stored empty AP SSID gets the same name |
| `wifiAPPassword` | `String` | `""` | AP password. Empty creates an open access point |
| `wifiRescueAPDelay` | `uint32_t` | `0` | ESP32 only. With `wifiSSID` set: once the network has been lost this long (ms), open the AP above (`wifiAPSSID`, `wifiAPPassword` of 8 characters or more) until the network is back. `0` = off. A stored `wifi_rescue` (the delay set from the WiFi page) replaces it, the network in the code too: with the network saved from the page once joined, it is the one stored WiFi setting read then. With `wifiSSID` and `wifiAPPassword` set, the component holds that AP name and password even at `0`, so a delay set later from the page finds them |

### LED

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `enableLED` | `bool` | `true` | Enable the status LED component |
| `ledPin` | `uint8_t` | `2` | GPIO pin for the status LED |
| `ledActiveHigh` | `bool` | `true` | Set to `false` for LEDs wired active-low (inverted) |

### RemoteConsole

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `enableConsole` | `bool` | `true` | Enable the telnet console |
| `consolePort` | `uint16_t` | `23` | TCP port for telnet connections |
| `consoleMaxClients` | `uint8_t` | `3` | Maximum simultaneous telnet clients |
| `consolePassword` | `String` | `""` | When non-empty, the console requires `auth <password>` before commands and log output (`RemoteConsoleConfig::requireAuth`) |

### WebUI

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `enableWebUI` | `bool` | `false` | Enable the web interface |
| `webUIPort` | `uint16_t` | `80` | HTTP port for the web server |

### MQTT

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `enableMQTT` | `bool` | `false` | Enable the MQTT client |
| `mqttBroker` | `String` | `""` | MQTT broker hostname or IP |
| `mqttPort` | `uint16_t` | `1883` | MQTT broker port |
| `mqttUser` | `String` | `""` | MQTT username (optional) |
| `mqttPassword` | `String` | `""` | MQTT password (optional) |
| `mqttClientId` | `String` | `""` | MQTT client ID. Auto-generated if empty |
| `mqttUseTLS` | `bool` | `false` | Connect over TLS |
| `mqttCaCert` | `const char*` | `nullptr` | PEM root CA for TLS, required by `mqttUseTLS`; not copied, so a static array |

### Home Assistant

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `enableHomeAssistant` | `bool` | `false` | Enable HA auto-discovery (requires MQTT) |

### Telemetry

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `telemetryIntervalSec` | `uint16_t` | `60` | With MQTT enabled, publish `{clientId}/telemetry` this often and `{clientId}/crash` at every connect. `0` disables both and registers no Home Assistant entities. |
| `telemetryHeapFloor` | `uint32_t` | `4096` | A tick that finds less allocatable heap than this is skipped and counted, so the publisher is not what finishes a starving device. |

See [Telemetry](#telemetry-1) for the payloads.

### NTP

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `enableNTP` | `bool` | `false` | Enable time synchronization |
| `ntpServer` | `String` | `"pool.ntp.org"` | First NTP server; the component's other defaults follow it |
| `ntpTimezone` | `String` | `"UTC0"` | POSIX timezone string handed to the NTP component |

### OTA

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `enableOTA` | `bool` | `false` | Enable over-the-air firmware updates |

> `otaPassword` was removed in v2.1.0. It was documented here as requiring "a
> bearer token for authentication" on OTA uploads; it was assigned to
> `OTAConfig::bearerToken`, which no code path ever read. Setting it protected
> nothing. Upload endpoints are now gated behind WebUI authentication (SEC-3) —
> configure `WebUIConfig::enableAuth`, `username` and `password` instead.

### SystemInfo

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `enableSystemInfo` | `bool` | `false` | Enable the SystemInfo diagnostic component |

### Storage

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `enableStorage` | `bool` | `false` | Enable NVS-backed persistent storage |
| `storageNamespace` | `String` | `"domotics"` | NVS namespace for key-value storage |

### Logging

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `defaultLogLevel` | `LogLevel` | `LOG_LEVEL_INFO` | Default log verbosity for the console sink |

### Removed Fields (v1.4.1)

The following fields previously existed in `SystemConfig` but have been removed. They are no longer present in the source and must not be used:

| Former Field | Reason for Removal |
|--------------|--------------------|
| `haDiscoveryPrefix` | HA discovery prefix is now set exclusively via `HAConfig.discoveryPrefix` (loaded from Storage key `ha_disc_prefix`). |
| `webUIEnableAPI` | The WebUI REST API is always enabled when WebUI is active; the toggle was unnecessary. |
| `wifiTimeout` | WiFi connection timeout is managed internally by `WifiComponent`; no user-facing config field is needed. |

---

## Configuration Presets

`SystemConfig` provides three static factory methods that return pre-configured instances.

| Preset | Factory | Components Enabled |
|--------|---------|-------------------|
| **Minimal** | `SystemConfig::minimal()` | LED, Console, WiFi (auto-config) |
| **Standard** | `SystemConfig::standard()` | Minimal + WebUI, NTP, Storage |
| **Full Stack** | `SystemConfig::fullStack()` | Standard + MQTT, HomeAssistant, OTA, SystemInfo |

Each preset builds incrementally: `standard()` calls `minimal()` first, and `fullStack()` calls `standard()` first. You can further customize any field after calling the factory.

---

## SystemState Enum and Transitions

**Header:** `<DomoticsCore/SystemConfig.h>`
**Namespace:** `DomoticsCore`

```cpp
enum class SystemState {
    BOOTING,           // Initial boot
    WIFI_CONNECTING,   // Connecting to WiFi
    WIFI_CONNECTED,    // WiFi established
    SERVICES_STARTING, // Starting services
    READY,             // All services operational
    ERROR,             // Critical error
    OTA_UPDATE,        // Firmware update in progress
    SHUTDOWN           // Graceful shutdown
};
```

### State Transitions

The System class manages transitions via the private `setState()` method. Each transition:

1. Logs the transition: `"State: OLD -> NEW"`.
2. Updates the LED pattern via `updateLEDPattern()`.
3. Invokes all registered `onStateChange` callbacks with `(oldState, newState)`.

Duplicate transitions (setting a state that is already active) are silently ignored.

### String Conversion

```cpp
const char* systemStateToString(SystemState state);
```

Returns a human-readable C-string (e.g., `"BOOTING"`, `"READY"`, `"ERROR"`). Returns `"UNKNOWN"` for values outside the enum range.

### Normal Boot Sequence

```
BOOTING -> READY
```

The intermediate states (`WIFI_CONNECTING`, `WIFI_CONNECTED`, `SERVICES_STARTING`) are available for external code to use via the event bus or by calling `setState()` through custom orchestration, but the default `begin()` transitions directly from `BOOTING` to `READY` (or `ERROR` on failure).

---

## LED Status Patterns

When a state transition occurs, `updateLEDPattern()` maps the new state to an LED effect on the `"status"` LED. The LED component must be enabled (`config.enableLED = true`) for this to take effect.

| SystemState | LED Effect | Speed (ms) | Visual Description |
|-------------|-----------|------------|---------------------|
| `BOOTING` | `Blink` | 200 | Fast blink -- system is starting |
| `WIFI_CONNECTING` | `Blink` | 1000 | Slow blink -- waiting for network |
| `WIFI_CONNECTED` | `Pulse` | 2000 | Heartbeat-style double pulse |
| `SERVICES_STARTING` | `Fade` | 1500 | Smooth sine-wave fade in/out |
| `READY` | `Breathing` | 3000 | Slow cosine breathing -- normal operation |
| `ERROR` | `Blink` | 300 | Alert blink -- something failed |
| `OTA_UPDATE` | Solid White | -- | Constant on (solid white, full brightness) |
| `SHUTDOWN` | Off | 0 | LED turns off completely |

The `"status"` LED is registered during initialization as a single LED on `config.ledPin` with the inversion flag set to `!config.ledActiveHigh`.

---

## Component Orchestration

The `setupEventOrchestration()` method wires inter-component events using the Core `EventBus`. All orchestration is conditional on whether the required components and libraries are compiled in.

### WiFi -> MQTT

When the `WifiEvents::EVENT_STA_CONNECTED` event fires with a `true` payload, the System calls `mqttComp->connect()` to trigger MQTT connection. If WiFi is already connected at orchestration setup time, the MQTT connection is triggered immediately.

Both are asked only while MQTT is on (`getConfig().enabled`). MQTT switched off — in the settings card, or stored off by it — stays off when WiFi is lost and comes back, and after a reboot: the WiFi event opens no session, and the page and Storage keep saying off until the card switches MQTT on again. An application that calls `connect()` itself still connects.

### NTP Event Logging

When `NTPEvents::EVENT_SYNCED` fires, the System logs `"NTP time synchronized"`.

### MQTT -> Home Assistant

When `HAEvents::EVENT_DISCOVERY_PUBLISHED` fires, the System logs the number of published HA entities.

### MQTT -> Telemetry

With MQTT present and `telemetryIntervalSec > 0`, the publisher is configured from the MQTT client id and given its sink; `MQTTEvents::EVENT_CONNECTED` publishes the crash record; when Home Assistant is present, the eight diagnostic entities are registered here, before any connection can happen. Home Assistant subscribed to the connect event earlier, in its own `begin()`, so its discovery burst runs first in the dispatch and the crash publish is the one the rate limit may queue.

---

## Optional Component Integration

All optional components use `__has_include()` compile-time detection. If the corresponding library is installed and the `enable*` flag in `SystemConfig` is `true`, the component is created and registered with Core. If the flag is `true` but the library is not installed, a warning is logged.

| Component | Library Header | Config Flag | Core Registration Name |
|-----------|---------------|-------------|----------------------|
| Storage | `<DomoticsCore/Storage.h>` | `enableStorage` | `"Storage"` |
| WebUI | `<DomoticsCore/WebUI.h>` | `enableWebUI` | `"WebUI"` |
| NTP | `<DomoticsCore/NTP.h>` | `enableNTP` | `"NTP"` |
| MQTT | `<DomoticsCore/MQTT.h>` | `enableMQTT` | `"MQTT"` |
| HomeAssistant | `<DomoticsCore/HomeAssistant.h>` | `enableHomeAssistant` | `"HomeAssistant"` |
| OTA | `<DomoticsCore/OTA.h>` | `enableOTA` | `"OTA"` |
| SystemInfo | `<DomoticsCore/SystemInfo.h>` | `enableSystemInfo` | `"System Info"` |

### Required Components (always registered)

| Component | Core Registration Name | Notes |
|-----------|----------------------|-------|
| LED | `"LED"` | Only if `enableLED` is true; early-initialized before Core |
| Wifi | `"Wifi"` | Always registered; AP mode if SSID is empty |
| RemoteConsole | `"RemoteConsole"` | Only if `enableConsole` is true |

### Home Assistant Node ID Generation

The HA `nodeId` is derived from `config.deviceName`: truncated to 32 characters, lowercased, and spaces replaced with underscores. The HomeAssistant component then replaces every character other than letters, digits, `_` and `-` with `_` (`HA::cleanNodeId`).

---

## Custom Console Commands

```cpp
void registerCommand(const String& name, std::function<String(const String&)> handler);
```

Delegates directly to `RemoteConsoleComponent::registerCommand()`. The handler receives the argument string (everything after the command name) and returns a response string. If the console is disabled (`console == nullptr`), the call is silently ignored.

**Example:**

```cpp
system.registerCommand("relay", [](const String& args) {
    if (args == "on") { digitalWrite(5, HIGH); return String("ON\n"); }
    if (args == "off") { digitalWrite(5, LOW); return String("OFF\n"); }
    return String("Usage: relay on|off\n");
});
```

---

## Configuration Persistence

**Header:** `<DomoticsCore/SystemPersistence.h>`
**Namespace:** `DomoticsCore::SystemHelpers`

The persistence module loads and saves component configurations from/to the Storage component (ESP32 NVS). It is invoked during `System::begin()` after Core initialization.

### Entry Point

```cpp
void loadAllConfigs(Core& core, SystemConfig& config, Components::WifiComponent* wifi);
```

This function:
1. Calls `registerStorageKeys()` to register all known keys with Storage for enumeration.
2. Calls individual loaders: `loadDeviceName`, `loadWifiConfig`, `loadWebUIConfig`, `loadNTPConfig`, `loadMQTTConfig`, `loadHomeAssistantConfig`.

### Registered Storage Keys

Keys are organized by component group:

| Group | Key | Type | Description |
|-------|-----|------|-------------|
| **System** | `device_name` | `s` (string) | Device name |
| **WiFi** | `wifi_ssid` | `s` | WiFi SSID |
| | `wifi_pass` | `s` | WiFi password |
| | `wifi_autocon` | `b` (bool) | Auto-connect enabled |
| | `wifi_ap_en` | `b` | AP mode enabled |
| | `wifi_ap_ssid` | `s` | AP SSID |
| | `wifi_ap_pass` | `s` | AP password |
| | `wifi_rescue` | `i` (int) | Rescue AP delay in ms, `0` = off |
| | `wifi_joined` | `b` | The stored `wifi_ssid` and `wifi_pass` were saved from the page and the device joined them. Absent: `false` |
| **WebUI** | `webui_theme` | `s` | UI theme |
| | `webui_color` | `s` | Primary accent color |
| | `webui_auth` | `b` | Authentication enabled |
| | `webui_user` | `s` | Username |
| | `webui_pass` | `s` | Password |
| **NTP** | `ntp_enabled` | `b` | NTP enabled |
| | `ntp_timezone` | `s` | Timezone string |
| | `ntp_interval` | `i` (int) | Sync interval |
| | `ntp_servers` | `s` | Comma-separated server list |
| **MQTT** | `mqtt_enabled` | `b` | MQTT enabled |
| | `mqtt_broker` | `s` | Broker address |
| | `mqtt_port` | `i` | Broker port |
| | `mqtt_user` | `s` | Username |
| | `mqtt_pass` | `s` | Password |
| | `mqtt_clientid` | `s` | Client ID |
| | `mqtt_tls` | `b` | TLS |
| | `mqtt_lwt_en` | `b` | Last Will enabled |
| | `mqtt_lwt_topic` | `s` | Last Will topic |
| | `mqtt_lwt_msg` | `s` | Last Will message |
| **HomeAssistant** | `ha_nodeid` | `s` | Node ID |
| | `ha_device_name` | `s` | Device name |
| | `ha_disc_prefix` | `s` | Discovery prefix |
| | `ha_mfg` | `s` | Manufacturer |
| | `ha_model` | `s` | Model |
| | `ha_sw_ver` | `s` | Software version |
| | `ha_area` | `s` | Suggested area |
| **OTA** | `ota_url` | `s` | Firmware URL |
| | `ota_reboot` | `b` | Reboot after update |
| **Boot Diag** (not registered*) | `boot_count` | `i` | Persisted boot counter |
| | `bootdiag` | blob | `SystemHelpers::BootDiagRecord`, 64 bytes: this boot's reset reason, heap at boot and tracked minimum, plus the last recorded death (promotion, phase, build id, uptime, reason, epc1, failed allocation, heap minimum, dedup key, count of identical deaths). Replaces `last_reset`, `boot_heap` and `boot_minheap` since OBS-3, so a boot costs two Storage writes; those keys, and OBS-6's `last_heap`/`last_minheap`, are removed on the first boot of a build carrying it. |

\* Boot Diag keys are used directly via `storage->getInt()`/`storage->putBlob()` in `initBootDiagnosticsPersistence()` but are **not** registered with `storage->registerKeys()`. They will not appear in Storage key enumeration.

### Empty Stored Values

Where empty can only mean "the default", a string key stored empty does not replace what the firmware was built with: the MQTT client id and Last Will topic, the Home Assistant node id, device name and discovery prefix, the WebUI theme, colour, username and password, the NTP timezone, and the device name. Where empty is a choice, the stored value stands: an empty MQTT broker (MQTT off), username or password (an anonymous broker), Last Will message, and the Home Assistant manufacturer, model, software version and area.

### WiFi Config Loading Note

When WiFi configuration is loaded from Storage during `begin()`, the WiFi mode update is **deferred** (not called immediately). This avoids heap exhaustion during the initialization phase when the `configSaveCallback` is not yet set.

---

## WebUI Setup

**Header:** `<DomoticsCore/SystemWebUISetup.h>`
**Namespace:** `DomoticsCore::SystemHelpers`

### WebUIProviders Struct

Holds raw pointers to all dynamically allocated WebUI provider instances for cleanup in the `System` destructor.

```cpp
struct WebUIProviders {
    // Conditional members based on __has_include
    WifiWebUI* wifi;
    NTPWebUI* ntp;
    MQTTWebUI* mqtt;
    OTAWebUI* ota;
    SystemInfoWebUI* sysInfo;
    RemoteConsoleWebUI* console;
    HomeAssistantWebUI* ha;

    void cleanup();  // Deletes all non-null pointers
};
```

### Provider Registration

```cpp
void setupWebUIProviders(
    Core& core,
    SystemConfig& config,
    WebUIProviders& providers,
    Components::WifiComponent* wifi,
    Components::RemoteConsoleComponent* console
);
```

For each optional WebUI provider library detected via `__has_include`:

1. Checks available heap against `MIN_HEAP_PER_PROVIDER` (6500 bytes). If heap is too low, skips remaining providers and returns.
2. Creates the provider via `new`.
3. If Storage is available, sets a `configSaveCallback` lambda that persists the component's config to the corresponding NVS keys.
4. Registers the provider with the WebUI component via `registerProviderWithComponent()`.

### Supported WebUI Providers

| Provider | Compile Guard | Component |
|----------|--------------|-----------|
| `WifiWebUI` | `WEBUI_SETUP_HAS_WIFI_WEBUI` | WiFi |
| `NTPWebUI` | `WEBUI_SETUP_HAS_NTP_WEBUI` | NTP |
| `MQTTWebUI` | `WEBUI_SETUP_HAS_MQTT_WEBUI` | MQTT |
| `OTAWebUI` | `WEBUI_SETUP_HAS_OTA_WEBUI` | OTA |
| `SystemInfoWebUI` | `WEBUI_SETUP_HAS_SYSINFO_WEBUI` | SystemInfo |
| `RemoteConsoleWebUI` | `WEBUI_SETUP_HAS_CONSOLE_WEBUI` | RemoteConsole |
| `HomeAssistantWebUI` | `WEBUI_SETUP_HAS_HA_WEBUI` | HomeAssistant |

### Core Dump API Endpoints

Registered whenever the WebUI component exists, whatever the platform:

| Route | Method | Description |
|-------|--------|-------------|
| `/api/system/coredump` | `GET` | Streams the core dump image waiting in the ESP32's `coredump` partition as `application/octet-stream`, fixed length, `Content-Disposition: attachment; filename="coredump.bin"` — no build id in the name, since the image belongs to the build that panicked, which an OTA may have replaced; the image's header carries that build's SHA-256 and the decoder checks it against the ELF. `404 {"error":"no core dump"}` when none waits or the platform has no partition; `500 {"error":"core dump unreadable"}` when the first byte cannot be read. A read that fails mid-stream ends the body short and logs an error. Behind `enableAuth`. |
| `/api/system/coredump/erase` | `POST` | Erases the image. Refuses `403` without this boot's CSRF token, then the authentication challenge, then `409` while a download is in flight; `200 {"success":true}` when erased, `500 {"success":false,"error":"erase failed"}` when the image is still there afterwards, `404` when there was none. SystemInfo's boot diagnostics are refreshed so `bootdiag` no longer announces the dump. |

The image is the partition's own bytes from offset 0 — length word, version, task count, the ELF, a CRC32 — which `esp-coredump info_corefile --core <file> --core-format raw <firmware.elf>` decodes against the ELF of the build that panicked.

### Provider `.init()` Calls

The **NTP**, **OTA** and **RemoteConsole** WebUI providers require an additional `.init(webuiComponent)` call after `registerProviderWithComponent()`. This call registers provider-specific API routes on the WebUI web server (`/api/ntp/timezones` for NTP, `/api/console/loglevels` for RemoteConsole, the upload route for OTA). The System makes these calls; the routes themselves are described in each component's reference. Other providers do not require this extra step.

### What Each Card Persists

Every field a settings card edits is saved and loaded back at the next boot:

- **MQTT**: broker, port, username, password, client id, enabled, TLS, and the Last Will's enabled flag, topic and message. A stored value wins over the firmware's: a device whose card was saved with TLS off stays off after a firmware that sets `mqttUseTLS`, until the card turns it on. A stored `mqtt_enabled` of `false` is applied as MQTT switched off: the component's `begin()` runs before the stored settings are read and, with WiFi already up, may open a session; `loadMQTTConfig()` closes it (`switchOff()`) before applying the configuration, so the device is off the broker once `System::begin()` returns. The CA is never stored; it always comes from the firmware.
- **Home Assistant**: node id, device name, discovery prefix, manufacturer, model and suggested area. `swVersion` has no field on the card; it is loaded from `ha_sw_ver` when present.
- **OTA**: firmware URL and auto-reboot.
- **SystemInfo**: the device name, which also updates the WebUI's copy so the page header follows it at once.
- **WiFi**: any save of the card stores the network's name and password, "Connect to Network", the access point's tick, name and password, and the rescue delay (`wifi_*`), the firmware's network too when the device is on it. Without `wifiSSID` all of them are loaded back. With `wifiSSID` set, only the rescue delay is, and the network's name and password once the device has joined them: see below.

### The Network Saved from the Page

On a device whose firmware sets `wifiSSID`, a network saved from the WiFi card wins over the firmware's at the next boot once the device has joined it, and at every boot after, its router on or off, and over a later change of `wifiSSID`. Until then a boot goes back to the firmware's network, so a typing mistake is healed by a power cut.

- **Saved from the page**: a name, and a name and password other than `wifiSSID` and `wifiPassword`. The firmware's network, stored by any save of the card, never is.
- **Joined**: the station connected (`WifiEvents::EVENT_STA_CONNECTED`) and the last attempt of the component was on that name and password (`WifiComponent::lastAttemptUsed()`); the device then stores `wifi_joined`. A station still on the network it was on at the save has not joined the new one, "Enable Access Point" ticked or not.
- A save that stores another name or password, or the firmware's network, clears `wifi_joined` before it writes the network: a joined network, then a mistyped one, then a boot gives the firmware's network, not the one joined before.
- At the boot, `loadWifiConfig()` drops the attempt `WifiComponent::begin()` started on the firmware's network and starts one on the stored network. Only the name and password change: "Connect to Network" and the access point's tick, name and password stay the firmware's.
- A network stored by a version without `wifi_joined` is not known as joined: the firmware's stays. Saving it again from the page, and joining it, brings it back.
- The way back to the firmware's network: save it again from the page. The application can also call `StorageComponent::remove("wifi_joined")` (or `remove("wifi_ssid")`).
- Without `wifiSSID` nothing of this applies: the stored network is tried, joined or not.

### WebUI Self-Persistence

The WebUI component itself receives a `configCallback` that persists theme, device name, primary color, auth settings, username, and password to Storage. The password is only saved when non-empty.

### WiFi Config Save Callback

The WiFi config save lambda is always set on the `WifiComponent` (via `setConfigSaveCallback`) whenever Storage is available, regardless of whether the WifiWebUI provider is registered. This is critical for the STA fallback auto-save mechanism that prevents boot loops. The same block subscribes to `WifiEvents::EVENT_STA_CONNECTED` to store `wifi_joined` (see [The Network Saved from the Page](#the-network-saved-from-the-page)).

---

## Boot Diagnostics

The first statement of `System::begin()` is `FlightRecorder::instance().begin(true)`: the RTC record of the last death is read and, if it describes one, held until step 9 (OBS-3; see the Core reference). When both Storage and SystemInfo components are enabled, `initBootDiagnosticsPersistence()` then:

1. Loads `boot_count` from Storage and increments it, and pushes it into SystemInfo via `setBootCount()`.
2. Writes the `bootdiag` blob (`SystemHelpers::persistBootDiagnostics()`): this boot's figures and the last death on record. An identical death — same build, reason and site — increments the blob's count instead of replacing the first occurrence; a clean boot carries the last death forward.
3. Removes the keys the blob replaced, once.

Whether that ran or not, `begin()` then captures the last death for the telemetry publisher (`lastDeath()`) and acknowledges the recorder so the fresh record takes RTC. The `bootdiag` console command prints the recorder's promoted record (Core), the component behind its phase marker (this build's initialization order, decoded by `Core::componentNameAtInitIndex()`), this boot's diagnostics (SystemInfo's `formatBootDiagnostics()`) and the persisted blob; the output is cut at 1 KB with a `...` marker.

---

## Telemetry

`SystemHelpers::SystemTelemetry` (`SystemTelemetry.h`) is a pure publisher: it knows nothing of MQTT, Home Assistant or the HAL. `System` hands it a sink and fills its samples; a test hands it a scripted sink. Both payloads are built with `snprintf` into stack buffers, so nothing allocates on the device's side of the MQTT client.

| Topic | When | Retained | Payload |
|---|---|---|---|
| `{clientId}/telemetry` | every `telemetryIntervalSec`, while connected | no | `{"heap":N,"largest":N,"min":N,"trough":N,"uptime":N,"boot":N,"rssi":N|null,"fails":N,"fail_last":N,"queue_peak":N,"skipped":N,"failed":N,"build":"xxxxxxxx"}` |
| `{clientId}/crash` | at every MQTT connect | yes | the last death, below |

Telemetry fields: `heap` is the allocatable free heap and `largest` the largest free block (the HAL's gauges, not `ESP.getFreeHeap()`); `trough` is the flight recorder's — the lowest allocatable heap seen inside its last 10-second sampling window, 16-byte granular, which catches a dip a once-a-minute sample would miss; `min` is the boot-long minimum, the lowest of every `heap` and every `trough` the publisher has seen, so it never rises; `uptime` counts through the 49.7-day `millis()` wrap; `boot` is the persisted boot count, `0` without Storage; `rssi` is `null` without a station link (Home Assistant then reads `unknown` rather than a perfect 0 dBm); `fails`/`fail_last` are this boot's survived allocation failures and the last one's size; `queue_peak` is the EventBus queue's high-water mark in percent of its budget, reported whether or not an event was ever dropped; `skipped` counts ticks refused by the heap floor and `failed` ticks the transport refused (offline, over the publish rate limit, a packet larger than the client's buffer, or a client error). Both counters are cumulative since boot; a rise between two payloads is what explains the gap between them. The tick goes through `MQTTComponent::publishNow()` and is never queued: a sample delivered late is a sample wrong. A skipped tick is also logged, at most once per interval.

The crash payload names its source: `{"source":"persisted"|"rtc"|"none", "promotion":"crash callback"|"unexpected reset"|"software reset not requested by the firmware"|"none", "phase":N, "build":"xxxxxxxx", "uptime_ms":N, "reason":N, "epc1":"0x…", "fail_size":N, "fail_caller":"0x…", "min_free":N, "dedup":"xxxxxxxx"}` plus `"same_count":N` when persisted (how many boots recorded this same death), `"reset":"…"` when read from RTC (the reason the promotion saw), and `"coredump":{"waiting":bool,"size":N}` on a platform that has a partition. A torn record (its CRC failed) emits `source`, `promotion`, `phase` and `"torn":1` and nothing else, since the other fields are what the CRC could not vouch for. Without a death on record: `{"source":"none","promotion":"none"}`. The publish at connect goes through `publish()` and may be queued behind Home Assistant's discovery burst; it is retained, so a late arrival is harmless.

Both topics are built from the MQTT client id with each MQTT wildcard (`#`, `+`) written `_`, as the default will topic is: the id `Tank #2` publishes on `Tank _2/telemetry` and `Tank _2/crash`, an id with neither keeps its topics as typed, and the client id itself is sent unchanged. The Home Assistant discovery configs name the very strings the publisher builds, so the two can never differ. An MQTT client id longer than 80 characters disables telemetry with one warning. The core dump state in the crash payload is re-read at every connect, so an erase through the WebUI is reflected without a reboot. On the boot right after a death the persisted record carries `reset` too, since the flight recorder still knows the reason the promotion saw.

### Home Assistant entities

When the Home Assistant component is present, eight `diagnostic`-category sensors read the two topics through a value template (`val_tpl`), so one publish per tick feeds them all:

| id | unit / device class | state class | reads |
|---|---|---|---|
| `free_heap` | B, `data_size` | `measurement` | `heap` |
| `sys_heap_largest` | B, `data_size` | `measurement` | `largest` |
| `sys_heap_min` | B, `data_size` | `measurement` | `min` |
| `uptime` | s, `duration` | `total_increasing` | `uptime` |
| `sys_boot_count` | — | `total_increasing` | `boot` |
| `wifi_signal` | dBm, `signal_strength` | `measurement` | `rssi` |
| `sys_alloc_failures` | — | `total_increasing` | `fails` |
| `sys_last_death` | text | — | `promotion`; the whole crash payload as its attributes |

`sys_last_death` carries no availability block: the device's LWT would mark it unavailable at the moment the device dies, which is the moment the retained record is wanted. The seven others do grey out with the device. An id the application has already declared when the system entities are registered is left to the application, with a warning; the definitions live in `SystemTelemetry::entityDefs()` beside the formatter that produces the keys they read.

---

## Heap Guards

All post-Core-initialization steps in `begin()` are guarded by a minimum heap threshold:

```cpp
static constexpr uint32_t MIN_HEAP_POST_INIT = 3072;
```

If `HAL::getFreeHeap()` falls below this value, the step is skipped with a warning log. This applies to:

- Configuration loading from Storage
- WebUI provider registration
- Event orchestration setup
- Boot diagnostics persistence

WebUI provider registration uses a separate, stricter threshold:

```cpp
static constexpr uint32_t MIN_HEAP_PER_PROVIDER = 6500;
```

This ensures sufficient heap remains for AsyncWebServer to handle concurrent HTTP connections after each provider is registered.

---

## Built-in Console Commands

These commands are automatically registered when the RemoteConsole is enabled:

| Command | Description | Output |
|---------|-------------|--------|
| `status` | System status summary | Device name, version, uptime, free heap, current state |
| `wifi` | WiFi detailed status | Delegates to `WifiComponent::getDetailedStatus()` |
| `storage` | Storage contents dump | Delegates to `StorageComponent::dumpContents()`. Accepts an argument string but currently ignores it. |
| `bootdiag` | Boot diagnostics | The last death the flight recorder kept, this boot's count, reset reason and heap figures, and the persisted `bootdiag` blob |
| `crash <kind>` | Die on purpose (OBS-3 board checks) | `abort`, `oom`, `null`, `swdt`, `hwdt`, `hang`, `restart` (a raw `esp_restart()`/`ESP.restart()`, not through the HAL: what the ESP32 shutdown handler alone must mark as the firmware's own). Registered only under `DOMOTICS_ENABLE_CRASH_COMMANDS`, which no shipped environment sets: it is a remote reboot (SEC-4). |

These are in addition to commands provided by the RemoteConsole component itself (e.g., `help`, `level`, `info`, `heap`, `reboot`).

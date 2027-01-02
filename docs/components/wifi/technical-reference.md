<!-- workline
sources: [DomoticsCore-Wifi/include/DomoticsCore/INetworkProvider.h, DomoticsCore-Wifi/include/DomoticsCore/IPAddress_Stub.h, DomoticsCore-Wifi/include/DomoticsCore/WiFiServer_ESP32.h, DomoticsCore-Wifi/include/DomoticsCore/WiFiServer_ESP8266.h, DomoticsCore-Wifi/include/DomoticsCore/WiFiServer_HAL.h, DomoticsCore-Wifi/include/DomoticsCore/WiFiServer_Stub.h, DomoticsCore-Wifi/include/DomoticsCore/Wifi.h, DomoticsCore-Wifi/include/DomoticsCore/WifiEvents.h, DomoticsCore-Wifi/include/DomoticsCore/WifiWebUI.h, DomoticsCore-Wifi/include/DomoticsCore/Wifi_ESP32.h, DomoticsCore-Wifi/include/DomoticsCore/Wifi_ESP8266.h, DomoticsCore-Wifi/include/DomoticsCore/Wifi_HAL.h, DomoticsCore-Wifi/include/DomoticsCore/Wifi_Stub.h]
checked: 636748e
judged: 0ced3a9
verified: agent:documentalist
-->
# DomoticsCore-Wifi -- Technical Reference

> **All development MUST comply with the [DomoticsCore Constitution](../../../.specify/memory/constitution.md).**

## Table of Contents

- [Architecture Overview](#architecture-overview)
- [WifiConfig](#wificonfig)
- [WifiComponent](#wificomponent)
  - [Constructor](#constructor)
  - [Lifecycle Methods](#lifecycle-methods)
  - [Connection Management](#connection-management)
  - [AP Management](#ap-management)
  - [Scanning](#scanning)
  - [Status and Information](#status-and-information)
  - [Configuration](#configuration)
  - [Deferred Operations](#deferred-operations)
- [INetworkProvider Interface](#inetworkprovider-interface)
- [Connection Modes](#connection-modes)
  - [STA Mode (Station)](#sta-mode-station)
  - [AP Mode (Access Point)](#ap-mode-access-point)
  - [STA+AP Mode (Dual)](#staap-mode-dual)
- [Reconnection Logic](#reconnection-logic)
- [Async Scanning](#async-scanning)
- [Credential Management](#credential-management)
- [AP Auto-SSID Generation](#ap-auto-ssid-generation)
- [WifiEvents](#wifievents)
- [WifiWebUI Provider](#wifiwebui-provider)
- [WiFi HAL](#wifi-hal)
  - [HAL Enums](#hal-enums)
  - [HAL Functions](#hal-functions)
  - [Platform Implementations](#platform-implementations)
- [Platform Differences](#platform-differences)
  - [ESP32](#esp32)
  - [ESP8266](#esp8266)
  - [Stub (Native Tests)](#stub-native-tests)
- [WiFiServer HAL](#wifiserver-hal)

---

## Architecture Overview

The WiFi component follows a layered architecture:

```
+-------------------+     +-------------------+
| WifiWebUI         |     | Other Components  |
| (WebUI Provider)  |     | (MQTT, System)    |
+--------+----------+     +--------+----------+
         |                          |
         v                          v
+-------------------------------------------+
| WifiComponent : IComponent,               |
|                 INetworkProvider           |
+-------------------------------------------+
         |
         v
+-------------------------------------------+
| WiFiHAL (Hardware Abstraction Layer)      |
+----+---------------+---------------------+
     |               |                     |
     v               v                     v
Wifi_ESP32.h   Wifi_ESP8266.h       Wifi_Stub.h
```

`WifiComponent` extends both `IComponent` (for lifecycle management) and `INetworkProvider` (for generic network access). The HAL layer isolates all platform-specific WiFi SDK calls behind a unified API, complying with Constitution principle IX (HAL #ifdef Isolation).

---

## WifiConfig

Configuration structure for the WiFi component. Defined in `Wifi.h`.

```cpp
struct WifiConfig {
    String ssid = "";                   // WiFi network SSID (empty = AP-only mode)
    String password = "";               // WiFi network password
    bool autoConnect = true;            // Auto-connect on boot if SSID set
    bool enableAP = false;              // Enable AP alongside STA
    String apSSID = "";                 // AP SSID (auto-generated if empty)
    String apPassword = "";             // AP password (open if empty)
    uint32_t reconnectInterval = 5000;  // Delay between connection attempts, in ms (0 keeps the current value)
    uint32_t connectionTimeout = 15000; // How long one attempt may take, in ms (0 keeps the current value)
    uint32_t rescueAPDelay = 0;         // Rescue AP (ESP32 only): open the AP after this long disconnected, in ms; 0 = off
};
```

**Behavior rules:**
- If `ssid` is empty, the device starts in AP-only mode regardless of `enableAP`.
- If `ssid` is set, STA mode is used, with AP enabled only when `enableAP = true`.

---

## WifiComponent

**Namespace:** `DomoticsCore::Components`
**Inherits:** `IComponent`, `INetworkProvider`
**Header:** `DomoticsCore/Wifi.h`

### Constructor

```cpp
WifiComponent(const String& initialSsid = "", const String& initialPassword = "")
```

- `initialSsid`: Target WiFi network name. If empty, the component starts in AP-only mode.
- `initialPassword`: WiFi network password.

**Internal defaults:**
- `reconnectTimer`: 5000 ms
- `statusTimer`: 30000 ms
- `connectionTimer`: 100 ms polling interval
- `staFallbackTimer_`: 30000 ms (disabled at start)
- `rebootTimer_`: 1500 ms (disabled at start)

Sets `metadata.name = "Wifi"`, `metadata.version = "1.8.2"`.

### Lifecycle Methods

#### `begin() -> ComponentStatus`

Initializes the WiFi subsystem:
1. **No STA credentials with pre-configured AP**: Starts AP-only mode with the configured AP SSID, emits `EVENT_AP_ENABLED` and `EVENT_NETWORK_READY`.
2. **No STA credentials (no pre-configured AP)**: Calls `connectToWifi()` which auto-generates an AP SSID from the MAC address (e.g., `DomoticsCore-A1B2C3`).
3. **STA credentials provided**: Sets Station mode, disables auto-reconnect, and begins a non-blocking connection attempt.

#### `afterAllComponentsReady()`

Checks for pending mode updates (`pendingModeUpdate_`). Mode changes are deferred to `loop()` to ensure all component setup (callbacks, providers) is complete before executing WiFi SDK calls.

#### `loop()`

The main event processing method, called every iteration. Handles (in order):
1. **Pending reboot**: Executes deferred reboot for STA mode switch on low-heap devices.
2. **Deferred mode update**: Executes `updateWifiMode()` after HTTP response is sent and TCP buffers freed.
3. **Deferred config save**: Writes NVS configuration deferred from HTTP handlers to avoid OOM.
4. **STA fallback timer**: Monitors STA connection attempts during AP-to-STA transitions. On success, restarts AP if heap permits. On timeout, restores AP-only mode and saves config with `autoConnect=false`.
5. **Async scan polling**: Checks for completed scan results without blocking.
6. **AP-mode return**: with no configured SSID there is no connection to manage and `loop()` returns here, skipping the three steps below. The scan poll above runs first, which is why a scan started while provisioning completes.
7. **Connection polling**: Checks connection status for ongoing attempts; handles timeout (15s default).
8. **Reconnection**: Triggers new connection attempt when disconnected and `shouldConnect` is true.
9. **Status logging**: Periodic debug logging of connection state (every 30s).

#### `shutdown() -> ComponentStatus`

Stops connection attempts, releases a scan still in flight (`scanDelete()` and the in-progress flag), calls `HAL::WiFiHAL::disconnectAndOff()`, and returns `Success`.

### Connection Management

| Method | Signature | Description |
|--------|-----------|-------------|
| `isSTAConnected()` | `bool isSTAConnected() const` | True if connected to a WiFi network in STA mode: the core's status, except a connection that had an address and lost it while that status stayed connected (reason 2 on the ESP32, #621), which is a loss |
| `isAPConnected()` | `bool isAPConnected() const` | Alias for `isAPEnabled()` |
| `hasConnectivity()` | `bool hasConnectivity() const` | True if STA connected OR AP enabled |
| `isConnected()` | `bool isConnected() const override` | INetworkProvider impl -- returns `hasConnectivity()` |
| `disconnect()` | `void disconnect()` | Manually disconnect from WiFi |
| `reconnect()` | `void reconnect()` | Request reconnection (non-blocking) |
| `isConnectionInProgress()` | `bool isConnectionInProgress() const` | True if a connection attempt is active |
| `lastAttemptUsed()` | `bool lastAttemptUsed(const String& ssid, const String& password) const` | True if the last station attempt the component started used this name and password. A station can report connected with no attempt on its current settings (still on the network it was on when they changed) |
| `enableWifi()` | `bool enableWifi(bool enable = true)` | Enable or disable STA mode, calls `updateWifiMode()` |

### AP Management

| Method | Signature | Description |
|--------|-----------|-------------|
| `enableAP()` | `bool enableAP(const String& apSSID, const String& apPassword = "", bool enable = true)` | Enable AP with given SSID/password |
| `disableAP()` | `bool disableAP()` | Disable AP mode |
| `isAPEnabled()` | `bool isAPEnabled() const` | True if AP mode is enabled (internal flag) |
| `isAPMode()` | `bool isAPMode() const` | True if HAL reports AP or STA+AP mode |
| `isSTAAPMode()` | `bool isSTAAPMode() const` | True if HAL reports STA+AP mode |
| `getAPSSID()` | `String getAPSSID() const` | Returns configured AP SSID |
| `getAPInfo()` | `String getAPInfo() const` | Returns JSON with AP details (active, ssid, ip, clients) |

### Scanning

| Method | Signature | Description |
|--------|-----------|-------------|
| `scanNetworks()` | `bool scanNetworks(std::vector<String>& networks)` | Synchronous scan, fills vector with "SSID (RSSI dBm)" strings, then releases the SDK's result list: read the vector, not `HAL::WiFiHAL::getScannedSSID()`, afterwards |
| `startScanAsync()` | `bool startScanAsync()` | Start non-blocking scan (returns immediately); `false` when one is already running |
| `getLastScanSummary()` | `String getLastScanSummary() const` | Returns last scan results as comma-separated string |

### Status and Information

| Method | Signature | Description |
|--------|-----------|-------------|
| `getLocalIP()` | `String getLocalIP() const override` | Returns STA IP in STA/STA+AP mode, AP IP in AP-only mode |
| `getSSID()` | `String getSSID() const` | Returns connected SSID (STA) or AP SSID (AP mode) |
| `getConfiguredSSID()` | `String getConfiguredSSID() const` | Returns the configured target SSID (not necessarily connected) |
| `getRSSI()` | `int32_t getRSSI() const` | Signal strength in dBm |
| `getMacAddress()` | `String getMacAddress() const` | MAC address |
| `getNetworkType()` | `String getNetworkType() const override` | Returns `"Wifi"` |
| `getConnectionStatus()` | `String getConnectionStatus() const override` | Human-readable status string |
| `getNetworkInfo()` | `String getNetworkInfo() const override` | JSON with full network details |
| `getDetailedStatus()` | `String getDetailedStatus() const` | Multi-line status string with IP, SSID, RSSI, MAC |
| `isWifiEnabled()` | `bool isWifiEnabled() const` | True if STA mode is enabled |

### Configuration

| Method | Signature | Description |
|--------|-----------|-------------|
| `getConfig()` | `WifiConfig getConfig() const` | Returns current config constructed from internal state |
| `setConfig()` | `void setConfig(const WifiConfig& cfg)` | Applies new config, syncs `wifiEnabled` with `autoConnect`, schedules deferred mode update |
| `setCredentials()` | `void setCredentials(const String& ssid, const String& password, bool reconnectNow = true)` | Update STA credentials and optionally reconnect |
| `setSTACredentials()` | `void setSTACredentials(const String& ssid, const String& password, bool enable)` | Lightweight credential setter avoiding WifiConfig allocation |
| `setSTAEnabled()` | `void setSTAEnabled(bool enable)` | Lightweight STA switch: flips the enable flags, keeps the configured SSID and password |
| `setConfigSaveCallback()` | `void setConfigSaveCallback(std::function<void(const WifiConfig&)> callback)` | Set persistence callback (used by SystemWebUISetup) |

### Deferred Operations

These methods schedule work for the next `loop()` iteration, after HTTP responses are sent and TCP buffers freed:

| Method | Description |
|--------|-------------|
| `scheduleUpdateWifiMode()` | Schedules `updateWifiMode()` for next loop |
| `scheduleConfigSave()` | Schedules NVS config write for next loop |

**Rationale:** On ESP8266, executing WiFi SDK calls or NVS writes during HTTP handlers can cause OOM crashes due to combined heap usage of TCP buffers + WiFi stack + NVS. Deferring to `loop()` ensures these buffers are freed first.

---

## INetworkProvider Interface

**Namespace:** `DomoticsCore::Components`
**Header:** `DomoticsCore/INetworkProvider.h`

Abstract interface allowing components (MQTT, WebUI, etc.) to depend on network connectivity without tight coupling to WiFi specifically.

| Method | Type | Description |
|--------|------|-------------|
| `isConnected()` | pure virtual | True if network is available |
| `getLocalIP()` | pure virtual | IP address as string |
| `getNetworkType()` | pure virtual | Type identifier (e.g., "WiFi", "Ethernet") |
| `getConnectionStatus()` | pure virtual | Human-readable status |
| `getNetworkInfo()` | pure virtual | JSON string with network details |
| `setConnectionCallback()` | virtual (default no-op) | Callback for connection state changes |
| `getSignalStrength()` | virtual (default 0) | Signal strength in dBm |
| `getMacAddress()` | virtual (default "") | MAC address |

`WifiComponent` implements all pure virtual methods and provides actual signal strength and MAC address. The `setConnectionCallback()` and `getSignalStrength()` virtual methods use the default implementations (no-op and 0 respectively); signal strength is available through `getRSSI()` on the component directly.

---

## Connection Modes

### Stale Config Guard

Before entering any mode, `updateWifiMode()` validates that `wifiEnabled = true` with a non-empty SSID. If the SSID is empty (e.g., from a crash that corrupted config), STA is disabled and `shouldConnect` is set to `false` to prevent useless connection attempts.

### STA Mode (Station)

Standard client mode. The device connects to an existing WiFi network.

- Initiated when `wifiEnabled = true` and `apEnabled = false`.
- `updateWifiMode()` stops any running AP, sets HAL mode to `Station`, and begins connection attempts.
- Reconnection is handled automatically by the `reconnectTimer` (5s interval).

### AP Mode (Access Point)

The device creates its own WiFi network.

- Initiated when `wifiEnabled = false` and `apEnabled = true`.
- Skips AP restart if already running with the correct SSID (avoids brief dropout).
- Emits `EVENT_AP_ENABLED` and `EVENT_NETWORK_READY` on success.

### STA+AP Mode (Dual)

Both station and access point run simultaneously.

- Initiated when `wifiEnabled = true` and `apEnabled = true`.
- The behavior depends on available heap and platform:

**High heap (>= 10KB):**
Direct `StationAndAP` mode. AP starts first, then STA begins connecting.

**Constrained heap (3.5-10KB):**
Channel synchronization required (primarily ESP8266). The AP is stopped, STA connects to the router's channel, then the AP is restarted locked to that channel. A 30-second fallback timer monitors the STA attempt. On failure, AP-only mode is restored.

**Low heap (< 3.5KB):**
If AP clients are connected (browser via AP), the component saves config and schedules a reboot. On restart, heap is higher and STA can connect. If no AP clients, the STA-only-with-fallback path is used.

**Critical heap (< 2KB):**
STA is disabled entirely to prevent WiFi SDK crashes. Config is saved with `autoConnect = false`.

---

## Reconnection Logic

The reconnection system is entirely non-blocking, complying with Constitution principle X (Non-Blocking Timer Pattern):

1. **Connection attempt**: `startConnection()` calls `HAL::WiFiHAL::connect()` and sets `isConnecting = true`.
2. **Polling**: `loop()` polls `isSTAConnected()` every 100 ms via `connectionTimer`. The ESP32 core can leave its status at connected after a disconnection with reason 2 ("authentication expired") while the address becomes 0.0.0.0: `loop()` follows the address while the status says connected, and a connection that lost it counts as lost, so the retry below and the rescue access point's count start at once. `startConnection()` then calls `HAL::WiFiHAL::disconnect()` before `connect()`, since the core's `begin()` does nothing on a connected status (#621).
3. **Timeout**: If no connection after `connectionTimeout` (15 s by default), status is set to `TimeoutError`. The next attempt starts once `reconnectInterval` has elapsed.
4. **Retry**: When disconnected and `shouldConnect = true`, `reconnectTimer` (5s) triggers a new attempt.
5. **Heap guard**: `startConnection()` defers if free heap < 2500 bytes (WiFi.begin needs ~1.5-2KB).
6. **Rescue access point** (ESP32 only, `rescueAPDelay` > 0): see below.
7. **STA fallback**: During AP-to-STA transitions, a 30-second `staFallbackTimer_` monitors the attempt. On timeout, AP is restored and config saved with `autoConnect = false` to prevent boot loops.

---

## Rescue Access Point

For a device whose network is gone for good (renamed, new password, router replaced): with an SSID configured, `autoConnect` on, `enableAP` off and `rescueAPDelay` above 0, a station disconnected that long without a break, from boot or from the loss, opens the AP set up on the component beside it (`StationAndAP`): `apSSID` (the component's `DomoticsCore-XXXXXX` if empty; System gives the one made from the device name) and `apPassword`. A person nearby joins it from a phone and corrects the settings in the WebUI.

- **Never an open network**: with no `apPassword`, or one under 8 characters, no AP opens and one warning is logged for the outage.
- **Keeps trying**: the station keeps its attempts, spaced while the rescue AP is open, since an attempt moves the radio off the AP's channel: a phone on it can be cut off, and one joining it can be turned away. When the network is not there, the search sweeps every channel for about 2.9 s, at the start of the attempt (seen on an ESP32 and an ESP32-C3, espressif32 8.0.0). So each attempt beside the rescue AP returns to the AP's channel more (`HAL::WiFiHAL::connect()`'s `keepAPHeard`): on an ESP32 with ESP-IDF 5.3 or later, the search goes back to the AP's channel for 150 ms, the most the IDF allows (`esp_wifi_set_scan_parameters()`, `home_chan_dwell_time`; 30 ms by default), between two channels it searches. On an ESP32, a join started during a search then works at the first try more often (joins from another ESP32: 25 of 26 against 2 of 10), but can still be refused; on an ESP32-C3 it is still refused about one time in three (37 of 118); such a search takes about 4.5 s instead of 2.9 s, and the page's network list up to about 7.9 s instead of 5.1 s. The scan parameters in place before the AP opened, the application's own included, come back as the AP closes (`HAL::WiFiHAL::keepAPHeardWhileSearching(false)`), so the scans of a connected station run as before; parameters the application sets while the AP is open are overwritten then. If the radio is busy as the AP closes (it ends during a search), the IDF refuses the change and they come back with the next `connect()` made with no AP open; a search already running when the AP opens keeps its 30 ms; with an older IDF, nothing changes. With nobody on it, an attempt starts at most every 150 s (`RESCUE_SEARCH_PERIOD_MS`, from the start of the last one; the first one about a minute after the AP opens), which makes a refused join rarer: if a phone is refused, try again. A client that joins the AP during a search started with nobody on it ends that search at once (a `disconnect()`), so that its handshake, its address and the page happen on the AP's channel (#555); not once the station is linked to its network (`HAL::WiFiHAL::isLinked()`), its address got or not. The next search starts as soon as nobody is on the AP (with someone on it, one rescue delay after the ended one's start, as below), and a join never ends it, so a client that keeps joining and leaving (a wrong password) ends one search at most before the device is back on a returned network. A search started with someone on the AP, or already running when it opens, is left to run. In return, a network that comes back is joined up to 3 minutes later. With a phone on it, the automatic ones wait one rescue delay at most: one attempt a rescue delay is made all the same, so a phone left joined never keeps the device off its own network once it is back. Settings saved from the page are tried at once, and the AP stays open meanwhile.
- **Closes** when the station connects, with the configured settings or new ones; the next outage counts from zero.
- **Nothing saved**: `enableAP` stays off, `autoConnect` on; a reboot finds the settings as they were. `isRescueAPOpen()` tells whether it is open.
- **Left alone**: a permanent AP (`enableAP`), and the low-heap STA fallback. Turning `enableAP` on while the rescue AP is open makes it the permanent one.
- **ESP8266**: not available. Below 10 KB of free heap the component stops its AP to connect, which a rescue AP cannot survive; the delay is ignored and the settings card does not show it.

`setRescueAPDelay(ms)` and `getRescueAPDelay()` set and read the delay alone, without a mode update. `setAPCredentials(ssid, password)` holds the AP's name and password with the AP left off, without a mode update either. System stores the delay as `wifi_rescue`.

---

## Async Scanning

Non-blocking network scanning avoids watchdog resets on ESP8266:

1. Call `startScanAsync()` -- issues `HAL::WiFiHAL::scanNetworks(true)` and sets `scanInProgress = true`. It returns `false` if a scan is already running (the SDK holds a single result set), or if the SDK refuses to start it, in which case the summary reads `Scan failed` at once. The blocking `scanNetworks(vector)` is refused while an async scan runs.
2. `loop()` polls `HAL::WiFiHAL::scanComplete()`, before the AP-mode return so the poll also runs with no configured SSID:
   - Returns `-2` on failure.
   - Returns `-1` while in progress.
   - Returns `>= 0` with network count when done.
   - On `-2` the summary reads `Scan failed` and the result list is released, so a result landing later is not kept.
   - On ESP32 the Arduino core (2.0.17) reports `-2` after 6 s, but with an AP running the SDK needs 6-8 s and still delivers; the ESP32 HAL reads that `-2` as `-1` until 15 s after the start (`WifiScanDeadline.h`). A scan that really fails is therefore reported at 15 s.
   - A scan still at `-1` 20 s after it started is given up the same way: the guard for a platform whose SDK never answers.
3. Results (up to 10 networks) are formatted as comma-separated "SSID (RSSI dBm)" and stored in `lastScanSummary_`. A scan that completes with no networks stores `No networks found`, so an empty summary means only that no scan has run.
4. Retrieve results with `getLastScanSummary()`.

A synchronous `scanNetworks(vector)` method is also available but should be avoided on ESP8266 due to blocking concerns.

---

## Credential Management

Credentials can be changed at runtime through multiple methods:

- **`setCredentials(ssid, password, reconnectNow)`**: Updates credentials and optionally triggers immediate reconnection. Resets the reconnect timer.
- **`setSTACredentials(ssid, password, enable)`**: Lightweight alternative that avoids constructing a `WifiConfig` object (which allocates 6+ Strings). Preferred in low-heap paths such as HTTP handlers.
- **`setSTAEnabled(enable)`**: Switches STA on or off without touching the configured SSID and password, so a switch-off then switch-on keeps the saved credentials.
- **`setConfig(cfg)`**: Full configuration update. Schedules a deferred mode update via `pendingModeUpdate_`.
- **`saveSTASettings(ssid, password)`**: Sets the station's network as one save of the WiFi page holds it: the name, and the password typed (`nullptr` when none was: the same name keeps its password, a new name is an open network). The next `loop()` (the one after, when the save changed a tick: its mode update first) saves the configuration; when the station is wanted, the first `loop()` 1 s after the save (`STA_SETTINGS_ANSWER_MS`), once the page's answer to the save has left on the network the device is on, leaves that network and tries the one set; with the rescue AP open, the AP stays open beside the attempt and closes once the network answers. With the station off the settings are saved and not tried. Nothing waits for a field that may follow: a later save replaces it whole. `isSTASettingsApplyPending()` is true until the `loop()` that tries it.

All methods update internal state; actual mode changes are applied via `updateWifiMode()`.

---

## AP Auto-SSID Generation

When no SSID is configured and no AP SSID has been pre-set:

1. The MAC address is read via `HAL::WiFiHAL::getMacAddress()`.
2. Colons are stripped.
3. The last 6 hex characters are appended to `"DomoticsCore-"`.
4. Result: `DomoticsCore-A1B2C3` (unique per device).

When the System component pre-configures the AP (e.g., device name-based SSID), that value is used instead.

---

## WifiEvents

**Namespace:** `DomoticsCore::WifiEvents`
**Header:** `DomoticsCore/WifiEvents.h`

| Event | Topic String | Payload | Description |
|-------|-------------|---------|-------------|
| `EVENT_STA_CONNECTED` | `"wifi/sta/connected"` | `bool` | Emitted when STA connects (`true`) or fails (`false`) |
| `EVENT_AP_ENABLED` | `"wifi/ap/enabled"` | `bool` | Emitted when AP is enabled or disabled |
| `EVENT_NETWORK_READY` | `"network/ready"` | `String` (IP) | Emitted when any network becomes available (STA or AP) |

These events are published via the IComponent `emit()` method, following Constitution principle VI (Modular EventBus Architecture).

---

## WifiWebUI Provider

**Namespace:** `DomoticsCore::Components::WebUI`
**Header:** `DomoticsCore/WifiWebUI.h`
**Inherits:** `CachingWebUIProvider`

Optional WebUI integration providing browser-based WiFi configuration.

### WebUI Contexts

| Context ID | Location | Description |
|-----------|----------|-------------|
| `wifi_status` | Status Badge (Header) | Network status badge with icon and tooltip, polls every 2s |
| `wifi_component` | Component Detail | Mode, connected network, and IP address card, polls every 2s |
| `wifi_settings` | Settings | Unified STA/AP configuration card with toggle, SSID, password, polls every 5s |
| `wifi_scan` | Settings (always interactive) | Scan button and the last scan summary, polls every 3s. Always interactive because a locked settings card cannot be clicked and receives no update while it is being edited |

### Settings Fields

| Field | Type | Description |
|-------|------|-------------|
| `wifi_enabled` | Boolean | Enable/disable STA connection |
| `ssid` | Text | Target network SSID |
| `sta_password` | Password | Network password (never echoed back) |
| `ap_enabled` | Boolean | Enable/disable access point |
| `ap_ssid` | Text | Access point name |
| `rescue_delay` | Number | Rescue AP delay in minutes, 0 = off, up to 1440 (ESP32 only) |

The `wifi_scan` card carries two more:

| Field | Type | Description |
|-------|------|-------------|
| `scan_networks` | Button | Starts an asynchronous scan |
| `scan_result` | Display | The component's last scan summary, `No networks found` for a scan that found none, or `No scan yet` before the first scan |

### Change Tracking

`WifiWebUI` uses `LazyState<T>` helpers for efficient delta detection. Only changed contexts are pushed to the browser, minimizing bandwidth on constrained devices. Tracked states:

- `wifiStatusState` (bool): STA or AP active (for `wifi_status` badge)
- `apStatusState` (bool): AP active (separate badge tracker)
- `staComponentState` (struct): connected, ssid, ip (for `wifi_component` card)
- `staSettingsState` (struct): enabled, ssid (for `wifi_settings` STA section)
- `apSettingsState` (struct): enabled, ssid (for `wifi_settings` AP section)
- `scanSummaryState` (String): the component's scan summary (for `wifi_scan`)

### Additional Methods

| Method | Signature | Description |
|--------|-----------|-------------|
| `getWebUIName()` | `String getWebUIName() const override` | Returns `wifi->metadata.name` (or `"Wifi"` if null) |
| `getWebUIVersion()` | `String getWebUIVersion() const override` | Returns `wifi->metadata.version` (or an empty `String` if null) |
| `setConfigSaveCallback()` | `void setConfigSaveCallback(std::function<void(const WifiConfig&)>)` | Optional callback for unified config persistence |

### Pending State

The network name and password are not held by `WifiWebUI`: each is set on the component as it comes, and the card shows the network the component is set to. The page keeps:

| Field | Type | Description |
|-------|------|-------------|
| `pendingApSsid` | String | AP SSID typed while AP is disabled, applied on next AP enable |

### POST Handling

All settings changes go through `handleWebUIRequest()` with `contextId = "wifi_settings"`, `"wifi_scan"` or the legacy `"wifi_sta_settings"`, and `method = "POST"`. `wifi_scan` accepts `scan_networks` and refuses every other field: a card answers for what it declares.

The settings card is declared `withSaveTogether()`: the page sends one Save of the card as one request, field `save`, its value a JSON object of the fields the person changed (`{"ssid":"Cafe","sta_password":"cafe-pass","ap_enabled":true}`). Every field is checked first: a refusal takes nothing of the save, and its answer names the field in cause (`"field":"ssid"`). Then each is taken, the name and the password together. The network's name or password posted alone (`field=ssid`, `value=Cafe`), as a page opened before this version or a script sends it, is half a save: it is refused, its answer naming the field and asking to reload the page, and nothing of it is tried nor stored. Such a client sends the ticks of its save after the name and password: once a name or password alone was refused, every field it posts alone is refused too, the same way, until a whole `save` request comes or the device restarts, so a tick never closes the access point or turns the station on without the network it went with. Otherwise any other field posted alone (`field=wifi_enabled`, `value=false`) is a save of that one field. Key behaviors:

- **ssid**: Taken with the save's password through `saveSTASettings()`: stored at the next `loop()` and tried 1 s after the save, once its answer has left, with or without the "Connect to Network" tick. With no password in the save, a new name is an open network (the old network's password does not follow it) and the same name keeps its password. An empty name is refused with `SSID required`, the whole save with it: nothing is tried nor stored, and the device keeps its network and its password.
- **sta_password**: Taken with the save's name, or the name set when the save holds none, through `saveSTASettings()`. Only its length is logged; it is never sent back.
- **wifi_enabled = true**: Validates the save's name, or the name set, is not empty, schedules deferred mode update and config save, and calls `setSTAEnabled(true)`: the network of the same save is already set.
- **wifi_enabled = false**: Disables STA via `setSTAEnabled(false)`; the saved SSID and password are kept. A name or password saved in the same save is stored and not tried.
- **ap_enabled toggle**: Uses full Get/Override/Set pattern on `WifiConfig`; switched off, the station takes over its configured network.
- **rescue_delay**: Minutes, 0 to 1440, set with `setRescueAPDelay()` and saved; anything else is refused with `Invalid delay`. A delay above 0 without an AP password of 8 characters or more is refused too, its error saying the rescue AP cannot open and why.
- **wifi_enabled = true, or a name or password saved, while the rescue AP is open**: the AP stays open and the station tries the settings at once; the AP closes when the network answers.
- **ap_ssid change**: Applied immediately if AP is running (Get/Override/Set pattern); stored as `pendingApSsid` if AP is disabled.
- **scan_networks**: Triggers `startScanAsync()`; answers `Scan already running` when one is in flight, `Scan did not start` when the SDK refused it. The result is read back from the component by `getWebUIData("wifi_scan")`, which answers `No scan yet` until the first scan.

---

## WiFi HAL

**Namespace:** `DomoticsCore::HAL::WiFiHAL`
**Header:** `DomoticsCore/Wifi_HAL.h`

The HAL provides a unified WiFi interface. The routing header includes the correct platform implementation at compile time.

### HAL Enums

```cpp
enum class Status { Disconnected, Connecting, Connected, ConnectionFailed, NotSupported };
enum class Mode   { Off, Station, AccessPoint, StationAndAP };
```

### HAL Functions

| Function | Signature | Description |
|----------|-----------|-------------|
| `init()` | `void init()` | Platform-specific initialization |
| `isSupported()` | `bool isSupported()` | True if platform has WiFi hardware |
| `setMode()` | `void setMode(Mode mode)` | Set WiFi operating mode |
| `connect()` | `void connect(const char* ssid, const char* password = nullptr, bool keepAPHeard = false)` | Begin STA connection; `keepAPHeard`: an AP is open beside it, the search goes back to its channel for 150 ms between channels (ESP32, ESP-IDF 5.3 on): fewer refused joins, not none |
| `keepAPHeardWhileSearching()` | `void keepAPHeardWhileSearching(bool on)` | `connect()`'s `keepAPHeard` without a connect; false brings back the scan parameters in place before (WifiComponent calls it as the rescue AP closes) |
| `disconnect()` | `void disconnect()` | Disconnect STA |
| `startAP()` | `bool startAP(const char* ssid, const char* password)` | Start access point |
| `stopAP()` | `void stopAP()` | Stop access point |
| `getStatus()` | `Status getStatus()` | Get WiFi status enum |
| `isConnected()` | `bool isConnected()` | True if STA connected |
| `isLinked()` | `bool isLinked()` | True if STA associated with its network, its address got or not (ESP32: `esp_wifi_sta_get_ap_info()`; ESP8266: as `isConnected()`) |
| `getLocalIP()` | `String getLocalIP()` | STA IP address |
| `getAPIP()` | `String getAPIP()` | AP IP address |
| `getSSID()` | `String getSSID()` | Connected network SSID |
| `getRSSI()` | `int32_t getRSSI()` | Signal strength in dBm |
| `getMacAddress()` | `String getMacAddress()` | Device MAC address |
| `setHostname()` | `void setHostname(const char* hostname)` | Set network hostname |
| `setAutoReconnect()` | `void setAutoReconnect(bool enabled)` | Enable/disable SDK auto-reconnect |
| `scanNetworks()` | `int16_t scanNetworks(bool async)` | Scan for networks (sync or async) |
| `scanComplete()` | `int16_t scanComplete()` | Poll async scan result (-1 = in progress, -2 = failed, >= 0 = count) |
| `scanDelete()` | `void scanDelete()` | Free scan results memory |
| `getScannedSSID()` | `String getScannedSSID(uint8_t index)` | SSID at scan index |
| `getScannedRSSI()` | `int32_t getScannedRSSI(uint8_t index)` | RSSI at scan index |
| `getMode()` | `Mode getMode()` | Current operating mode |
| `getAPSSID()` | `String getAPSSID()` | Running AP SSID |
| `getAPStationCount()` | `uint8_t getAPStationCount()` | Number of connected AP clients |
| `disconnectAndOff()` | `void disconnectAndOff()` | Disconnect and turn off WiFi radio |
| `getRawStatus()` | `uint8_t getRawStatus()` | Raw SDK status code |

### Platform Implementations

| File | Platform | Notes |
|------|----------|-------|
| `Wifi_ESP32.h` | ESP32 | Uses `WiFi.h` (ESP-IDF). Exposes `NetworkClient` and `SecureNetworkClient` (WiFiClientSecure). |
| `Wifi_ESP8266.h` | ESP8266 | Uses `ESP8266WiFi.h`. Calls `WiFi.persistent(false)` and `WiFi.setAutoConnect(false)` in `init()` to prevent SDK auto-restore (saves ~4KB heap). Exposes `SecureNetworkClient` as `BearSSL::WiFiClientSecure`. |
| `Wifi_Stub.h` | Native/Tests | No-op implementations. `isConnected()` returns a controllable `stubbedConnected` flag. `startAP()` returns false. |

---

## Platform Differences

### ESP32

- **One radio, shared**: the AP and the station run together, on one channel. Once the station is connected, the AP moves to its network's channel; while the station searches, the AP goes unheard for a few seconds. Beside the rescue AP, with ESP-IDF 5.3 or later (`espressif32@8.0.0`), a search returns to the AP's channel for 150 ms (30 ms before) between two channels: on an ESP32, a join started during a search works at the first try more often (joins from another ESP32: 25 of 26 against 2 of 10), but can still be refused: try again. On an ESP32-C3 it is still refused about one time in three (37 of 118), one between two searches is not: so while the rescue AP is open with nobody on it, the device searches 150 s apart (the first one about a minute after the AP opens), and a network that comes back is found within 3 minutes. Such a search takes about 4.5 s instead of 2.9 s; the page's network list, up to about 7.9 s instead of 5.1 s. A client that joins the rescue AP during a search started with nobody on it, before the station is linked to its network, ends that search at once, so the rest of its join happens on the AP's channel. The next search starts as soon as nobody is on the AP (one rescue delay after the ended one while someone stays), and a join never ends it: a client that keeps joining and leaving does not keep the device off its network.
- `updateWifiMode()` directly sets `StationAndAP` mode without needing to stop/restart the AP.
- Higher heap availability (320KB RAM) means the constrained-heap paths are rarely triggered.
- `WiFi.setHostname()` is the hostname API.

### ESP8266

- **Single radio**: AP and STA share one radio and MUST use the same channel.
- **Channel sync caveat**: If the target router is on a different channel than the running AP, the STA connection fails silently with `WL_IDLE_STATUS`. The component works around this by:
  1. Stopping the AP.
  2. Connecting STA (which tunes the radio to the router's channel).
  3. Restarting the AP locked to that channel.
- **Heap pressure**: AP+STA consumes ~2.5KB additional heap. With ~80KB total RAM (often ~3KB free in FullStack firmware), the component may skip AP restart if heap drops below 6.5KB.
- **SDK auto-connect disabled**: `WiFi.persistent(false)`, `WiFi.setAutoConnect(false)`, and `WiFi.setAutoReconnect(false)` are called in `init()` to prevent the SDK from auto-restoring stale STA state (saves ~4KB heap).
- **Config save deferral**: NVS writes from HTTP handlers are deferred to `loop()` via `scheduleConfigSave()`.
- **Reboot-to-STA**: When heap is too low for live STA switching (browser connected via AP), the component saves config and reboots after 1.5s delay.
- `WiFi.hostname()` is the hostname API (differs from ESP32).

### Stub (Native Tests)

- All functions are no-ops.
- `isConnected()` returns the `stubbedConnected` flag, controllable via `setConnectedForTest(bool)`; `isLinked()` returns it or the `stubbedLinked` flag, set by `setLinkedForTest(bool)`.
- `startAP()` always returns `false`.
- Defines the `WL_*` raw status constants `getConnectionStatus()` switches on, in the ESP32 core 3 numbering (`WL_DISCONNECTED = 6`, `WL_STOPPED = 254`, which reads `Stopped`; core 2 has no `WL_STOPPED`); built with `-DDOMOTICS_WIFI_STUB_ESP8266_STATUS`, in the ESP8266 core 3.1.2 one (`WL_WRONG_PASSWORD = 6`, `WL_DISCONNECTED = 7`). `getRawStatus()` returns what `setRawStatusForTest(uint8_t)` set.
- Used for unit testing the component logic without hardware.

---

## WiFiServer HAL

**Header:** `DomoticsCore/WiFiServer_HAL.h`

Provides platform-independent `WiFiServer`, `WiFiClient`, and `IPAddress` types for TCP server operations. Whether a socket can be opened yet is asked of `HAL::canOpenServer()`, which the Core platform HAL supplies (see the Core reference):

| File | Platform | Implementation |
|------|----------|---------------|
| `WiFiServer_ESP32.h` | ESP32 | Type aliases to `::WiFiServer`, `::WiFiClient`, `::IPAddress` |
| `WiFiServer_ESP8266.h` | ESP8266 | Type aliases to `::WiFiServer`, `::WiFiClient`, `::IPAddress` |
| `WiFiServer_Stub.h` | Native | Full stub implementations with test helpers (`simulateClient()`, `simulateIncomingData()`, `setWriteFailsForTest()` to make every write return 0, `failedWritesForTest()` to count them) |
| `IPAddress_Stub.h` | Native | Stub IP address class for native tests |

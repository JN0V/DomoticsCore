<!-- workline
sources: [DomoticsCore-OTA/include/DomoticsCore/OTA.h, DomoticsCore-OTA/include/DomoticsCore/OTAEvents.h, DomoticsCore-OTA/include/DomoticsCore/OTAWebUI.h, DomoticsCore-OTA/include/DomoticsCore/Update_ESP32.h, DomoticsCore-OTA/include/DomoticsCore/Update_ESP8266.h, DomoticsCore-OTA/include/DomoticsCore/Update_HAL.h, DomoticsCore-OTA/include/DomoticsCore/Update_Stub.h, DomoticsCore-OTA/src/OTA.cpp, DomoticsCore-OTA/test/test_ota_esp32/test_ota_esp32.cpp, DomoticsCore-OTA/test/test_ota_esp8266/test_ota_esp8266.cpp]
checked: f815f62
judged: 89befda
verified: agent:documentalist
-->
# DomoticsCore-OTA -- Technical Reference

> **All development MUST comply with the [DomoticsCore Constitution](../../../.specify/memory/constitution.md).**

This document provides the complete API surface, configuration options, state machine, event system, WebUI provider, and REST endpoint details for the DomoticsCore-OTA component.

---

## Table of Contents

1. [OTAConfig Struct](#otaconfig-struct)
2. [OTAComponent Class](#otacomponent-class)
3. [State Machine](#state-machine)
4. [Update Sources](#update-sources)
5. [Transport Providers](#transport-providers)
6. [TLS and Certificate Configuration](#tls-and-certificate-configuration)
7. [Progress Tracking](#progress-tracking)
8. [Version Management](#version-management)
9. [Manual Upload API](#manual-upload-api)
10. [Event System (OTAEvents)](#event-system-otaevents)
11. [OTAWebUI Provider](#otawebui-provider)
12. [REST Endpoints](#rest-endpoints)
13. [Update HAL](#update-hal)
14. [Internal Helpers (Private)](#internal-helpers-private)
15. [Known Issues and Warnings](#known-issues-and-warnings)

---

## OTAConfig Struct

Defined in `DomoticsCore/OTA.h` within `DomoticsCore::Components`.

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `updateUrl` | `String` | `""` | Direct firmware binary URL. Used when no manifest is configured. |
| `manifestUrl` | `String` | `""` | Optional JSON manifest endpoint providing version, URL, SHA-256, and signature. |
| `firmwareVersion` | `String` | `""` | Version of the running firmware, the one a manifest's `version` is compared with (a leading `v` or `V` skipped on either side). Left empty, a periodic check of a manifest carrying a version downloads nothing and reports `"Firmware version not set"`. The System composition fills it from `SystemConfig::firmwareVersion`. |
| `checkIntervalMs` | `uint32_t` | `3600000` | Automatic periodic check interval in milliseconds. Set to `0` to disable periodic checks. Counted from `begin()`, and from the `setConfig()` that changes it. |
| `allowDowngrades` | `bool` | `false` | When `true`, permit installing firmware with a lower semantic version. |
| `autoReboot` | `bool` | `true` | When `true`, reboot automatically 2 seconds after a successful update. |
| `maxDownloadSize` | `size_t` | `0` | Ceiling on an incoming firmware image, in bytes. `0` means unlimited. Applies to **downloads and uploads alike** since SEC-8, and is checked twice on each: once against the size the sender announces, and again against the bytes that actually arrive — the announced figure is one the sender chose, and on an upload it is optional. On the upload path the announced-size refusal lands before flash is erased. |
| `enableWebUIUpload` | `bool` | `true` | When `true`, expose manual firmware upload routes and WebUI file-upload controls. |
| `requireUploadHash` | `bool` | `false` | When `true`, refuse any upload that arrives without an expected SHA-256 (SEC-7). The refusal happens before a flash sector is erased. Note this also rejects the built-in `/ota/upload` browser form, which cannot send one — see below. |
| `requireDownloadHash` | `bool` | `false` | When `true`, refuse a URL install that carries no expected SHA-256: `triggerUpdateFromUrl()` without a digest returns `false`, and a manifest without a `sha256` field ends in `Error` with `Firmware hash required`. Both refusals land before an update is opened. |
| `uploadIdleTimeoutSec` | `uint16_t` | `30` | Seconds of client silence after which an in-progress upload is dropped and aborted (BUG-37). ESPAsyncWebServer's own limit is 3 s for the whole body, which a client in TCP retransmission backoff exceeds on an ordinary WiFi link; this replaces it once the first body chunk has reached the handler and the upload's CSRF and auth gates have passed — the request line, headers and first chunk are still under the server's 3 s. Read at that first chunk, so a `setConfig()` during an upload applies to the next one. `0` disables the limit, and a client that vanishes without a reset then leaves the update open until the next reboot — the lock BUG-35 removed. |

### Runtime Configuration Update

Configuration can be modified at runtime using the get/set pattern:

```cpp
OTAConfig cfg = ota->getConfig();
cfg.updateUrl = "https://new-server.example.com/firmware.bin";
cfg.autoReboot = false;
ota->setConfig(cfg);
```

---

## OTAComponent Class

Defined in `DomoticsCore/OTA.h`. Namespace: `DomoticsCore::Components`.

Inherits from `IComponent`. Type key: `"ota"`. Metadata name: `"OTA"`, version: `"1.11.2"`.

### Constructor

```cpp
OTAComponent(const OTAConfig& cfg = OTAConfig());
```

Creates the component with the given configuration. Default-constructed `OTAConfig` has no URLs configured, so the component starts idle until URLs are provided via `setConfig()` or the WebUI.

### IComponent Lifecycle

| Method | Returns | Description |
|--------|---------|-------------|
| `begin()` | `ComponentStatus` | Initializes internal state, resets timers and upload session. Returns `ComponentStatus::Success`. |
| `loop()` | `void` | Processes pending URL updates, pending manifest checks, periodic auto-checks, and auto-reboot countdown. |
| `shutdown()` | `ComponentStatus` | Aborts any active upload session and resets state to `Idle`. |
| `getTypeKey()` | `const char*` | Returns `"ota"`. |

### Control Methods

#### `triggerImmediateCheck`

```cpp
bool triggerImmediateCheck(bool force = false);
```

Schedules a manifest/URL check to execute on the next `loop()` iteration. When `force` is `true`, the check proceeds even if the manifest version indicates the firmware is already up to date. With no manifest, once a firmware installed with `autoReboot` off waits a manual reboot, a check, forced or not, downloads and writes nothing until the restart; once one from `updateUrl` waits because its install record could not be kept, a check writes only a firmware other than the one waiting (see Direct URL Update).

Returns `true` (always succeeds in scheduling).

#### `triggerUpdateFromUrl`

```cpp
bool triggerUpdateFromUrl(const String& url, bool force = false);
bool triggerUpdateFromUrl(const String& url, const String& expectedSha256, bool force = false);
bool triggerUpdateFromUrl(const String& url, const char* expectedSha256, bool force = false);
```

Schedules a firmware download-and-install from the given URL on the next `loop()` iteration. When `force` is `true`, version and downgrade checks are skipped.

With `expectedSha256` (hex, case-insensitive), the downloaded image is hashed as it arrives and discarded before the commit if it does not match (`SHA256 mismatch`) or if the hash could not be computed, an ESP32 short of memory for it (`SHA256 could not be computed`). Without one it is installed unverified, unless `requireDownloadHash` is set. The `const char*` overload exists so that a string literal reaches the digest rather than converting to `force`.

Returns `false` if `url` is empty, or if `requireDownloadHash` is set and no digest is given (`getLastError()` then reads `Firmware hash required`).

### State Accessors

| Method | Return Type | Description |
|--------|-------------|-------------|
| `isIdle()` | `bool` | `true` when state is `Idle` or `Error`. |
| `isBusy()` | `bool` | `true` when state is `Checking`, `Downloading`, or `Applying`. (Note: `Applying` is checked in the code but never entered at runtime -- see C15 warning in State Machine section.) |
| `getState()` | `State` | Current state machine value. |
| `getProgress()` | `float` | Download/upload progress as a percentage (0.0 -- 100.0). |
| `getDownloadedBytes()` | `size_t` | Bytes written to flash so far. |
| `getTotalBytes()` | `size_t` | **While a transfer runs**, the size that was announced — `Content-Length` on a download, the multipart body on an upload — or 0 if none was. **Once it finishes**, on both paths, the bytes actually counted. SEC-9 and TEST-8: an announced size is a number the other end chose, and on the browser path it is the whole multipart body, ~220 bytes larger than the firmware. It survives only as `ota/progress`'s denominator, where it is the only figure there is; `ota/end` and `ota/completed` report what arrived. |
| `getLastResult()` | `const String&` | Human-readable status message (e.g., `"Idle"`, `"Uploading firmware"`, `"Update complete - rebooting in 2s"`). |
| `getLastError()` | `const String&` | Last error message, or empty if no error. |
| `getLastVersion()` | `const String&` | Last firmware version seen in a manifest response. |
| `getConfig()` | `const OTAConfig&` | Current configuration (const reference). |

---

## State Machine

The `OTAComponent::State` enum defines the following states:

```
Idle --> Checking --> Downloading --> RebootPending (or Idle)
  ^                       |
  |                       v
  +<----- Error <---------+
```

> **Note (C15)**: The `Applying` state exists in the enum but is never entered in the current implementation. The actual flow goes directly from `Downloading` to `RebootPending` (if `autoReboot` is true) or `Idle` (if `autoReboot` is false) when the update completes via `finalizeUpdateOperation()`.

| State | Description |
|-------|-------------|
| `Idle` | No update in progress. Ready for new checks or uploads. |
| `Checking` | Fetching the manifest endpoint and evaluating version information. |
| `Downloading` | Firmware binary is being downloaded (remote) or uploaded (manual). |
| `Applying` | Firmware data has been received; HAL is finalizing the flash write. **Warning (C15): this state is defined in the `State` enum and referenced by `isBusy()` and `stateToString()`, but `transition(State::Applying, ...)` is never called in the current implementation. The code transitions directly from `Downloading` to `RebootPending` or `Idle` via `finalizeUpdateOperation()`. The state is retained in the enum for forward compatibility but is not entered at runtime.** |
| `RebootPending` | Update applied successfully. If `autoReboot` is `true`, the device reboots after a 2-second grace period. |
| `Error` | Something went wrong. `getLastError()` contains the reason. The component returns to accepting new operations. |

---

## Partition Requirements (ESP32)

OTA needs **two application slots**. It writes the new firmware into the one that
is not running, then points the bootloader at it. With a single slot there is
nowhere to write.

A single-slot table does not fail politely. `esp_ota_get_next_update_partition()`
returns **the running partition** rather than `NULL` — there is no other OTA slot
to cycle to — so `Update` tries to erase the code it is executing from, and
ESP-IDF calls `abort()` inside `spi_flash` with no message. What you see is a
panic and a backtrace several frames deep in flash-driver internals, with nothing
pointing at the partition table.

Several stock tables are single-slot, `huge_app.csv` among them, and some boards
select one by default — the `esp32cam` board does. Check before assuming:

```ini
board_build.partitions = default.csv     ; app0 + app1, 1.25 MB each
; or min_spiffs.csv                      ; app0 + app1, 1.92 MB each
```

The slots must be equal in size; OTA does not dictate what that size is. If you
are close to the ceiling, `min_spiffs.csv` buys the most room while keeping two
slots — see CI-9 in `docs/CODE-ROADMAP.md`.

`DomoticsCore-OTA/test/test_ota_esp32/` asserts this as its first test, so a
misconfigured table reports itself instead of panicking later.

---

## Update Sources

### 1. Manifest-Based Update

When `manifestUrl` is configured, the component fetches JSON from that endpoint:

```json
{
  "version": "1.5.0",
  "url": "https://firmware.example.com/v1.5.0.bin",
  "sha256": "a3f2c8de9b...",
  "signature": "..."
}
```

The internal `ManifestInfo` struct captures `version`, `url`, `sha256`, `signature`, and a `valid` flag. The manifest's version is compared with `OTAConfig::firmwareVersion`, the version the sketch gives for the running firmware, never with the component's `metadata.version` (the library's own release, shown on the Components page). If the manifest version is not newer than `firmwareVersion` (and `allowDowngrades` is `false` and the check is not forced), the component returns to `Idle` with `"No update needed"`. If the manifest carries a version, the check is not forced and `firmwareVersion` is empty, the component downloads nothing and returns to `Idle` with `"Firmware version not set"`.

### 2. Direct URL Update

When only `updateUrl` is configured (no manifest), `performCheck()` uses the URL directly without version comparison. With `autoReboot` on, once the firmware installed from that URL runs (the device restarted onto it), a check that is not forced downloads it without writing and compares it with the running one: while the URL serves that same firmware nothing is written and the device does not restart, and the status says `"No update needed"`; a different firmware at the URL is installed once, by a second download. The component keeps the URL and a fingerprint of the last firmware it installed across the restart (NVS namespace `dc_ota` on ESP32, `/dc_ota_installed.txt` on LittleFS on ESP8266; see `InstallRecord_HAL.h`). On ESP8266 LittleFS is mounted without formatting: a file area never formatted, all erased flash as on a new or erased board, is formatted to keep the record when an install from an address commits (in `loop()`), and one holding anything else is left as it is; the record file is read back after it is written, and one cut short (a full file area) is removed and counted as not kept; a web upload, which commits from the async server's callback where the core forbids `yield()`, never formats it. When the record cannot be kept, a firmware installed from that URL is not followed by a restart by itself, since after it the next check would install the same firmware again: the status says `"Update applied. Reboot to finish: the device cannot keep the record of this install, so it does not restart by itself"`, the `ota/completed` event carries `autoReboot: false`, and later checks, forced or not, download without writing and compare until the restart: the same firmware is not written again, a different one at the URL is installed (and waits the same way); after a person's restart the next check installs it again, once. A check that fails meanwhile (the server down) keeps the restart asked: the state is `Error`, `getLastError()` holds the reason, and the status reads `"Check failed (<reason>). "` followed by the message asking for the restart; the next check compares again, as before it. The record is not tied to the running image: a firmware flashed since over USB, which erases neither NVS nor LittleFS, stays; the periodic checks do not replace it while the URL serves the firmware it last installed, only once it serves another one, or when a person presses "Check for Updates" (a forced check). A forced check, an upload and `triggerUpdateFromUrl()` still install; an upload, an install from another URL, or one with `autoReboot` off makes the next check install the URL's firmware again; a failed download is tried again at the next check. With `autoReboot` off, once a firmware is installed (from that URL, a URL given to `triggerUpdateFromUrl()`, or an upload) and waits a manual reboot, later checks, periodic or asked by hand (`triggerImmediateCheck()`, forced or not, as the WebUI's "Check for Updates" and `POST /api/ota/check` do), download and write nothing more: the status keeps `"Update applied. Reboot to finish."` until the restart, after which checks run as on any start. With a manifest, a check that fails (`"Failed to fetch manifest"`) while an install waits a manual reboot reads `"Check failed (Failed to fetch manifest). Update applied. Reboot to finish."`. A failed download is tried again at the next check; an upload and `triggerUpdateFromUrl()` still install. Such an install replaces the restart message whatever its outcome: if it fails (`"Download failed"`), the next check downloads and installs again, then the checks are quiet until the restart. With a manifest, checks are as before.

### 3. Manual Upload

Browser-based file upload through the WebUI. The upload flow uses `beginUpload()` / `acceptUploadChunk()` / `finalizeUpload()` (see below).

---

## Transport Providers

OTA is network-agnostic. The application must inject HTTP client logic via two callback types:

### ManifestFetcher

```cpp
using ManifestFetcher = std::function<bool(const String& manifestUrl, String& outJson)>;
```

Fetches the manifest JSON from the given URL and writes it into `outJson`. Returns `true` on success.

```cpp
ota->setManifestFetcher([](const String& url, String& outJson) -> bool {
    // Perform HTTP GET on url, write response body to outJson
    return true;
});
```

### Downloader

```cpp
using DownloadCallback = std::function<bool(const uint8_t* data, size_t len)>;
using Downloader = std::function<bool(const String& url, size_t& totalSize, DownloadCallback onChunk)>;
```

Downloads firmware from the given URL. The implementation must set `totalSize` to the content length (or 0 if unknown) and call `onChunk` repeatedly with data buffers. Returns `true` on success.

```cpp
ota->setDownloader([](const String& url, size_t& totalSize,
                      OTAComponent::DownloadCallback onChunk) -> bool {
    // HTTP GET, set totalSize, stream chunks via onChunk
    return true;
});
```

If either provider is not set, the corresponding network features log an error and fail gracefully.

**Watchdog safety**: A download from an address runs inside `loop()`, which the loop watchdog (`loopWatchdogSeconds`, see the System component) guards. The chunk callbacks of `installFromUrl` (install) and `fingerprintFromUrl` (download only to compare with the running firmware) call `HAL::Platform::feedLoopWatchdog()` after each piece that brought bytes, then `HAL::Platform::yield()`: a slow download goes on as long as bytes arrive, whatever its total length. `yield()` alone does not feed the loop watchdog. An empty read feeds nothing, so a server that stops sending for longer than the watchdog's delay still restarts the device. An upload from the web page does not run in `loop()` and is not concerned.

---

## TLS and Transport Security

**`OTAConfig` carries no security fields, and never usefully did.**

Until v2.1.0 it declared `requireTLS`, `rootCA`, `bearerToken`, `basicAuthUser`,
`basicAuthPassword` and `signaturePublicKey`, and this page described them as
working — `requireTLS` as rejecting non-HTTPS URLs, the others as credentials
"passed to the HTTP client". **No code path ever read any of them.** Nothing
rejected an HTTP URL; nothing attached an `Authorization` header; nothing
validated a certificate or a signature. The fields have been removed rather than
left to promise a protection that was never implemented.

The component performs no HTTP requests of its own. It calls the
`ManifestFetcher` and `Downloader` callbacks the application installs, and
**transport security lives entirely inside those callbacks** — that is where the
HTTP client is, so that is where TLS, certificate pinning and any authorization
header belong:

```cpp
ota->setDownloader([](const String& url, ChunkCallback onChunk) -> bool {
    WiFiClientSecure client;
    client.setCACert(MY_ROOT_CA);          // certificate validation, here
    HTTPClient http;
    http.begin(client, url);
    http.addHeader("Authorization", "Bearer " + myToken);   // and auth, here
    // ...
});
```

The WebUI upload endpoints are a separate matter and *are* enforced: they require
WebUI credentials when `WebUIConfig::enableAuth` is set, checked on the first
chunk before any byte reaches flash.

---

## Progress Tracking

Progress information is available through three channels:

### 1. State Accessors

Call `getProgress()`, `getDownloadedBytes()`, `getTotalBytes()`, and `getState()` from application code.

### 2. EventBus Events

The component emits progress events (see [Event System](#event-system-otaevents) below). Progress broadcasts during upload are throttled to once per second to prevent EventBus queue overflow.

### 3. WebUI Real-Time Updates

The `OTAWebUI` provider polls the component state every 2 seconds (configurable via `withRealTime(2000)`) and pushes JSON updates to connected browsers.

### Progress Logging

Internal logging occurs every 10% progress change or every 256 KB received, whichever comes first, to avoid excessive serial output during large transfers.

---

## Version Management

The component uses semantic versioning (`major.minor.patch`) for update decisions.

### `isNewerVersion(candidate)`

Compares the `candidate` version string against `OTAConfig::firmwareVersion` using numeric major/minor/patch comparison, after skipping one leading `v` or `V` on either side. Returns `true` only if the candidate is strictly newer.

### Downgrade Prevention

When `allowDowngrades` is `false` (default) and a manifest provides a version that is not newer, the check returns without downloading. Setting `allowDowngrades = true` or passing `force = true` to `triggerImmediateCheck()` bypasses this check.

### SHA-256 Verification

After a remote download completes, if the manifest provided a `sha256` field, the component compares the SHA-256 digest of the downloaded data against the expected hex string. Mismatches transition the state to `Error` with `"SHA256 mismatch"`; a digest that could not be computed, an ESP32 short of memory for the hash, with `"SHA256 could not be computed"`.

---

## Manual Upload API

These methods are called by the `OTAWebUI` provider (or custom upload tooling) to handle browser-based firmware uploads.

### `beginUpload`

```cpp
bool beginUpload(size_t expectedSize = 0, const String& expectedSha256 = "");
```

Initializes the HAL update subsystem for the given size (or `UPDATE_SIZE_UNKNOWN` if 0). Resets progress counters and transitions to `Downloading` state. Returns `false` if an upload is already active, if `HAL::OTAUpdate::begin()` fails, or if `requireUploadHash` is set and `expectedSha256` is empty.

`expectedSha256` is the hex digest the uploaded image must match. Leave it empty and the image is committed unverified — which is what this endpoint did for every caller before SEC-7. The check itself happens in `finalizeUpload()`; what `beginUpload()` decides is whether to start at all.

**Do not discard the return value.** A refusal here means nothing was written to flash. Ignoring it makes the failure resurface one chunk later as `"Upload not active"`, which says nothing about the cause.

### `acceptUploadChunk`

```cpp
bool acceptUploadChunk(const uint8_t* data, size_t length);
```

Writes a chunk of firmware data to the HAL. On both ESP32 and ESP8266, this writes directly to flash. (ESP8266 uses `Update.runAsync(true)` to enable direct writes from async callbacks.) Returns `false` on write failure. Each chunk is also fed to the session's running SHA-256, hashing what was written rather than what was offered.

### `finalizeUpload`

```cpp
bool finalizeUpload();
```

Finishes the session's digest and, when an expected SHA-256 was supplied, verifies it **before** calling `HAL::OTAUpdate::end()`. Returns `false` if no upload is active, if the digest does not match (`lastError` is `"SHA256 mismatch"`), if the digest could not be computed, an ESP32 short of memory for the hash, with or without an expected SHA-256 (`lastError` is `"SHA256 could not be computed"`), or if `end()` fails.

The ordering is the security property, not a style choice. `end()` is the point of no return — it switches the ESP32 boot partition and stages the ESP8266 eboot copy — and no Arduino core lets the application undo it, so a rejected image must never reach it. See the contract in `Update_HAL.h`, and SEC-2 in the roadmap for what it cost to learn.

### `abortUpload`

```cpp
void abortUpload(const String& reason);
```

Cancels the current upload, calls `HAL::OTAUpdate::abort()`, transitions to `Error`, and publishes an error event.

---

## Event System (OTAEvents)

Defined in `DomoticsCore/OTAEvents.h`. Namespace: `DomoticsCore::OTAEvents`.

All events are emitted via the Core EventBus with JSON string payloads. Each payload includes `state`, `progress`, and `lastResult` fields in addition to event-specific data.

> **Read these payloads as bytes, not as a `String` (BUG-30, fixed 2026-08-28).**
> `publishStatusEvent()` used to publish a `String` through
> `EventBus::publish(topic, PayloadT)`, which byte-copies the object — pointer,
> length, capacity — into a queue that dispatches after the publisher's local has
> been destroyed. A subscriber taking it as a `String` got the right length over
> freed heap; measured on 2026-08-27 as 114 characters of garbage.
>
> It now publishes the characters themselves, NUL included, through
> `emit(topic, s.c_str(), s.length() + 1, sticky)`. **The payload is a
> `const char*`:**
>
> ```cpp
> core.getEventBus().subscribe("ota/end", [](const void* payload) {
>     const char* json = static_cast<const char*>(payload);   // a C string
> });
> ```
>
> `core.on<String>("ota/…", …)` no longer compiles, by design: the guard that
> BUG-1 put on the sibling `EventType` overload is now on this one too, and it
> names the alternative in its message. Subscribing to the topic alone and
> ignoring the payload — `[](const void*) { … }` — works as it always did.

| Constant | Topic String | When Emitted | Additional Payload Fields |
|----------|-------------|--------------|---------------------------|
| `EVENT_START` | `"ota/start"` | Transfer opened — after the state reaches `Downloading`, on both the download and the upload path | `source`, plus `url` (download) or `total` (upload) |
| `EVENT_PROGRESS` | `"ota/progress"` | Periodically during transfer (throttled to 1/s for uploads) | `bytes`, `total`, `source` |
| `EVENT_END` | `"ota/end"` | Transfer finished, **before** the SHA-256 verdict and before the commit | `source`, `bytes`, `total` |
| `EVENT_ERROR` | `"ota/error"` | Error encountered | `error`, `source` |
| `EVENT_INFO` | `"ota/info"` | Informational message (e.g., upload started) | `message`, `source` |
| `EVENT_COMPLETED` | `"ota/completed"` | Completion, with reboot status (sticky) | `source`, `autoReboot`, `bytes`, `total`, `progress`, `message` |

> **Fixed in v2.3.0 (BUG-21)**: `EVENT_START` and `EVENT_END` were declared from
> the first release and emitted by nothing. Three documents said so and told
> readers not to subscribe; the constants are now emitted on both the download and
> the upload path.
>
> `EVENT_END` fires **before** verification, which is what makes it worth having:
> between `ota/end` and the next event a subscriber knows the transfer completed
> and the verdict is still out. A transfer that dies produces `ota/start` and
> `ota/error` with no `ota/end` in between; an image that arrives whole and fails
> its hash produces `ota/start`, `ota/end`, `ota/error`. Nothing else distinguishes
> the two.
>
> `EVENT_INFO` still fires at the start of an upload. This reference named it as
> the upload-start signal, and the library is installed by version — `ota/start`
> is added alongside it, not in its place.

> **Removed in v2.1.0 (DC-6)**: `EVENT_COMPLETE` (`"ota/complete"`). It fired
> immediately before `EVENT_COMPLETED`, carrying the progress fields while the
> latter carried the reboot decision — two topics one letter apart. They are
> consolidated onto `EVENT_COMPLETED`, whose payload now carries both sets.
>
> **A subscriber to `"ota/complete"` stops receiving without any error.** The
> constant is gone, so C++ code referencing it fails to compile — but code
> subscribing by string literal compiles, runs, and silently never fires.
> Search your project for `"ota/complete"` as a string, not just for the
> constant.

The `EVENT_COMPLETED` event is published as **sticky**, so late subscribers (e.g., WebUI clients reconnecting) receive the last update status.

---

## OTAWebUI Provider

Defined in `DomoticsCore/OTAWebUI.h`. Namespace: `DomoticsCore::Components::WebUI`.

Class `OTAWebUI` extends `CachingWebUIProvider` and bridges `OTAComponent` with the WebUI system.

### Construction and Initialization

```cpp
auto* otaWebUI = new OTAWebUI(otaComponent);
otaWebUI->init(webuiComponent);  // Must be called after WebUI server is ready
webui->registerProviderWithComponent(otaWebUI, otaComponent);
```

The `init()` call is required because OTA registers custom REST routes for file upload (`multipart/form-data`), which differs from simpler components that only use standard WebUI field interactions.

### WebUI Card

The provider builds a unified settings card using the `ota_unified` context ID. The `handleWebUIRequest` method also accepts `ota_manager` as an alias for the same context, allowing either context ID to be used interchangeably for WebUI interactions.

The card includes the following fields:

| Field ID | Type | Description |
|----------|------|-------------|
| `status` | Display | Current state (idle/downloading/applying/error) |
| `progress` | Progress | Upload/download percentage |
| `update_url` | Text | Firmware URL (editable) |
| `check_now` | Button | Trigger manifest check |
| `start_update` | Button | Download and install from configured URL |
| `firmware` | File | Manual firmware upload (.bin, .bin.gz) |
| `auto_reboot` | Boolean | Toggle auto-reboot after update |

When `enableWebUIUpload` is `false`, the card omits the file upload field and uses a remote-only layout.

`setConfigSaveCallback(std::function<void(const OTAConfig&)>)` registers a callback invoked with the new config after `update_url` or `auto_reboot` is changed, for persistence; the System composition stores both.

### Change Detection

`OTAWebUI` uses `LazyState<OTAState>` to track `(state, progress, bytes)`. WebSocket updates are only pushed when these values change, reducing unnecessary traffic.

### Internal Utility

- `respondJson(request, fn)` -- static template helper that creates an `AsyncResponseStream`, builds a `JsonDocument` via the provided lambda, serializes, and sends. Used by all REST endpoint handlers.
- `stateToString(state)` -- static method converting `OTAComponent::State` enum to lowercase strings (`"idle"`, `"checking"`, `"downloading"`, `"applying"`, `"reboot_pending"`, `"error"`). Note: a separate free function with the same name exists in the anonymous namespace of `OTA.cpp`.

### Supported WebUI Interactions (POST)

| Field | Action |
|-------|--------|
| `update_url` | Updates `OTAConfig::updateUrl` via get/override/set pattern |
| `check_now` | Calls `triggerImmediateCheck(true)` |
| `start_update` | Calls `triggerUpdateFromUrl()` with the configured or provided URL, without a digest; answers `Firmware hash required` when `requireDownloadHash` is set |
| `auto_reboot` | Updates `OTAConfig::autoReboot` via get/override/set pattern |

---

## REST Endpoints

All endpoints are registered by `OTAWebUI::registerRoutes()` after `init()` is called.

| Method | Path | Description |
|--------|------|-------------|
| `GET` | `/api/ota/unified` | Returns JSON with `state`, `message`, `progress`, `bytes`, `total`, `update_url`, `auto_reboot`. Requires the device credentials with `enableAuth` on. |
| `POST` | `/api/ota/unified` | Returns current state (same fields as GET). Requires the device credentials with `enableAuth` on. |
| `GET` | `/api/ota/status` | Returns JSON with `state`, `progress`, `downloaded`, `total`, `lastResult`, `lastVersion`, `autoReboot`. Requires the device credentials with `enableAuth` on. |
| `POST` | `/api/ota/check` | Triggers an immediate manifest check. Returns `{"success": true}`. Requires the CSRF token and, with `enableAuth` on, the device credentials. |
| `POST` | `/api/ota/update` | Starts a firmware download. Accepts `url`, `force` and an optional `sha256` (the digest the image must match) in the **body**; with a parameter present it requires the CSRF token. Without parameters, returns current field values. Requires the device credentials with `enableAuth` on, either way. |
| `GET` | `/ota/upload` | Serves a minimal HTML firmware upload page (only when `enableWebUIUpload` is `true`). |
| `POST` | `/api/ota/upload` | Accepts `multipart/form-data` firmware upload (only when `enableWebUIUpload` is `true`). Returns `{"success": true/false}`. Optionally carries the expected digest as an `X-Firmware-SHA256` header, or a `?sha256=` query parameter for clients that cannot set headers. The connection is dropped, and the update aborted, after `uploadIdleTimeoutSec` seconds without a byte from the client (30 by default; the server's own 3 s applies until the first body chunk). |

#### What each route requires

The three routes that change something — `/api/ota/check`, `/api/ota/update`
with a body parameter, and `/api/ota/upload` — take the WebUI's per-boot CSRF
token (`X-DC-Token`, or `?token=`) and, when `WebUIConfig::enableAuth` is on,
the device credentials. A request missing either is answered `403` or `401` and
nothing is opened: no flash is erased and no download starts. The token proves
the request came from the device's own page; the credentials prove who sent it,
and a state change needs both. Every route, the upload included, checks the
credentials through `WebUIComponent::authorize()`, so a wrong password makes
its address wait before the next attempt on any of them is read.

The read routes — `/api/ota/status`, `/api/ota/unified` and `/api/ota/update`
called without a parameter — take no token, since they change nothing, but they
answer only a client that authenticates: what they carry is the configured
firmware URL, the running version and whether an update is in flight. With
`enableAuth` off, every route answers as before.

The built-in page does not use these endpoints: its OTA card is drawn from the
WebUI's own update route. They are there for an application or a script.

#### Supplying the upload digest (SEC-7)

```bash
curl -u admin:secret \
     -H "X-Firmware-SHA256: $(sha256sum firmware.bin | cut -d' ' -f1)" \
     -F 'firmware=@firmware.bin' \
     http://device.local/api/ota/upload
```

The digest must arrive as a header or a query parameter, not as a multipart form field: both are parsed before the body, so both are available when the upload starts, whereas a form field arrives wherever it happens to sit in the body.

The built-in `/ota/upload` browser form sends no digest and keeps working — verification is opt-in per upload. It cannot be made to send one: setting a header needs JavaScript, and computing SHA-256 in a browser needs `crypto.subtle`, which is unavailable outside a secure context. A device answering plain HTTP on a LAN is not one. Set `requireUploadHash` if that trade is unacceptable for your deployment, and accept that the browser form stops working.

---

## Update HAL

Defined in `DomoticsCore/Update_HAL.h`. This is a routing header that includes the appropriate platform implementation:

| Platform | Implementation Header | Notes |
|----------|-----------------------|-------|
| ESP32 | `Update_ESP32.h` (83 lines) | Direct flash write via ESP32 `Update` library |
| ESP8266 | `Update_ESP8266.h` (106 lines) | Direct flash write using `Update.runAsync(true)` for async-safe writes |
| Other | `Update_Stub.h` (84 lines) | No-op stub for native testing (all writes succeed) |

### Key HAL Functions Used

All three platform implementations expose the same interface in `DomoticsCore::HAL::OTAUpdate`:

| Function | Description |
|----------|-------------|
| `HAL::OTAUpdate::begin(size)` | Initialize flash partition for writing |
| `HAL::OTAUpdate::write(data, len)` | Write firmware chunk |
| `HAL::OTAUpdate::end(true)` | Finalize flash write |
| `HAL::OTAUpdate::abort()` | Cancel in-progress update |
| `HAL::OTAUpdate::errorString()` | Last error description |
| `HAL::OTAUpdate::hasError()` | Error flag |
| `HAL::OTAUpdate::getBytesWritten()` | Total bytes committed to flash |
| `HAL::SHA256` | SHA-256 context for download integrity verification |

### Platform-Specific Notes

- **ESP32**: Uses the standard `Update` library. `UPDATE_SIZE_UNKNOWN` is `0xFFFFFFFF`.
- **ESP8266**: `Update.runAsync(true)` disables `yield()` inside `Update.write()`, preventing `__yield` panic in async callbacks. When size is `0`, calculates available space via `ESP.getFreeSketchSpace()`. `UPDATE_SIZE_UNKNOWN` is `0`. Abort explicitly calls `Update.runAsync(false)` and `Update.clearError()`.
- **Stub**: All operations succeed. `errorString()` returns `"Update not supported on this platform"`. `UPDATE_SIZE_UNKNOWN` is `0xFFFFFFFF`.

---

## Internal Helpers (Private)

These private methods of `OTAComponent` are documented for maintainers and AI agents.

| Method | Signature | Purpose |
|--------|-----------|---------|
| `scheduleNextCheck` | `void scheduleNextCheck(uint32_t delayMs = 0)` | Records when the next periodic auto-check was scheduled and its delay (`checkScheduledMillis`, `checkDelayMillis`); the check is due once the elapsed time reaches the delay, so it holds across the `millis()` wrap. Uses `config.checkIntervalMs` if `delayMs` is 0. No-op if both are 0. |
| `transition` | `void transition(State next, const String& reason = "")` | Changes state, resets `stateChangeMillis` and `lastProgressPublishMillis`, logs the transition. |
| `shouldCheckNow` | `bool shouldCheckNow() const` | Returns `true` if `checkIntervalMs > 0` and the timer has elapsed. |
| `performCheck` | `bool performCheck(bool force)` | Orchestrates manifest fetch, version comparison, and `installFromUrl`. |
| `fetchManifest` | `ManifestInfo fetchManifest()` | Calls `manifestFetcher` callback, parses JSON into `ManifestInfo`. |
| `installFromUrl` | `bool installFromUrl(const String& url, const String& expectedSha256, bool allowDowngrade)` | Downloads firmware via `downloader` callback, writes chunks through HAL, computes SHA-256, calls `finalizeUpdateOperation`. |
| `finalizeUpdateOperation` | `bool finalizeUpdateOperation(const String& source, bool autoRebootPending, const char* awaitingRebootResult = nullptr)` | Sets progress to 100%, emits `EVENT_COMPLETED` (sticky), transitions to `RebootPending` or `Idle`. |
| `verifySha256` | `bool verifySha256(const uint8_t* digest, const String& expectedHex)` | Compares computed digest against expected hex (case-insensitive, strips spaces and colons). |
| `isNewerVersion` | `bool isNewerVersion(const String& candidate) const` | Semantic version comparison (major.minor.patch) against `OTAConfig::firmwareVersion`. |
| `publishStatusEvent` | `void publishStatusEvent(const char* topic, fn, bool sticky)` | Builds JSON payload via callback, auto-injects `state`, `progress`, `lastResult`, and emits the bytes via EventBus. A payload under 192 bytes is serialized on the stack; a longer one takes one reserved heap buffer. |

---

## Known Issues and Warnings

| ID | Severity | Description |
|----|----------|-------------|
| C14 | ~~Minor~~ | **Resolved (BUG-21).** `EVENT_START` and `EVENT_END` are emitted on both the download and the upload path. See the event table above. |
| C15 | Minor | `State::Applying` exists in the enum but `transition(State::Applying, ...)` is never called. |
| BUG-1 | ~~Minor~~ | **Resolved.** `OTAWebUI::getWebUIVersion()` returns the component's `metadata.version`, or an empty string without a component. |

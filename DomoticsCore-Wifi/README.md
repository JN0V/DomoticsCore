# DomoticsCore-Wifi

WiFi connectivity component for DomoticsCore with optional WebUI provider.

## Features

- Non-blocking STA connection management with reconnection
- Optional AP mode, or STA+AP concurrently
- Async WiFi scanning (non-blocking) with summarized results
- Clean API: `enableWifi`, `enableAP`, `disableAP`, `setCredentials`, `reconnect`
- WebUI provider (optional): STA/AP settings, connect, scan, live status and header badges

## Installation & Dependencies

- Requires Arduino-ESP32 core (`<WiFi.h>`)
- Optional WebUI integration depends on `DomoticsCore-WebUI` and its async server stack:
  - `ESP32Async/ESPAsyncWebServer @ ^3.11.2`
  - `ESP32Async/AsyncTCP @ ^3.4.8`

## Main behaviors

- If constructed with empty SSID, the component starts in AP-only mode and exposes a generated AP SSID (e.g., `DomoticsCore-XXXXXX`).
- STA connection attempts are non-blocking; reconnection is managed by the component.
- AP can be enabled/disabled independently from STA; STA+AP mode is supported.
- Async scanning avoids watchdog resets and updates results in the background.
- Rescue access point (ESP32 only): with `WifiConfig::rescueAPDelay` set, a device whose network stays lost that long opens its own AP (`apSSID`, `apPassword` of 8+ characters, never open) so a phone can correct the settings in the WebUI; it keeps trying the network and closes the AP when it is back. Nothing is saved by it. `0`, the default, is off. Not on the ESP8266.

## Usage

```cpp
#include <DomoticsCore/Wifi.h>
using namespace DomoticsCore::Components;

core.addComponent(std::make_unique<WifiComponent>("", "")); // AP-only on first boot

// Change credentials at runtime
auto* wifi = core.getComponent<WifiComponent>("Wifi");
if (wifi) {
  wifi->setCredentials("MySSID", "secret");
}
```

### With WebUI

```cpp
#include <DomoticsCore/WebUI.h>
#include <DomoticsCore/WifiWebUI.h>

core.addComponent(std::make_unique<WebUIComponent>());
auto* webui = core.getComponent<WebUIComponent>("WebUI");
auto* wifi  = core.getComponent<WifiComponent>("Wifi");
if (webui && wifi) {
  webui->registerProviderWithComponent(new DomoticsCore::Components::WebUI::WifiWebUI(wifi), wifi);
}
```

## API Highlights

- `bool enableWifi(bool enable=true)`
- `bool enableAP(const String& ssid, const String& password="", bool enable=true)`
- `bool disableAP()`
- `void setCredentials(const String& ssid, const String& password, bool reconnectNow=true)`
- `bool startScanAsync()` and `String getLastScanSummary()`

Integration tips:
- Combine with `DomoticsCore-Storage` to persist WiFi credentials; listen for storage events to reapply.
- Register the optional WebUI provider wrapper (`WifiWebUI`) via `registerProviderWithComponent()` to keep networking logic decoupled from UI.
- One Save of the WiFi card reaches the device in one request: the network name, its password and the ticks are taken together, or refused together (an empty name is refused, and the device keeps its network). The name or the password sent alone, by a page opened before this version or a script, is refused, and so are the ticks and other fields it sends alone after it, until a whole save comes: reload the page, or send the fields in one `save` request. A network saved is stored at once and tried, with or without the "Connect to Network" tick; unticked, it is stored and not tried, except on a device that opened its own access point and has no network yet, which still tries the one just saved. A new name with no password typed is joined as an open network: the old password does not follow it. The device leaves the network it is on, so a page reached through it is lost.

## Platform Notes

### ESP32
- One radio, shared: the AP and the station run together, on one channel. Once the station is connected, the AP moves to its network's channel; while the station searches, the AP goes unheard for a few seconds. Beside the rescue AP, with ESP-IDF 5.3 or later (`espressif32@8.0.0`), a search returns to the AP's channel for 150 ms (30 ms before) between two channels: on an ESP32, a join started during a search works at the first try more often (joins from another ESP32: 25 of 26 against 2 of 10), but can still be refused: try again. On an ESP32-C3 a join started during a search is still refused about one time in three at the first try (37 of 118, from an ESP32 and an ESP8266), one between two searches is not: so while the rescue AP is open with nobody on it, the device searches rarely, 150 s apart (the first one about a minute after the AP opens), 4 times at most in ten minutes; a network that comes back is found within 3 minutes and the AP then closes. Such a search takes about 4.5 s instead of 2.9 s; the page's network list, up to about 7.9 s instead of 5.1 s. A client that joins the rescue AP during a search started with nobody on it, before the station is linked to its network, ends that search at once, so the rest of its join happens on the AP's channel. The next search starts as soon as nobody is on the AP (one rescue delay after the ended one while someone stays), and a join never ends it: a client that keeps joining and leaving does not keep the device off its network.
- `updateWifiMode()` uses direct `StationAndAP` mode (no AP restart needed).

### ESP8266 — AP+STA Limitations
ESP8266 has a **single radio** shared between AP and STA. This imposes several constraints:

1. **Channel sync**: AP and STA must share one channel. If the target router is on a different channel than the AP, STA connection fails silently (`WL_IDLE_STATUS`). The component works around this by stopping the AP, connecting STA first, then restarting the AP locked to the STA's channel.

2. **Heap pressure**: AP+STA mode consumes ~2.5KB additional heap. With the FullStack firmware (~3KB free in AP+STA), there is not enough memory for HTTP serving. The component **skips the AP restart** when heap is too low (`< 6.5KB`), staying in STA-only mode to keep the WebUI functional.

3. **WebUI serving**: The WebUI uses a runtime heap check to serve a combined HTML+CSS+JS response (single HTTP connection) instead of separate files (3 concurrent connections) when `MemoryManager::isLowMemory()` is true. A hard guard at `< 1.2KB` heap returns HTTP 503 to prevent OOM crashes.

4. **SDK auto-connect**: `WiFi.persistent(false)` and `WiFi.setAutoConnect(false)` are called in the ESP8266 HAL `init()` to prevent the SDK from auto-restoring stale STA state on boot, which would consume ~4KB heap.

5. **Config save deferral**: NVS writes from HTTP handlers are deferred to `loop()` via `scheduleConfigSave()` to avoid OOM during request handling.

## Examples

- `DomoticsCore-Wifi/examples/WifiNoWebUI` – CLI-only control and logging.
- `DomoticsCore-Wifi/examples/WifiWithWebUI` – demonstrates WebUI settings card, async scanning, and status badges.

## License

MIT

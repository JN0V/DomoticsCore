<!-- workline
sources: [DomoticsCore-WebUI/include/DomoticsCore/BaseWebUIComponents.h, DomoticsCore-WebUI/include/DomoticsCore/IWebUIProvider.h, DomoticsCore-WebUI/include/DomoticsCore/WebUI.h, DomoticsCore-WebUI/include/DomoticsCore/WebUI/DeclaredApiHandler.h, DomoticsCore-WebUI/include/DomoticsCore/WebUI/ProviderRegistry.h, DomoticsCore-WebUI/include/DomoticsCore/WebUI/StreamingContextSerializer.h, DomoticsCore-WebUI/include/DomoticsCore/WebUI/WebResponse_HAL.h, DomoticsCore-WebUI/include/DomoticsCore/WebUI/WebServerManager.h, DomoticsCore-WebUI/include/DomoticsCore/WebUI/WebSocketHandler.h, DomoticsCore-WebUI/include/DomoticsCore/WebUI/WebUIConfig.h, DomoticsCore-WebUI/include/DomoticsCore/WebUI_ESP32.h, DomoticsCore-WebUI/include/DomoticsCore/WebUI_ESP8266.h, DomoticsCore-WebUI/include/DomoticsCore/WebUI_HAL.h, DomoticsCore-WebUI/include/DomoticsCore/WebUI_Stub.h]
checked: 30ce588
judged: 6c5691b
verified: agent:documentalist
-->
# DomoticsCore-WebUI -- Technical Reference

> **All development MUST comply with the [DomoticsCore Constitution](../../../.specify/memory/constitution.md).**

This document provides the complete API reference for the DomoticsCore-WebUI component (v1.13.2). All types reside in namespace `DomoticsCore::Components` unless otherwise noted.

---

## Table of Contents

1. [WebUIComponent](#webuicomponent)
2. [IWebUIProvider](#iwebuiprovider)
3. [CachingWebUIProvider](#cachingwebuiprovider)
4. [WebUIContext](#webuicontext)
5. [WebUIField](#webuifield)
6. [Enumerations](#enumerations)
7. [LazyState\<T\>](#lazystatet)
8. [BaseWebUIComponents](#basewebuicomponents)
9. [ProviderRegistry](#providerregistry)
10. [StreamingContextSerializer](#streamingcontextserializer)
11. [WebSocketHandler](#websockethandler)
12. [WebServerManager](#webservermanager)
13. [WebUIConfig](#webuiconfig)
14. [HAL Layer](#hal-layer)
15. [Embedded Assets](#embedded-assets)

---

## WebUIComponent

**Header**: `DomoticsCore/WebUI.h`
**Namespace**: `DomoticsCore::Components`
**Inherits**: `IComponent`, `CachingWebUIProvider`, `ComponentRegistry::IComponentLifecycleListener`

The main component class. It creates the async web server, discovers providers, and pushes real-time updates via SSE or polling.

### Constructor

```cpp
WebUIComponent(const WebUIConfig& cfg = WebUIConfig());
```

Constructs the component with the given configuration. Sets `metadata.name = "WebUI"`, `metadata.version = "1.13.2"`, `metadata.author = "DomoticsCore"`, and `metadata.description = "Web dashboard and API component"`. Internally creates a `ProviderRegistry`, `WebServerManager`, and `WebSocketHandler`.

### IComponent Lifecycle

| Method | Signature | Description |
|--------|-----------|-------------|
| `begin()` | `ComponentStatus begin()` | Adapts WS client limits from `MemoryManager`, initializes server and socket handler, sets up API routes, and starts listening — or, when `HAL::canOpenServer()` answers false (an ESP32 with no network interface yet), defers listening and logs `No network interface yet; web server deferred`. |
| `loop()` | `void loop()` | Opens a deferred server once a socket can be opened, pumps SSE/polling updates, runs schema memory probes, and calls `sendWebSocketUpdates()` when the interval elapses. |
| `shutdown()` | `ComponentStatus shutdown()` | Stops the web server and cancels a deferred start. |
| `onComponentsReady()` | `void onComponentsReady(const ComponentRegistry&)` | Discovers all providers via the registry, subscribes to `wifi/ap/enabled` to close connections when the AP goes down, and registers as a lifecycle listener for future add/remove events. |

### Provider Management

| Method | Signature | Description |
|--------|-----------|-------------|
| `registerProvider` | `void registerProvider(IWebUIProvider* provider)` | Register a standalone provider. |
| `registerProviderWithComponent` | `void registerProviderWithComponent(IWebUIProvider* provider, IComponent* component)` | Register a provider tied to a component for lifecycle callbacks. |
| `unregisterProvider` | `void unregisterProvider(IWebUIProvider* provider)` | Remove all contexts contributed by a provider. |
| `registerProviderFactory` | `void registerProviderFactory(const String& typeKey, std::function<IWebUIProvider*(IComponent*)> factory)` | Register a factory that creates providers for components matching a type key. |
| `registerApiRoute` | `void registerApiRoute(const String& uri, WebRequestMethod method, ArRequestHandlerFunction handler)` | Register a custom REST endpoint on the web server. |
| `authorize` | `bool authorize(AsyncWebServerRequest* request) const` | The auth gate every route shares: `true` when `enableAuth` is off or the request carries this device's credentials, read from the live configuration. A wrong password makes its address wait: for 1 s after the first failure, doubling per consecutive failure up to `authDelayMaxMs`, a request from that address is answered `false` without its credentials being read. Nothing is blocked and no connection is closed; a success, or a minute without failures, clears the address, and four addresses are remembered at a time. A request with no `Authorization` header is the browser asking for the challenge and does not count. A route registered through `registerApiRoute()` gates itself with `if (!webui->authorize(request)) return request->requestAuthentication();`. |
| `registerApiUploadRoute` | `void registerApiUploadRoute(const String& uri, ArRequestHandlerFunction handler, ArUploadHandlerFunction uploadHandler)` | Register a file upload endpoint. |

### Configuration & State

| Method | Signature | Description |
|--------|-----------|-------------|
| `getConfig` | `const WebUIConfig& getConfig() const` | Return current config by const reference. |
| `setConfig` | `void setConfig(const WebUIConfig& cfg)` | Replace current config. |
| `setConfigCallback` | `void setConfigCallback(std::function<void(const WebUIConfig&)> callback)` | Set a callback invoked when settings change via the UI. |
| `getPort` | `uint16_t getPort() const` | Return the HTTP listen port. |
| `getWebSocketClients` | `int getWebSocketClients() const` | Return the total number of connected clients (SSE + polling). |
| `notifyWiFiNetworkChanged` | `void notifyWiFiNetworkChanged()` | Send a `wifi_network_changed` event to SSE clients, from the next loop pass once every page has acknowledged the last event. |
| `closeAllWebSocketConnections` | `void closeAllWebSocketConnections()` | Close each watched SSE page, one at a time, and reset polling client count. A page past `WEBUI_MAX_WS_CLIENTS` is left to go with its connection. |

### Self-Registration (CachingWebUIProvider)

WebUIComponent is itself a provider, exposing:
- **`webui_uptime`** -- Header info context showing device uptime (1 s real-time refresh).
- **`webui_settings`** -- Settings context for theme, primary color, authentication, username, password. `theme` must be `dark`, `light` or `auto`, and an empty primary color or username is refused: stored, an empty value would win over the configured one at every boot.

---

## IWebUIProvider

**Header**: `DomoticsCore/IWebUIProvider.h`
**Namespace**: `DomoticsCore::Components`

Abstract interface that any component can implement to contribute UI elements.

### Pure Virtual Methods

| Method | Signature | Description |
|--------|-----------|-------------|
| `forEachContext` | `void forEachContext(std::function<bool(const WebUIContext&)> callback)` | Iterate contexts without copying. Return `false` from callback to stop. |
| `getContextCount` | `size_t getContextCount()` | Return the number of contexts. |
| `getContextAt` | `bool getContextAt(size_t index, WebUIContext& outContext)` | Copy context at `index` into `outContext`. Returns `false` if out of range. |
| `handleWebUIRequest` | `String handleWebUIRequest(const String& contextId, const String& endpoint, const String& method, const std::map<String,String>& params)` | Handle a UI action. Return JSON response. |
| `getWebUIName` | `String getWebUIName() const` | Display name for the provider. |
| `getWebUIVersion` | `String getWebUIVersion() const` | Version string. |
| `getWebUIContext` | `WebUIContext getWebUIContext(const String& contextId)` | Return a single context by ID. |

### Virtual Methods with Defaults

| Method | Signature | Default | Description |
|--------|-----------|---------|-------------|
| `getContextAtRef` | `const WebUIContext* getContextAtRef(size_t index)` | `nullptr` | Zero-copy reference to a cached context. |
| `getWebUIData` | `String getWebUIData(const String& contextId)` | `"{}"` | Return current real-time data as a JSON object; `"{}"` for a context this provider does not handle. |
| `hasDataChanged` | `bool hasDataChanged(const String& contextId)` | `true` | Delta check for SSE broadcasts. Override to skip unchanged data. |
| `isWebUIEnabled` | `bool isWebUIEnabled()` | `true` | Return `false` to hide from the UI. |

### Helpers for a provider

Free functions in `IWebUIProvider.h`, in `DomoticsCore::Components`.

| Function | Signature | Purpose |
|----------|-----------|---------|
| `webUIContextData` | `String webUIContextData(const JsonDocument& doc)` | Serialise a context document. Answers `"{}"` for an untouched one — `serializeJson()` writes `"null"`, which is not an object. |
| `webUIParseUnsigned` | `bool webUIParseUnsigned(const String& value, uint32_t& out)` | Read a settings field as an unsigned number, digits only. `String::toInt()` is `atol()`: it reads `"4x"` as `4` and `"abc"` as `0`. |

A numeric settings field parses through `webUIParseUnsigned()`; the range policy
stays the field's. A port, a log level and a sync interval out of range are
refused; a brightness that parses and overshoots is clamped, because a slider
never sends a value of the wrong shape and its clamp is what a slider does.

A provider that returns `"{}"` itself on its fall-through, as `OTAWebUI`, `WifiWebUI`
and `SystemInfoWebUI` do, is equally correct and needs no helper.

A refusal answers `{"success":false,"error":"<reason>"}`, and the page draws that
reason under the field the value was typed into — on the card itself when no
field is in cause, as for an unknown context or a method the provider does not
accept. The vocabulary is shared: `Component not available`, `Method not
allowed`, `Invalid request` (no `field` or no `value`), `Unknown context`,
`Unknown field`, and a reason of the field's own for a value it understands but
will not take. A refusal that names nothing reaches the person typing as
nothing at all: the field redraws from the stored value at the next tick, and
only once it has lost focus.

The message is cleared when the next attempt starts, on entering edit mode and
on cancel — never by a redraw, which happens on every update and would wipe it
within a tick. Two consequences of that rule: a message can outlive its cause,
sitting under a field the tick has already redrawn to a valid value; and a
schema reload, which re-renders every card, takes the message with it.

A card built from `withCustomHtml()` has no `.field-row`, so its refusals land
on the card banner whatever field they name. A transport refusal carries no body to
name it and is drawn from the status instead: `Authentication required` on a
401, `Device unreachable` when the fetch fails, `Session expired — reload the
page` on a 403 the token retry could not heal — `tokenedFetch()` refetches the
per-boot token and replays the request once, so an ordinary reboot never
reaches this.

`buildUpdateJson()` skips a context whose data is empty, `"{}"` or `"null"`, so
a provider that answers any of the three contributes nothing to the payload — silently,
which is the trade the sink guard makes for never emitting `"ctx":null`.

---

## CachingWebUIProvider

**Header**: `DomoticsCore/IWebUIProvider.h`
**Inherits**: `IWebUIProvider`

Base class that caches contexts after the first build, preventing repeated heap allocations on ESP8266.

### Protected

| Method | Signature | Description |
|--------|-----------|-------------|
| `buildContexts` | `virtual void buildContexts(std::vector<WebUIContext>& contexts) = 0` | Subclasses populate contexts here. Called once, then cached. |
| `ensureContextsCached` | `void ensureContextsCached() const` | Lazy-init trigger. |

### Public

| Method | Signature | Description |
|--------|-----------|-------------|
| `invalidateContextCache` | `void invalidateContextCache()` | Clear the cache so the next access rebuilds. |

All `IWebUIProvider` methods are implemented using the internal cache, including `getContextAtRef()` which returns a direct pointer into the cached vector.

---

## WebUIContext

**Header**: `DomoticsCore/IWebUIProvider.h`

Describes where and how a piece of component UI appears in the dashboard.

### Data Members

| Member | Type | Description |
|--------|------|-------------|
| `contextId` / `contextIdPtr` | `String` / `const char*` | Unique identifier (hybrid storage). |
| `title` / `titlePtr` | `String` / `const char*` | Display title. |
| `icon` / `iconPtr` | `String` / `const char*` | Icon class name. |
| `location` | `WebUILocation` | Where to display (Dashboard, HeaderStatus, Settings, etc.). |
| `priority` | `int` | Sort order (higher = displayed first). Default `0`. |
| `fields` | `std::vector<WebUIField>` | The fields in this context. |
| `apiEndpoint` / `apiEndpointPtr` | `String` / `const char*` | Optional path served on `GET` with this context's data (see [`GET <withAPI path>`](#get-withapi-path)). |
| `realTime` | `bool` | Enable real-time updates. Default `false`. |
| `updateInterval` | `int` | Update interval in ms. Default `5000`. |
| `alwaysInteractive` | `bool` | If true, controls remain enabled even when Settings lock is active. |
| `saveTogether` | `bool` | If true, the page sends one Save of the settings card as one request: field `save`, its value a JSON object of each changed field's name and value. In the schema only when true. |
| `customHtml` / `customHtmlPtr` | `String` / `const char*` | Custom HTML snippet (hybrid). |
| `customCss` / `customCssPtr` | `String` / `const char*` | Custom CSS snippet (hybrid). |
| `customJs` / `customJsPtr` | `String` / `const char*` | Custom JS snippet (hybrid). |

### Fluent Builder Methods

```cpp
WebUIContext& withField(const WebUIField& field);
WebUIContext& withAPI(const char* ep);
WebUIContext& withAPI(const String& ep);
WebUIContext& withRealTime(int interval = 5000);
WebUIContext& withAlwaysInteractive(bool interactive = true);
WebUIContext& withSaveTogether(bool together = true);
WebUIContext& withPriority(int p);
WebUIContext& withCustomHtml(const char* html);      // static/PROGMEM
WebUIContext& withCustomCss(const char* css);         // static/PROGMEM
WebUIContext& withCustomJs(const char* js);           // static/PROGMEM
WebUIContext& withCustomHtmlDynamic(const String& html);  // heap
WebUIContext& withCustomCssDynamic(const String& css);    // heap
WebUIContext& withCustomJsDynamic(const String& js);      // heap
```

### Factory Methods

Each factory has both `const char*` and `String` overloads:

| Factory | Location | Default Icon |
|---------|----------|--------------|
| `dashboard(id, title, icon)` | Dashboard | `fas fa-tachometer-alt` |
| `statusBadge(id, title, icon)` | HeaderStatus | `dc-info` |
| `headerInfo(id, label, icon)` | HeaderInfo | `dc-info` |
| `quickControl(id, title, icon)` | QuickControls | `dc-settings` |
| `settings(id, title, icon)` | Settings | `dc-cog` |

The location decides how a context is drawn: a card on the Dashboard, in a quick-controls area above the Dashboard grid (hidden while it holds no control), in Settings and in the component details, a badge in HeaderStatus, a line in HeaderInfo. How each value is drawn is its field's `WebUIFieldType`; a new kind of display (a gauge, a table) is added as a field type.

### Hybrid String Accessors

| Accessor | Returns |
|----------|---------|
| `getContextIdCStr()` | `contextIdPtr` if non-null, else `contextId.c_str()` |
| `getTitleCStr()` | `titlePtr` if non-null, else `title.c_str()` |
| `getIconCStr()` | `iconPtr` if non-null, else `icon.c_str()` |
| `getApiEndpointCStr()` | `apiEndpointPtr` if non-null, else `apiEndpoint.c_str()` |
| `hasCustomHtml()` | `true` if either pointer or String is set |
| `getCustomHtmlCStr()` | Pointer or String content |

---

## WebUIField

**Header**: `DomoticsCore/IWebUIProvider.h`

Describes a single data field or control within a context.

### Data Members

| Member | Type | Description |
|--------|------|-------------|
| `name` / `namePtr` | `String` / `const char*` | Field identifier (hybrid). |
| `label` / `labelPtr` | `String` / `const char*` | Display label (hybrid). |
| `type` | `WebUIFieldType` | Field type enum. |
| `value` / `valuePtr` | `String` / `const char*` | Default value (hybrid). |
| `unit` / `unitPtr` | `String` / `const char*` | Unit of measurement (hybrid). |
| `readOnly` | `bool` | Read-only flag. |
| `minValue` | `float` | Minimum for sliders/numbers. Default `0`. |
| `maxValue` | `float` | Maximum for sliders/numbers. Default `100`. |
| `options` | `std::vector<String>` | Option values for Select fields. |
| `optionLabels` | `std::map<String, String>` | Value-to-label mapping for options. |
| `endpoint` / `endpointPtr` | `String` / `const char*` | API endpoint for field updates (hybrid). |

### Constructors

```cpp
// const char* -- stores pointers, zero heap allocation
WebUIField(const char* name, const char* label, WebUIFieldType type,
           const char* value = "", const char* unit = "", bool readOnly = false);

// String -- stores in heap String members
WebUIField(const String& name, const String& label, WebUIFieldType type,
           const String& value = "", const String& unit = "", bool readOnly = false);
```

### Fluent Methods

```cpp
WebUIField& range(float min, float max);
WebUIField& choices(const std::vector<String>& opts);
WebUIField& addOption(const String& value, const String& label);
WebUIField& api(const char* endpoint);
```

---

## Enumerations

### WebUILocation

| Value | Description |
|-------|-------------|
| `Dashboard` | Main dashboard overview |
| `ComponentDetail` | Detailed component view |
| `HeaderStatus` | Top-right status indicators |
| `QuickControls` | Quick controls, drawn above the Dashboard grid |
| `Settings` | Settings / configuration area |
| `HeaderInfo` | Main header info zone (time, uptime) |

### WebUIFieldType

| Value | Description |
|-------|-------------|
| `Text` | Text input / display |
| `Number` | Number input / display |
| `Float` | Float input / display |
| `Boolean` | Checkbox / toggle |
| `Select` | Dropdown selection |
| `Slider` | Range slider |
| `Color` | Color picker |
| `Button` | Action button |
| `Display` | Read-only display |
| `Chart` | Chart data (auto-rendered with history) |
| `Status` | Status indicator |
| `Progress` | Progress value |
| `Password` | Password input |
| `File` | File upload input |

---

## LazyState\<T\>

**Header**: `DomoticsCore/IWebUIProvider.h`

Template helper for change-tracking in providers.

```cpp
LazyState<bool> connectedState;

// In hasDataChanged():
return connectedState.hasChanged(wifi->isConnected());
```

| Method | Signature | Description |
|--------|-----------|-------------|
| `get` | `T& get(std::function<T()> initializer)` | Lazy-init on first access. |
| `hasChanged` | `bool hasChanged(const T& current)` | Returns `true` on first call or when value differs. Updates stored value. |
| `getValue` | `const T& getValue() const` | Return stored value. |
| `isInitialized` | `bool isInitialized() const` | Check if state has been initialized. |
| `reset` | `void reset()` | Reset to uninitialized. |

---

## BaseWebUIComponents

**Header**: `DomoticsCore/BaseWebUIComponents.h`
**Namespace**: `DomoticsCore::Components::WebUI`

Static class providing reusable HTML widget generators. All methods are `static` and return `String` (HTML fragments).

### Widget Generators

| Method | Signature | Description |
|--------|-----------|-------------|
| `progressBar` | `static String progressBar(const String& id, const String& label = "", bool showPercentage = true)` | Progress bar with optional label and percentage text. |
| `toggleSwitch` | `static String toggleSwitch(const String& id, const String& label, bool checked = false)` | Toggle switch (checkbox styled as slider). |
| `button` | `static String button(const String& id, const String& text, bool isPrimary = false)` | Button element. `isPrimary=true` uses `btn btn-primary` class. |
| `textInput` | `static String textInput(const String& id, const String& label, const String& placeholder = "", const String& value = "")` | Text input with label. |
| `rangeSlider` | `static String rangeSlider(const String& id, const String& label, int min, int max, int value, int step = 1)` | Range slider input. |
| `fieldRow` | `static String fieldRow(const String& label, const String& valueId, const String& initialValue = "")` | Display-only label + value row. |
| `fileInput` | `static String fileInput(const String& inputId, const String& buttonId, const String& labelId, const String& label, const String& buttonText = "Select File", const String& accept = ".bin,.bin.gz")` | File input with styled button. |
| `buttonRow` | `static String buttonRow(const String& content)` | Container row for grouping buttons. |

### Chart Generator

```cpp
static WebUIContext createLineChart(
    const String& contextId,
    const String& title,
    const String& canvasId,
    const String& valueId,
    const String& color = "#007acc",
    const String& unit = "%"
);
```

Returns a full `WebUIContext` (location: Dashboard) containing custom HTML, CSS, and JavaScript for a real-time scrolling line chart. The CSS is stored in a `static const char[] PROGMEM` to avoid heap allocation.

---

## ProviderRegistry

**Header**: `DomoticsCore/WebUI/ProviderRegistry.h`
**Namespace**: `DomoticsCore::Components::WebUI`

Manages the mapping between context IDs and their owning providers.

### Public Methods

| Method | Signature | Description |
|--------|-----------|-------------|
| `registerProvider` | `void registerProvider(IWebUIProvider*)` | Index all contexts from a provider. Uses `forEachContext()` to avoid copies. |
| `registerProviderWithComponent` | `void registerProviderWithComponent(IWebUIProvider*, IComponent*)` | Register and associate a component for lifecycle callbacks. |
| `unregisterProvider` | `void unregisterProvider(IWebUIProvider*)` | Remove all context entries for a provider. |
| `registerProviderFactory` | `void registerProviderFactory(const String& typeKey, std::function<IWebUIProvider*(IComponent*)> factory)` | Register a factory for composition-based providers. |
| `discoverProviders` | `void discoverProviders(const ComponentRegistry&)` | Walk all components, register those with providers or matching factories. Stops if heap falls below `MIN_HEAP_FOR_DISCOVERY` (2048 bytes). |
| `getProviderForContext` | `IWebUIProvider* getProviderForContext(const String& contextId)` | Look up the provider owning a context ID. |
| `hasContext` | `bool hasContext(const String& contextId) const` | Check if a context ID is registered. |
| `getContextProviders` | `const std::map<String, IWebUIProvider*>& getContextProviders() const` | Direct access to the context-to-provider map. |
| `getComponentsList` | `void getComponentsList(JsonDocument& doc)` | Populate a JSON array of all registered providers with name, version, enabled status. |
| `enableComponent` | `EnableResult enableComponent(const String& name, bool enabled)` | Enable or disable a provider. Triggers component `begin()`/`shutdown()`. Returns `EnableResult` struct. |
| `prepareSchemaGeneration` | `std::shared_ptr<SchemaChunkState> prepareSchemaGeneration()` | Create a shared state object for chunked schema streaming. |
| `handleComponentRemoved` | `void handleComponentRemoved(IComponent*)` | Clean up all providers associated with a removed component. |

### SchemaChunkState (Inner Struct)

Holds the state for chunked HTTP schema responses:

| Member | Type | Description |
|--------|------|-------------|
| `providers` | `std::vector<IWebUIProvider*>` | Unique list of providers to serialize. |
| `providerIndex` | `size_t` | Current provider being processed. |
| `contextIndexInProvider` | `size_t` | Current context index within provider. |
| `began` / `finished` | `bool` | Tracks `[` and `]` delimiters. |
| `currentContextPtr` | `const WebUIContext*` | Zero-copy pointer to the context being serialized. |
| `serializer` | `StreamingContextSerializer` | The streaming serializer instance. |

### EnableResult (Inner Struct)

| Member | Type | Description |
|--------|------|-------------|
| `success` | `bool` | Whether the operation succeeded. |
| `name` | `String` | Provider name. |
| `enabled` | `bool` | New enabled state. |
| `warning` | `String` | Warning message (e.g., disabling WebUI itself). |
| `found` | `bool` | Whether the provider was found. |

---

## StreamingContextSerializer

**Header**: `DomoticsCore/WebUI/StreamingContextSerializer.h`
**Namespace**: `DomoticsCore::Components::WebUI`

State machine that serializes a `WebUIContext` to JSON, writing directly to a byte buffer. Supports pause/resume: if the buffer fills, the serializer remembers its position and continues from there on the next `write()` call.

### Public Methods

| Method | Signature | Description |
|--------|-----------|-------------|
| `begin` | `void begin(const WebUIContext& context)` | Start serializing. The context reference must remain valid until `isComplete()`. |
| `isComplete` | `bool isComplete() const` | Returns `true` when the entire JSON object has been written. |
| `write` | `size_t write(uint8_t* buffer, size_t maxLen)` | Write as many bytes as possible. Returns bytes written. |
| `getTotalBytesWritten` | `size_t getTotalBytesWritten() const` | Cumulative bytes across all `write()` calls. |
| `getChunkCount` | `size_t getChunkCount() const` | Number of `write()` calls that produced output. |

### State Machine

The serializer walks through states in order: `OpenBrace` -> `ContextId` -> `Title` -> `Icon` -> `Location` -> `Priority` -> `ApiEndpoint` -> `AlwaysInteractive` -> `SaveTogetherCheck` (written only when set) -> optional `CustomHtml/Css/Js` -> `Fields` array (each field has its own sub-state machine) -> `CloseBrace` -> `Complete`.

All JSON string values are properly escaped (quotes, backslashes, control characters). Large custom HTML/CSS/JS strings are streamed incrementally.

---

## WebSocketHandler

**Header**: `DomoticsCore/WebUI/WebSocketHandler.h`
**Namespace**: `DomoticsCore::Components::WebUI`

Manages real-time server-to-client communication. Dual-mode, decided at runtime by available heap:

- **SSE mode** (heap >= 20KB): Creates an `AsyncEventSource` at `/api/ui/events`.
- **Polling mode** (heap < 20KB): Clients poll `GET /api/ui/updates` periodically.

### Public Methods

| Method | Signature | Description |
|--------|-----------|-------------|
| `begin` | `void begin(AsyncWebServer* server)` | Initialize. Creates SSE source if heap allows. |
| `loop` | `void loop()` | Expire stale polling clients (10 s timeout), and send one due notice (WiFi first, then layout) once every page has acknowledged the last event. |
| `onPollRequest` | `void onPollRequest()` | Called when a poll request arrives. Increments client count and triggers force update. |
| `isSSEEnabled` | `bool isSSEEnabled() const` | `true` if SSE mode is active. |
| `getClientCount` | `int getClientCount() const` | Total SSE + polling clients. |
| `getSSEClientCount` | `int getSSEClientCount() const` | SSE-only client count. |
| `notifyWiFiNetworkChanged` | `void notifyWiFiNetworkChanged()` | Raise a `wifi_network_changed` event; `loop()` sends it via SSE once every page has acknowledged the last event. |
| `closeAllConnections` | `void closeAllConnections()` | Close each watched SSE page through its own `close()`, never the source's (#591), and reset polling count. A page past `WEBUI_MAX_WS_CLIENTS` is left open. |
| `broadcastSchemaChange` | `void broadcastSchemaChange(const String& componentName)` | Raise a `schema_changed` event when SSE clients are connected; `loop()` sends it once every page has acknowledged the last event. |
| `broadcast` | `void broadcast(const String& message)` | Broadcast a string message via SSE. |
| `broadcast` | `void broadcast(const char* buffer, size_t len)` | Broadcast a buffer via SSE. |
| `shouldSendUpdates` | `bool shouldSendUpdates()` | Returns `true` when the configured interval has elapsed, clients are connected and every watched page has acknowledged the last event; while one has not, it returns `false` and leaves the update due. |
| `anyClientHolding` | `bool anyClientHolding()` | `true` while a page in the `WEBUI_MAX_WS_CLIENTS` watched slots holds an event it has not acknowledged (`packetsWaiting()` above 0). |
| `setUIActionCallback` | `void setUIActionCallback(UIActionCallback cb)` | Set the callback for client-to-server UI actions. |
| `setForceUpdateCallback` | `void setForceUpdateCallback(std::function<void()> cb)` | Set the callback to force a full update. |
| `setAuthGate` | `void setAuthGate(std::function<bool(AsyncWebServerRequest*)> gate)` | Set before `begin()`: the SSE handler runs the gate as a middleware on every connection and answers the same authentication challenge as the API routes when it refuses. `WebUIComponent` passes its `authorize()`. |

### Constants

| Constant | Value | Description |
|----------|-------|-------------|
| `SSE_HEAP_THRESHOLD` | `20000` | Minimum free heap to enable SSE mode. |

---

## WebServerManager

**Header**: `DomoticsCore/WebUI/WebServerManager.h`
**Namespace**: `DomoticsCore::Components::WebUI`

Manages the `AsyncWebServer` instance and static asset serving.

### Public Methods

| Method | Signature | Description |
|--------|-----------|-------------|
| `begin` | `void begin()` | Create the `AsyncWebServer` on the configured port and set up static routes. |
| `start` | `void start()` | Call `server->begin()` to start listening, when `HAL::canOpenServer()` allows it; otherwise leave it to `poll()`. |
| `poll` | `void poll()` | Start a deferred server once a socket can be opened; does nothing after `stop()`. |
| `stop` | `void stop()` | Call `server->end()` if listening, and cancel a deferred start. |
| `getServer` | `AsyncWebServer* getServer()` | Return the raw server pointer. |
| `setAuthHandler` | `void setAuthHandler(std::function<bool(AsyncWebServerRequest*)> handler)` | Set the authentication handler. |
| `registerRoute` | `void registerRoute(const String& uri, WebRequestMethod method, ArRequestHandlerFunction handler)` | Register an HTTP route. |
| `registerChunkedRoute` | `void registerChunkedRoute(const String& uri, WebRequestMethod method, std::function<void(AsyncWebServerRequest*)> handler)` | Register a route for chunked responses. |
| `registerUploadRoute` | `void registerUploadRoute(const String& uri, ArRequestHandlerFunction handler, ArUploadHandlerFunction uploadHandler)` | Register a POST upload route. |
| `hasRoute` | `bool hasRoute(const String& uri, uint8_t method) const` | Whether a route was registered for this path and method through one of the three methods above. |

### Static Asset Serving

The `setupStaticRoutes()` method registers three routes:

| Route | Content | Behavior |
|-------|---------|----------|
| `/` | `index.html` | Heap check: if low memory, serves combined gzip; otherwise serves HTML-only gzip or filesystem. |
| `/style.css` | CSS | Served from PROGMEM gzip or filesystem. |
| `/app.js` | JavaScript | Served from PROGMEM gzip or filesystem. |

---

## WebUIConfig

**Header**: `DomoticsCore/WebUI/WebUIConfig.h`
**Namespace**: `DomoticsCore::Components::WebUI`

Configuration struct using fixed-size `char[]` arrays to avoid heap fragmentation. Re-exported as `DomoticsCore::Components::WebUIConfig` for backward compatibility.

### Fields

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `deviceName` | `char[32]` | `"DomoticsCore Device"` | Display name. |
| `theme` | `char[8]` | `"auto"` | Theme: `"dark"`, `"light"`, or `"auto"`. |
| `port` | `uint16_t` | `80` | HTTP listen port. |
| `enableWebSocket` | `bool` | `true` | Enable SSE/polling real-time updates. |
| `wsUpdateInterval` | `int` | `5000` | SSE broadcast interval in ms. Events go one at a time: the next one (an update, or a WiFi or layout notice) leaves only once every open page has acknowledged the one before, so the slowest page paces them all, and an interval shorter than a page takes to acknowledge an event is not kept. An update that falls due meanwhile stays due and leaves at the first loop pass after the acknowledgement, with the values of that moment. A page past `WEBUI_MAX_WS_CLIENTS` is not waited for. |
| `useFileSystem` | `bool` | `false` | Serve assets from filesystem instead of PROGMEM. |
| `staticPath` | `char[16]` | `"/webui"` | Filesystem path prefix. |
| `primaryColor` | `char[8]` | `"#007acc"` | UI accent color. |
| `enableAuth` | `bool` | `false` | Enable HTTP basic authentication. A non-empty `password` is required: a config that enables authentication with an empty password is applied with `enableAuth` cleared and a warning (`setConfig()`, `begin()`), and the settings card refuses to enable it before a password is set, or to empty the password while it is on. The next settings save then persists the cleared flag. |
| `username` | `char[32]` | `"admin"` | Auth username. |
| `password` | `char[48]` | `""` | Auth password. |
| `authDelayMaxMs` | `uint32_t` | `8000` | Cap of the wait a wrong password puts on its address before its next attempt is read (see `authorize()`). `0` disables the wait. |
| `maxWebSocketClients` | `int` | `3` | Maximum simultaneous clients (adapted at runtime by MemoryManager). |
| `apiTimeout` | `int` | `5000` | API request timeout in ms. |
| `enableCompression` | `bool` | `true` | Enable gzip content encoding. |
| `enableCaching` | `bool` | `true` | Enable HTTP cache headers. |
| `enableCORS` | `bool` | `false` | Send `Access-Control-Allow-Origin: *` (with `-Methods` and `-Headers`) on the WebUI's own JSON routes — not on `/`, the token route, the stream or routes other components register. Never while `enableAuth` is on: authentication wins over the flag, and a warning says so when both are set. No route answers `OPTIONS`, so only simple cross-origin requests (no custom header) go through. |

### Setters

All setters use safe `strncpy` with null-termination and log a warning if the value is truncated:

```cpp
void setDeviceName(const char* v);
void setTheme(const char* v);
void setStaticPath(const char* v);
void setPrimaryColor(const char* v);
void setUsername(const char* v);
void setPassword(const char* v);
```

---

## HAL Layer

**Header**: `DomoticsCore/WebUI_HAL.h`

Platform routing header that includes the correct platform-specific file:

| Platform | File | WS Buffer | Max Providers | Max WS Clients |
|----------|------|-----------|---------------|-----------------|
| ESP32 | `WebUI_ESP32.h` | 8192 B | 32 | 8 |
| ESP8266 | `WebUI_ESP8266.h` | 1024 B | 8 | 2 |
| Native/Stub | `WebUI_Stub.h` | 4096 B | 32 | 8 |

All constants (`WEBUI_WS_BUFFER_SIZE`, `WEBUI_MAX_PROVIDERS`, `WEBUI_MAX_WS_CLIENTS`) can be overridden via compiler defines.

### WebResponse_HAL

**Header**: `DomoticsCore/WebUI/WebResponse_HAL.h`
**Namespace**: `DomoticsCore::HAL::WebResponse`

| Function | Signature | Description |
|----------|-----------|-------------|
| `createProgmemResponse` | `AsyncWebServerResponse* createProgmemResponse(request, code, contentType, data, len)` | Create a response from PROGMEM data, through `beginResponse(code, contentType, data, len)` on both cores (an `AsyncProgmemResponse`, read with `memcpy_P`). |
| `sendGzipResponse` | `void sendGzipResponse(request, contentType, data, len, cacheSeconds = 3600)` | Send gzipped PROGMEM data with `Content-Encoding: gzip` and `Cache-Control`. |

---

## Embedded Assets

**Script**: `DomoticsCore-WebUI/embed_webui.py`
**Output**: `DomoticsCore/Generated/WebUIAssets.h`

The build pre-script minifies and gzip-compresses the frontend source files (`webui_src/index.html`, `webui_src/style.css`, `webui_src/app.js`) into PROGMEM byte arrays:

| Symbol | Description |
|--------|-------------|
| `WEBUI_HTML_GZ` / `WEBUI_HTML_GZ_LEN` | Gzipped HTML (~3.5 KB) |
| `WEBUI_CSS_GZ` / `WEBUI_CSS_GZ_LEN` | Gzipped CSS (~2.4 KB) |
| `WEBUI_JS_GZ` / `WEBUI_JS_GZ_LEN` | Gzipped JS (~9 KB) |
| `WEBUI_COMBINED_GZ` / `WEBUI_COMBINED_GZ_LEN` | Combined HTML+CSS+JS for low-memory mode |

The combined mode inlines CSS and JS into the HTML before compressing, avoiding multiple HTTP connections that can exhaust heap on ESP8266 in AP+STA mode.

---

## REST API Endpoints (Detail)

### `GET /api/ui/schema`

Chunked response streaming the full JSON schema array for all enabled providers. Uses `StreamingContextSerializer` to avoid heap allocation.

### `GET /api/ui/updates`

Returns JSON with system info and all context data:
```json
{
  "system": { "uptime": 12345, "heap": 45000, "clients": 2, "device_name": "My Device" },
  "contexts": { "context_id_1": { ... }, "context_id_2": { ... } }
}
```
Add `?schema=1` to receive the full schema instead of data updates.

### `POST /api/ui/action`

Query params: `contextId`, `field`, `value`. Routes the action to the owning provider's `handleWebUIRequest()`. Requires this boot's CSRF token in the `X-DC-Token` header or a `token` query parameter (SEC-10); fetch it from `GET /api/ui/token`. A request without a valid token is refused `403`.

### `GET /api/ui/token`

Returns `{"token":"..."}` — a per-boot CSRF token the page echoes on every state-changing request. Never carries CORS headers, so cross-origin script cannot read it; that is what makes it a CSRF defence.

> **Integrators:** the token check is opt-in per route. The framework's own state-changing routes call it, but a custom route you register with `registerApiRoute(..., HTTP_POST, ...)` that mutates device state must gate itself — call `webui->checkCsrf(request)` (returns `bool`) and reply `403` when it fails, the same way `/api/ui/action` and `/api/ota/upload` do. A route that only reads state needs nothing.

### `GET <withAPI path>`

A path a context declares with `withAPI()` is served on `GET` by one handler (`DomoticsCore/WebUI/DeclaredApiHandler.h`), so a declared path costs no route of its own. The answer is a JSON object keyed by context id, holding each declaring context's `getWebUIData()`, or `null` when that is empty:

```json
{ "mycomp_status": { "enabled": true }, "mycomp_dash": null }
```

- Several contexts may declare the same path; each appears under its own id.
- Behind `enableAuth` like the other API routes.
- `POST` is not served: writes go through `POST /api/ui/action` with the CSRF token.
- A path that already has an explicit `GET` route (`registerApiRoute` / `registerRoute`) keeps it; the declaration does not shadow it. A route added with `AsyncWebServer::on()` directly is not known to the handler.
- `503` under 4 KB of free heap; `404` when no context declares the path any more.

### `GET /api/ui/context?id=X`

Returns the full schema for a single context.

### `SSE /api/ui/events`

Server-Sent Events stream. Events use type `"message"`. Special events: `schema_changed`, `wifi_network_changed`. The handler matches only a request carrying `Accept: text/event-stream`; anything else falls through to the 404 handler. Behind `enableAuth` like the API routes: an unauthenticated client gets the authentication challenge, and the browser reuses the credentials it holds for the page.

### `GET /api/components`

Returns a JSON array of all registered providers with name, version, enabled/disabled status.

### `POST /api/components/enable`

POST body: `name=ComponentName&enabled=true`. The request is queued and applied by the component's next `loop()`, which calls the component's `begin()` or `shutdown()`, updates the provider registry and broadcasts the schema change; the handler never runs a lifecycle callback on the web server's task. `success` means queued: it is `false` when the queue (four requests) is full or the name is empty or longer than 31 characters, and a name no provider carries is logged and ignored when applied. Disabling `WebUI` is refused at once with a `warning`.

### `GET /api/system/info`

Lightweight JSON: `{ "uptime": ms, "heap": bytes, "clients": count }`. `clients` counts the SSE connections, which is how a browser's stream can be checked from outside: `1` with the page open means the stream is up, `0` means the page fell back to polling. Behind `enableAuth` like its siblings.

---

## Known Deviations

The following files exceed the Constitution VII 800-line file size limit. These are flagged as known deviations and tracked as roadmap items for future refactoring.

| File | Lines | Status |
|------|-------|--------|
| `WebUI.h` | 892 | Planned split into smaller units (server setup, API routes, self-provider) |
| `StreamingContextSerializer.h` | 789 | Planned split (state machine is inherently sequential, but field sub-states could be extracted) |
| `Wifi.h` | 881 | Belongs to DomoticsCore-Wifi; tracked here as cross-component awareness per Constitution VII |

These deviations are accepted under Constitution VII's roadmap provision. Refactoring is planned but deferred to avoid destabilizing the streaming serializer's pause/resume logic and the tightly coupled WebUI server setup.

---

## Resolved (v2.0.1): SSE Broadcast Log Severity

Fixed in v2.0.1: SSE broadcast log level changed from `DLOG_W` to `DLOG_D` (DEBUG). Routine broadcasts no longer pollute WARNING-level output. The low-heap guard (line 874) still correctly uses `DLOG_W`.

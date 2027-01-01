<!-- workline
sources: [DomoticsCore-MQTT/include/DomoticsCore/MQTT.h, DomoticsCore-MQTT/include/DomoticsCore/MQTTEvents.h, DomoticsCore-MQTT/include/DomoticsCore/MQTTWebUI.h, DomoticsCore-MQTT/include/DomoticsCore/MQTT_ESP32.h, DomoticsCore-MQTT/include/DomoticsCore/MQTT_ESP8266.h, DomoticsCore-MQTT/include/DomoticsCore/MQTT_HAL.h, DomoticsCore-MQTT/include/DomoticsCore/MQTT_Stub.h, DomoticsCore-MQTT/include/DomoticsCore/MQTT_impl.h]
checked: e927998
judged: 476b00e
verified: agent:documentalist
weighed: c60e9176a5a9
-->
# DomoticsCore-MQTT -- Technical Reference

> **All development MUST comply with the [DomoticsCore Constitution](../../../.specify/memory/constitution.md).**

---

## Table of Contents

1. [MQTTComponent API](#mqttcomponent-api)
2. [MQTTConfig Struct](#mqttconfig-struct)
3. [Connection State Machine](#connection-state-machine)
4. [QoS Levels and Behavior](#qos-levels-and-behavior)
5. [Message Queuing and Offline Buffering](#message-queuing-and-offline-buffering)
6. [Wildcard Subscription Patterns](#wildcard-subscription-patterns)
7. [TLS/SSL Configuration](#tlsssl-configuration)
8. [JSON Helpers](#json-helpers)
9. [WebUI Provider](#webui-provider)
10. [Event System (MQTTEvents)](#event-system-mqttevents)
11. [EventBus Event Structures](#eventbus-event-structures)
12. [Static Utility Methods](#static-utility-methods)
13. [Statistics and Diagnostics](#statistics-and-diagnostics)
14. [HAL Architecture](#hal-architecture)
15. [Connection Internals](#connection-internals)
16. [Thread Safety](#thread-safety)

---

## MQTTComponent API

`MQTTComponent` extends `IComponent` and lives in namespace `DomoticsCore::Components`.

### Constructor

```cpp
explicit MQTTComponent(const MQTTConfig& config = MQTTConfig());
```

Creates the component. If `config.clientId` is empty, a client ID is auto-generated from the chip ID in the format `{platform}-{chipId}`. If LWT is enabled and `config.lwtTopic` is empty, it defaults to `{clientId}/status`, with each `#` and `+` of the id replaced by `_` (MQTT forbids those wildcards in a topic one publishes to, and a broker refuses the connection): the client id `Tank #2` gives `Tank _2/status`, while the client id itself is sent as typed. An id with neither character keeps `{clientId}/status`, and a `lwtTopic` the application sets is never rewritten.

### Destructor

```cpp
virtual ~MQTTComponent();
```

Disconnects from the broker (if connected) and releases the underlying HAL client.

### IComponent Lifecycle

```cpp
std::vector<Dependency> getDependencies() const override;  // Returns empty -- MQTT has no hard component deps
ComponentStatus begin() override;
void loop() override;
ComponentStatus shutdown() override;
```

**`begin()`** performs the following steps in order:

1. Registers EventBus listeners for `mqtt/publish` and `mqtt/subscribe` (always, even if broker is unconfigured).
2. Sets the PubSubClient message callback.
3. If `config.broker` is empty or `config.enabled` is false, returns `ComponentStatus::Success` without connecting (inactive but ready).
4. Configures the HAL client's server. Keep-alive and buffer size are set at each connection, from the config as it is then.
5. If `config.autoReconnect` is true, calls `connect()`.

**Note on buffer size**: The buffer is set to `MQTT_MAX_PACKET_SIZE` inside `connectInternal()` before every connection attempt, not in `begin()`. This ensures the buffer is always correctly sized after reconnections, since PubSubClient may reset it internally on disconnect.

**`loop()`**:

- If `config.broker` is empty, returns immediately — after announcing the loss, if the component was still `Connected`. Clearing the broker at runtime abandons a live session, and nothing further down would ever report it.
- If connected: calls `mqttClient->loop()`, updates statistics, and processes the offline message queue.
- Otherwise, if the state was still `Connected`, the link went away without `disconnect()` having been called: the state moves to `Disconnected`, a `Connection lost` warning is logged and `mqtt/disconnected` is emitted. This is the only place an involuntary loss is noticed (but for `switchOff()`, below), and it happens before any reconnection attempt — so a reconnection's `mqtt/connected` always arrives after the `mqtt/disconnected` for the loss that preceded it.
- If `config.enabled && config.autoReconnect`: calls `handleReconnection()`.

**`shutdown()`**: Disconnects from the broker if connected.

### Connection Management

```cpp
bool connect();
```

Initiates connection to the MQTT broker. Checks WiFi connectivity first (via `HAL::WiFiHAL::isConnected()`). On success, transitions to `Connected`, resubscribes to all tracked topics, and emits `mqtt/connected`. Returns `false` if WiFi is down or broker is unconfigured.

```cpp
void disconnect();
```

Disconnects from broker, transitions to `Disconnected`, emits `mqtt/disconnected`. This is the
deliberate disconnection only; a link the broker or the network drops is noticed by `loop()`,
which makes the same transition and emits the same event before attempting to reconnect.

```cpp
void switchOff();
```

Leaves the broker and clears `config.enabled`, so neither `setConfig()` nor the reconnection in
`loop()` brings the device back. Unlike `disconnect()`, it also covers a link the broker has
already dropped before `loop()` noticed it: the loss is announced there (`Connection lost`,
`mqtt/disconnected`) and the state moves to `Disconnected`. The settings page's "Enabled" switch
calls it when switched off. Off holds across a WiFi cut and a reboot when the component runs in a `System`: the System asks
for no connection when WiFi connects while `config.enabled` is false, and a stored `mqtt_enabled`
of `false` is applied at start through `switchOff()`, which closes a session `begin()` may have
opened with WiFi already up. `connect()` called directly still connects.

A live session is left with a clean disconnection, after which the broker never sends the Last
Will. So `switchOff()` first hands the client the switch-off message, when one is set, retained,
straight to the client and never through the queue (a message queued after the disconnection
would only leave at the next switch-on). A link the broker already dropped sends nothing.

Off says nothing old at the next switch-on: `switchOff()` empties the publish queue — what
waited for the link, for a busy socket or for the rate limit is dropped, never sent — and, while
off with no session, `publish()` queues nothing and returns `false` (see Message Queuing). A
`setConfig()` with `enabled = false` that stands (no live session) empties the queue too.

```cpp
void setSwitchOffMessage(const String& topic, const String& payload);
const String& getSwitchOffTopic() const;
```

Names the message `switchOff()` sends before leaving a live session. None by default (an empty
topic sends nothing). The HomeAssistant component sets it to its availability topic and
`"offline"`, whether the Last Will is on or off, and clears it in its `shutdown()`.

When `"offline"` (or the will message) reaches the availability topic:

- **The link drops** (broker, network, crash): the broker sends the Last Will, if `enableLWT`.
- **`switchOff()` on a live session** (the page's "Enabled" switch, a stored `mqtt_enabled` of
  `false`): the switch-off message, before the disconnection, Last Will on or off.
- **`disconnect()`, `shutdown()`, a session reopened for a changed setting**: nothing; a reopen
  publishes `"online"` again once connected (through HomeAssistant).

```cpp
void resetReconnect();
```

Resets the reconnection counter, timer, and error state. Call this after changing broker configuration at runtime (e.g., via WebUI) to re-enable auto-retry from the initial delay.

```cpp
bool isConnected() const;
```

Returns `true` only when the HAL client reports `connected()` AND internal state is `MQTTState::Connected`.

```cpp
MQTTState getState() const;
String getStateString() const;
```

Returns the current state as an enum or human-readable string (`"Disconnected"`, `"Connecting"`, `"Connected"`, `"Error"`).

### Publishing

```cpp
bool publish(const String& topic, const String& payload, uint8_t qos = 0, bool retain = false);
```

Publishes a string message. While MQTT is off (`config.enabled` false) with no live session, the message is refused: nothing is queued and the method returns `false`, so nothing stale reaches the broker at switch-on; a session the firmware opened itself with `connect()` while off still publishes. Otherwise, if disconnected, the message is pushed to the offline queue and the method returns `true` (queued). If connected, publishes directly via the HAL client — unless the client's socket is still waiting for the broker to acknowledge earlier data, in which case the message is queued and `loop()` sends it once the socket can take it; while anything is queued, a new message queues behind it, so messages leave in the order they were published. A publish of a packet within the default client buffer therefore never waits on the network: on a slow or lossy link the Arduino cores' `WiFiClient::write()` would otherwise hold `loop()` until the next acknowledgement, up to 1 s per retry on ESP32 and 5 s on ESP8266. The writes PubSubClient makes on its own — the connect packet and the keepalive ping — are not covered.

```cpp
bool publishJSON(const String& topic, const JsonDocument& doc, uint8_t qos = 0, bool retain = false);
```

Serializes an ArduinoJson document to string and delegates to `publish()`.

```cpp
bool publishBinary(const String& topic, const uint8_t* data, size_t length, uint8_t qos = 0, bool retain = false);
```

Publishes raw binary data. Does NOT queue -- returns `false` immediately if disconnected or if the socket cannot take the packet without waiting.

```cpp
bool publishNow(const char* topic, const char* payload, size_t len, bool retain = false);
```

Publishes without queueing and without allocating: the payload goes straight to the client's buffer. Offline, over the publish rate limit, with the socket still waiting for the broker's acknowledgements, larger than the client's buffer (`topic + payload + 7` bytes — PubSubClient's 5-byte header plus the topic length — against `getBufferSize()`, logged), or refused by the client it returns `false` and the message is gone — the shape a periodic sample wants, since one delivered late is wrong. Counts against the same per-second window and statistics as `publish()`, `publishErrors` included. QoS is 0, which is all the client sends.

### Subscribing

```cpp
bool subscribe(const String& topic, uint8_t qos = 0);
```

Subscribes to a topic. If already subscribed to the exact same topic string, returns `true` immediately (idempotent). If disconnected, the subscription is stored internally and will be registered with the broker on next connect. Supports MQTT wildcards (`+`, `#`).

```cpp
bool unsubscribe(const String& topic);
```

Unsubscribes from a specific topic and removes it from the internal tracking list.

```cpp
void unsubscribeAll();
```

Unsubscribes from all tracked topics and clears the subscription list.

```cpp
std::vector<String> getActiveSubscriptions() const;
```

Returns a list of all currently tracked subscription topic strings.

### Configuration

```cpp
void setConfig(const MQTTConfig& cfg);
```

Replaces the current configuration, normalised the way the constructor normalises it:

- An empty `clientId` means the generated one, so a stored empty value never reaches the broker as an empty id (the broker would invent a new id at every connection, and a reconnection would never take over the previous session).
- An empty `lwtTopic` means `{clientId}/status`, each `#` and `+` of the id as `_`, and a `lwtTopic` that was the previous id's default follows a new `clientId`. The default as it was before that cleaning, `{clientId}/status` with the id as typed (what a device saved to flash then), counts as a default too and is replaced by the cleaned one: a broker refuses it when it holds a `#` or `+`. A topic the application named stays.
- `lwtQoS` above 2 is clamped to 2.

Everything the connection carries — broker, port, TLS, keep-alive, credentials, client id and the Last Will fields — is read at connect time, so a configuration applied after `begin()` (which is when persistence applies it) reaches the next session. If one of those fields changes while `Connected` — or while a connection attempt is under way — the next `loop()` closes the session cleanly and opens a new one; other fields change nothing on the wire. A changed `useTLS` or `caCert` rebuilds the client in `loop()` before that reconnection, never from `connect()`, which may run on the web server's task.

**Critical behavior**: if the component is currently `Connected` and the new config has `enabled = false`, the `enabled` flag is forcibly preserved to `true` to prevent silently dropping messages on an active connection; the queue is kept. To switch MQTT off, call `switchOff()` first: the state is then no longer `Connected`, and `enabled = false` stands. When `enabled = false` stands — the link already lost, or never up — the publish queue is emptied, as `switchOff()` does. Also refreshes the PubSubClient server pointer after config change.

```cpp
const MQTTConfig& getConfig() const;
```

Returns a const reference to the current configuration.

```cpp
void setBroker(const String& broker, uint16_t port = 1883);
```

Updates broker address and port in both config and HAL client.

```cpp
void setCredentials(const String& username, const String& password);
```

Updates authentication credentials in config.

---

## MQTTConfig Struct

All fields with their types, defaults, and descriptions:

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `broker` | `String` | `""` | Broker hostname or IP address |
| `port` | `uint16_t` | `1883` | Broker port (1883 plain, 8883 TLS) |
| `useTLS` | `bool` | `false` | Enable TLS/SSL encryption |
| `caCert` | `const char*` | `nullptr` | PEM root CA the broker's certificate must chain to; required by `useTLS`. Not copied: it must outlive the component (a static array) |
| `username` | `String` | `""` | Authentication username (optional) |
| `password` | `String` | `""` | Authentication password (optional) |
| `clientId` | `String` | `""` | Client identifier (auto-generated if empty) |
| `keepAlive` | `uint16_t` | `60` | Keep-alive interval in seconds |
| `enableLWT` | `bool` | `true` | Enable Last Will and Testament |
| `lwtTopic` | `String` | `""` | LWT topic (defaults to `{clientId}/status`, each `#` and `+` of the id as `_`) |
| `lwtMessage` | `String` | `"offline"` | LWT payload |
| `lwtQoS` | `uint8_t` | `1` | LWT QoS level |
| `lwtRetain` | `bool` | `true` | Retain the LWT message |
| `autoReconnect` | `bool` | `true` | Auto-reconnect on disconnect |
| `reconnectDelay` | `uint32_t` | `1000` | Initial reconnection delay in ms |
| `maxReconnectDelay` | `uint32_t` | `30000` | Maximum reconnection delay in ms |
| `maxQueueSize` | `uint16_t` | `100` | Maximum number of queued messages (0 = no count limit; the platform's byte budget still applies). On a full queue, a message published while the link is down makes the oldest messages also published while it was down give way; otherwise the newest is refused. Either is counted and logged with a warning. |
| `publishRateLimit` | `uint8_t` | `10` | Max messages per second (0 = unlimited). Enforced: uses a tumbling 1-second window; messages exceeding the limit are dropped with a warning log. |
| `maxSubscriptions` | `uint8_t` | `50` | Maximum number of subscriptions (0 = unlimited). Enforced: subscription count is checked before subscribing; excess subscriptions are rejected with a warning log. |
| `enabled` | `bool` | `true` | Master enable/disable flag |

**Enforcement details for resource-protection fields**:
> - `maxQueueSize`: `publish()` checks the queue size, and the byte budget, before adding a message. If the queue is at capacity and holds messages published while the link was down, the oldest of those give way, as few as needed, each named in a warning and counted in `publishErrors`, and `publish()` returns `true`. If it cannot make room that way (the queue holds only messages published with the link up, or the message could never be sent), the new message is refused, a warning is logged, and `publish()` returns `false`. Set to `0` to remove the count limit; the byte budget described under Message Queuing still applies.
> - `publishRateLimit`: `publish()` uses a tumbling 1-second window. A counter (`publishCountThisSecond`) resets every 1000 ms. When the counter reaches the limit, further messages within that window are dropped, a warning is logged, and `publish()` returns `false`. Set to `0` for unlimited rate.
> - `maxSubscriptions`: `subscribe()` checks the subscription count before adding. If the limit is reached, the subscription is rejected, a warning is logged, and `subscribe()` returns `false`. Set to `0` for unlimited subscriptions.

---

## Connection State Machine

### States

```
enum class MQTTState {
    Disconnected,   // Not connected -- initial state
    Connecting,     // TCP + MQTT handshake in progress
    Connected,      // Active broker session
    Error           // Connection failed, awaiting retry
};
```

### Transition Diagram

```
                        +----------------+
              -------->| Disconnected   |<--------
             |         +----------------+         |
             |           |            ^            |
             |  connect()|            | disconnect()
             |           v            |            |
             |         +----------------+         |
             |         | Connecting     |         |
             |         +----------------+         |
             |           |            |            |
             |    success|            |failure     |
             |           v            v            |
             |         +----------+ +-------+     |
             |         | Connected| | Error |-----+
             |         +----------+ +-------+   autoReconnect=false
             |                        |
             |                        | timer expired
             |                        | (exponential backoff)
             +------------------------+
                   reconnect attempt
```

### Transition Details

| From | To | Trigger |
|------|----|---------|
| Disconnected | Connecting | `connect()` called (WiFi available, broker configured) |
| Connecting | Connected | Broker sends CONNACK success |
| Connecting | Error | Connection timeout or broker rejection |
| Connected | Disconnected | `disconnect()` or `switchOff()` called, or `loop()` finds the link gone — a broker or network drop, or a broker cleared at runtime |
| Error | Connecting | Reconnection timer fires (if `autoReconnect = true`) |
| Error | Disconnected | `autoReconnect` disabled or component shutdown |

### Exponential Backoff

The reconnection delay doubles after each failure, capped at `maxReconnectDelay`:

```
Attempt 1: 1000 ms
Attempt 2: 2000 ms
Attempt 3: 4000 ms
Attempt 4: 8000 ms
Attempt 5: 16000 ms
Attempt 6+: 30000 ms (capped)
```

On successful connection, the delay resets to `reconnectDelay` (initial value) and `stats.reconnectCount` resets to 0.

---

## QoS Levels and Behavior

| QoS | Name | Delivery Guarantee | Use Case |
|-----|------|--------------------|----------|
| 0 | At most once | Fire-and-forget, no acknowledgment | Telemetry, sensor readings (acceptable loss) |
| 1 | At least once | Broker acknowledges receipt; may deliver duplicates | Commands, state changes |
| 2 | Exactly once | Four-step handshake ensures single delivery | Critical operations (rarely needed on ESP) |

**Note**: on publish, QoS 0 is the only level the component delivers. The `qos` argument of `publish()` is validated and kept for the API's shape, but the client layer has no QoS parameter for publishing and PubSubClient sends every message at QoS 0; the only persistence available is the broker's retained message. On subscribe, the QoS is passed through and the client honours 0 and 1. See `docs/decisions/0001`.

---

## Message Queuing and Offline Buffering

When the component is **disconnected** with MQTT on, calls to `publish()` do not fail. Instead, messages are pushed into an internal `std::vector<QueuedMessage>`:

```cpp
struct QueuedMessage {
    String topic;
    String payload;
    uint8_t qos;
    bool retain;
    bool offline;  // published while the link was down: may give way to a newer message
};
```

**Queue processing** happens in `loop()` when the connection is active. The component iterates through the queue, publishing each message. Successfully published messages are removed; if a publish fails, processing stops (preserving message order) — except for a message that can never succeed: a packet larger than the client's buffer (`topic + payload + 7` against `getBufferSize()`, 768 bytes on ESP8266) is dropped with a warning naming the topic and counted in `publishErrors`, so the messages behind it still go out. `publish()` makes the same check before handing a message to the client, and says which topic it refused.

The queue also holds what a busy socket could not take (see `publish()` above), and it drains only while the client says the socket can take the next packet, so draining never waits on the network either.

**Limits**: two bounds; when either would be passed, a full queue makes room or refuses:

- `config.maxQueueSize` (default 100) bounds the number of messages; `0` removes this bound.
- `HAL::MQTT::kQueueByteBudget` bounds the bytes held, each message counting its topic, its payload and its queue entry: 8 KB on ESP8266, 32 KB on ESP32, overridable with `-DDOMOTICS_MQTT_QUEUE_BYTES=<bytes>`. It always applies: a hundred 500-byte payloads would exhaust an ESP8266's heap long before the count is reached. It counts what the messages carry, not the allocator's overhead or the vector's spare capacity, so the heap a full queue takes is somewhat above it.

Which message goes (#440):

- **Link down** (MQTT on, not connected: lost, or never up since the start): the latest messages are the ones worth sending at return. The oldest messages that were themselves published while the link was down give way, oldest first and as few as needed for the new one to fit in both bounds; each is named in a warning and counted in `publishErrors`, although `publish()` had answered `true` for it. The new message is queued and `publish()` returns `true`. A message published after the link returned, while those still wait, makes them give way the same way.
- **Messages published with the link up** (waiting behind the rate limit or a busy socket) never give way. A queue full of those refuses the newest message: it is dropped with a warning log, counted in `publishErrors`, and `publish()` returns `false`, as does a link-down message when too few link-down messages are queued to make room.
- **A message that can never be sent** — over the byte budget on its own, or a packet over the client buffer (`MQTT_MAX_PACKET_SIZE`) — makes nothing give way: on a full queue it is refused, and `publish()` returns `false`.

With the link up, on a link durably slower than what the application publishes, messages are therefore refused rather than delayed without bound. Monitor `getQueuedMessageCount()` and `getQueuedBytes()` to track the queue.

**MQTT off**: the queue is for a link that will return, not for a switch a person turned off. `switchOff()` (the page's "Enabled" switch) empties it, and so does a `setConfig()` whose `enabled = false` stands; while off with no session, `publish()` queues nothing and returns `false`. At switch-on nothing published before or during the off period leaves: a link lost with MQTT on keeps its queue and sends it, in order, when the link returns. The HomeAssistant component keeps its own last value per entity while the link is down, and sends it after `online` and its discovery at switch-on.

**Important**: `publishBinary()` and `publishNow()` do NOT queue -- they return `false` immediately when offline or when the socket is busy.

---

## Wildcard Subscription Patterns

MQTT wildcards are supported in `subscribe()`; the broker does the matching. `topicMatches()` applies the same rules on the device, for a sketch that routes `EVENT_MESSAGE` by filter:

| Pattern | Meaning | Example Filter | Matches | Does Not Match |
|---------|---------|---------------|---------|----------------|
| `+` | Single level | `home/+/temp` | `home/living/temp` | `home/living/room/temp` |
| `#` | Multi level (must be last) | `home/sensors/#` | `home/sensors/temp`, `home/sensors/a/b` | `home/other` |
| Literal | Exact match | `home/light` | `home/light` | `home/lights` |

The `topicMatches(filter, topic)` static method walks both strings segment by segment without allocating. `+` matches any single segment, empty included; `#` matches all remaining segments and the parent level too (`home/sensors/#` matches `home/sensors`). A filter that opens on a wildcard does not match a topic starting with `$`. A malformed filter (`#` not last, `+` or `#` sharing a level with other characters) and an empty filter or topic match nothing.

---

## TLS/SSL Configuration

TLS is enabled by setting `config.useTLS = true`, `config.caCert` to the PEM of the root CA the broker's certificate chains to, and (typically) `config.port = 8883`. The server is always verified: there is no insecure mode and no fingerprint pinning. With `useTLS` and no `caCert`, `connect()` attempts nothing and `getLastError()` reads `TLS needs a CA certificate`.

```cpp
static const char kBrokerCa[] = R"(-----BEGIN CERTIFICATE-----
...
-----END CERTIFICATE-----
)";

MQTTConfig cfg;
cfg.broker = "broker.lan";
cfg.port = 8883;
cfg.useTLS = true;
cfg.caCert = kBrokerCa;   // kept by pointer: static storage
```

The HAL implementations select the transport at construction time:

- **ESP32**: `WiFiClientSecure` with `setCACert()`, which keeps the pointer. Certificate dates are not checked: the Arduino core's mbedTLS is built without them, so an expired certificate from the right CA is accepted. A known limit, left at the framework's default.

  A connection attempt runs inside `loop()`, which the loop watchdog must see return within `SystemConfig::loopWatchdogSeconds` (30 s by default). `WiFiClientSecure` would wait 30 s for TCP and 120 s for the handshake, so a broker that does not answer restarted the device; the ESP32 client is given shorter limits instead, so an attempt over TLS ends within about 20 s, plus the broker's name lookup. The reconnection backoff (doubling from `reconnectDelay`, 1 s, up to `maxReconnectDelay`, 30 s) counts from the start of an attempt, not its end: while it is shorter than the attempt, the next attempt starts as soon as `loop()` comes round again, so the first ones follow each other at once, each with its own return from `loop()` between them. The limits:

  | Limit | Default | Override at build time |
  |---|---|---|
  | TCP connection (and each TLS write) | 5 000 ms | `DOMOTICS_MQTT_TLS_CONNECT_TIMEOUT_MS` |
  | TLS handshake, once TCP is up | 10 s | `DOMOTICS_MQTT_TLS_HANDSHAKE_TIMEOUT_S` |
  | PubSubClient's wait for CONNACK and for each byte of a packet | 5 s (PubSubClient's own default is 15 s) | `DOMOTICS_MQTT_TLS_SOCKET_TIMEOUT_S` |

  Their sum must stay below `loopWatchdogSeconds`: a lower watchdog, or longer limits, can restart the device again while the broker is down. Plain MQTT keeps the core's defaults (3 s for TCP on ESP32).

  On Arduino cores 3 and later (`espressif32@8.0.0`), the broker's name is looked up through lwIP's `getaddrinfo()`, not the core's `NetworkManager::hostByName()`: that one clears lwIP's DNS cache with no lock the first time a name is asked after the addresses changed (the first join, a Wi-Fi lost and back, a late IPv6 address), and lwIP asserts and restarts the board when the clock's own lookup is under way then (#577). Over TLS the name still goes to `WiFiClientSecure` beside the address, so the certificate is checked against it as before. It prefers IPv4, where the core asks for IPv6 first once an interface has a global IPv6 address. Core 2 and ESP8266 look the name up as before.
- **ESP8266**: `WiFiClientSecure` (BearSSL) with the CA parsed into trust anchors the client owns. Its record buffers are cut to 1 KB each way (`HAL::MQTT::kTlsBufferBytes`): the default 16 KB receive buffer does not fit beside a System, and the smaller one makes BearSSL ask the broker for short records with the max fragment length extension, which the broker must accept (Mosquitto over OpenSSL does). Certificate dates are checked against the system clock, so the handshake fails until NTP has synced.
- **Native stub**: records the flag and the CA pointer; `failTlsForTest()` makes its handshakes fail.

The certificate must name the broker as the device addresses it. Neither TLS library matches an IP address against an `IP:` subject alternative name: a broker reached by address needs that address as a `DNS:` entry too.

A failed handshake puts the library's reason in `getLastError()`, prefixed `TLS: ` — a CA that does not match and a name the certificate does not carry otherwise both read `Connection failed`; a refused TCP connection stays `Connection failed`. On ESP32 a failed name lookup records nothing, so the previous attempt's reason is shown again. A successful connection clears it.

The component constructor passes `config.useTLS` and `config.caCert` to the `MQTTClientImpl` constructor; either changed later through `setConfig()` rebuilds the client before the next connection.

---

## JSON Helpers

```cpp
bool publishJSON(const String& topic, const JsonDocument& doc, uint8_t qos = 0, bool retain = false);
```

Serializes the ArduinoJson document to a `String` using `serializeJson()`, then delegates to the standard `publish()` method. This means JSON publishes benefit from the same offline queuing behavior as string publishes.

For incoming JSON messages, parse the payload from `MQTTMessageEvent`:

```cpp
on<MQTTMessageEvent>("mqtt/message", [](const MQTTMessageEvent& ev) {
    JsonDocument doc;
    if (deserializeJson(doc, ev.payload) == DeserializationError::Ok) {
        float temp = doc["temperature"];
    }
});
```

---

## WebUI Provider

### Class: MQTTWebUI

```cpp
namespace DomoticsCore::Components::WebUI {

class MQTTWebUI : public CachingWebUIProvider {
public:
    explicit MQTTWebUI(MQTTComponent* component);
    void setConfigSaveCallback(std::function<void(const MQTTConfig&)> callback);

    String getWebUIName() const override;   // Returns "MQTT" (from metadata.name)
    String getWebUIVersion() const override; // Returns metadata.version (currently "1.11.2")

    String getWebUIData(const String& contextId) override;
    bool hasDataChanged(const String& contextId) override;
    String handleWebUIRequest(const String& contextId, const String& endpoint,
                              const String& method, const std::map<String, String>& params) override;
};

}
```

### Registration

```cpp
auto* webui = core.getComponent<WebUIComponent>("WebUI");
auto* mqtt = core.getComponent<MQTTComponent>("MQTT");
if (webui && mqtt) {
    auto* provider = new MQTTWebUI(mqtt);
    provider->setConfigSaveCallback([](const MQTTConfig& cfg) {
        // Persist to Storage
    });
    webui->registerProviderWithComponent(provider, mqtt);
}
```

### UI Contexts

#### `mqtt_status` -- Header Status Badge

- **Location**: Dashboard header
- **Real-time interval**: 2000 ms
- **API endpoint**: `/api/mqtt/status`
- **Data fields**: `state` (bool string "true"/"false"), `state_label`, `connected`, `state_code`
- **Change detection**: Only pushes updates when `getStateString()` changes (via `LazyState<String>`)

#### `mqtt_settings` -- Settings Card

- **Location**: Settings tab
- **API endpoint**: `/api/mqtt/settings`
- **Editable fields**: `enabled`, `broker`, `port`, `username`, `password`, `client_id`, `use_tls`, `lwt_enabled`, `lwt_topic`, `lwt_message`
- **POST handling**: Updates config field-by-field; calls `setConfig()`, optionally invokes `onConfigSaved` callback. Toggling `enabled` triggers `connect()` or `switchOff()`.
- **Persistence**: the save callback receives the configuration the component applied (`getConfig()` after `setConfig()`), so a generated client id or a will topic that followed a new id is what gets stored.
- **TLS**: `use_tls` switches the transport. The CA comes with the firmware (`MQTTConfig::caCert`), so turning TLS on without one answers `TLS needs a CA certificate in the firmware` and stores nothing; turning it off is always accepted.
- **Refusals**: `port` is digits only and inside 1..65535 — anything else answers `Invalid port` and stores nothing. A field not in the list above answers `Unknown field` and stores nothing, invoking neither `setConfig()` nor the persistence callback. When a HomeAssistant component was given `availabilityTopic` by the application, the will follows that topic, so a `lwt_topic` edit answers `The Last Will topic is set in the application's code (the HomeAssistant availability topic): it cannot be changed from this page` and stores nothing — also while Home Assistant is off; the topic changes in the application's code. With `availabilityTopic` left empty, HomeAssistant adopts the will's topic, so the edit is saved and the discovery documents follow it at the next connection. An empty `password` means "leave the stored one alone"; an empty `username` clears it.

#### `mqtt_detail` -- Component Detail Card

- **Location**: Component detail view
- **Real-time interval**: 1000 ms
- **API endpoint**: `/api/mqtt/detail`
- **Data fields**: `broker_addr`, `state`, `uptime`, `client_id`, `publish_count`, `receive_count`, `subscription_count`, `queue_size`, `reconnect_count`, `error_count`, `subscriptions` (JSON array)

---

## Event System (MQTTEvents)

Defined in `MQTTEvents.h` under namespace `DomoticsCore::MQTTEvents`:

| Constant | Value | Direction | Description |
|----------|-------|-----------|-------------|
| `EVENT_CONNECTED` | `"mqtt/connected"` | Emitted | Fired after successful broker connection |
| `EVENT_DISCONNECTED` | `"mqtt/disconnected"` | Emitted | Fired once per lost connection, deliberate or not |
| `EVENT_MESSAGE` | `"mqtt/message"` | Emitted | Fired for each incoming message |
| `EVENT_PUBLISH` | `"mqtt/publish"` | Listened | Other components request a publish |
| `EVENT_SUBSCRIBE` | `"mqtt/subscribe"` | Listened | Other components request a subscription |

### Event Flow

```
  Other Component               MQTTComponent                Broker
       |                             |                          |
       |-- emit("mqtt/publish") ---->|                          |
       |                             |-- MQTT PUBLISH --------->|
       |                             |                          |
       |                             |<-- MQTT message ---------|
       |<-- emit("mqtt/message") ----|                          |
       |                             |                          |
       |                             |-- connection established-|
       |<-- emit("mqtt/connected") --|                          |
```

---

## EventBus Event Structures

Defined in `MQTT.h` under namespace `DomoticsCore::Components`:

### Buffer Size Constants

```cpp
constexpr size_t MQTT_EVENT_TOPIC_SIZE = 128;    // Max topic length
constexpr size_t MQTT_EVENT_PAYLOAD_SIZE = 640;   // Max payload (~600 bytes for HA discovery + headroom)
```

### MQTTPublishEvent

```cpp
struct MQTTPublishEvent {
    char topic[128];      // Null-terminated topic
    char payload[640];    // Null-terminated payload
    uint8_t qos = 0;
    bool retain = false;
};
```

Used to request a publish via EventBus. Caller must `strncpy()` strings into the fixed buffers before emitting.

### MQTTSubscribeEvent

```cpp
struct MQTTSubscribeEvent {
    char topic[128];      // Topic filter (supports wildcards)
    uint8_t qos = 0;
};
```

Used to request a subscription via EventBus.

### MQTTMessageEvent

```cpp
struct MQTTMessageEvent {
    char topic[128];      // Received message topic
    char payload[640];    // Received message payload
};
```

Emitted for every incoming MQTT message. Data is copied into these fixed-size buffers and remains valid for the entire event dispatch cycle.

**Why fixed-size buffers?** EventBus uses `memcpy` for value-based event dispatch. Fixed-size char arrays avoid heap allocation and dangling pointer issues.

---

## Static Utility Methods

```cpp
static bool topicMatches(const String& filter, const String& topic);
```

Checks whether a concrete topic matches a filter pattern containing MQTT wildcards. Implementation splits both strings on `/` separators and compares segment-by-segment:

- `+` matches any single segment.
- `#` matches all remaining segments (must be the last segment in the filter).
- Literal segments must match exactly.

Returns `true` for an exact string match or if `filter == "#"`.

---

## Statistics and Diagnostics

### MQTTStatistics Struct

```cpp
struct MQTTStatistics {
    uint32_t connectCount = 0;      // Total successful connections
    uint32_t reconnectCount = 0;    // Consecutive reconnection attempts (resets on success)
    uint32_t publishCount = 0;      // Total messages published
    uint32_t publishErrors = 0;     // Failed publish attempts
    uint32_t receiveCount = 0;      // Total messages received
    uint32_t subscriptionCount = 0; // Current active subscription count
    uint32_t lossCount = 0;         // Links lost without a disconnect() call
    uint32_t uptime = 0;            // Seconds since last connection
    uint32_t lastLatency = 0;       // Last measured latency in ms
};
```

### Diagnostic Methods

```cpp
const MQTTStatistics& getStatistics() const;
size_t getQueuedMessageCount() const;
size_t getQueuedBytes() const;    // against HAL::MQTT::kQueueByteBudget
String getLastError() const;
uint32_t debugLoopCount() const;  // HAL client loop() call count
```

---

## HAL Architecture

The MQTT HAL follows Constitution Principle IX -- all `#ifdef` platform directives are isolated in HAL files.

### Routing Header: `MQTT_HAL.h`

Declares the abstract `MQTTClient` interface and conditionally includes the platform implementation:

```cpp
#if defined(ARDUINO_ARCH_ESP32)
    #include "MQTT_ESP32.h"        // PubSubClient + WiFiClient/WiFiClientSecure
#elif defined(ARDUINO_ARCH_ESP8266) || defined(ESP8266)
    #include "MQTT_ESP8266.h"      // PubSubClient + ESP8266WiFi
#else
    #include "MQTT_Stub.h"         // Mock for native tests
#endif
```

### MQTTClient Interface

```cpp
class MQTTClient {
public:
    virtual bool connect(const char* id, const char* user, const char* pass,
                         const char* willTopic, uint8_t willQoS,
                         bool willRetain, const char* willMessage) = 0;
    virtual void disconnect() = 0;
    virtual bool loop() = 0;
    virtual bool publish(const char* topic, const uint8_t* payload,
                         unsigned int length, bool retained) = 0;
    virtual bool subscribe(const char* topic, uint8_t qos) = 0;
    virtual bool unsubscribe(const char* topic) = 0;
    virtual void setServer(const char* domain, uint16_t port) = 0;
    virtual void setCallback(void (*callback)(char*, uint8_t*, unsigned int)) = 0;
    virtual void setKeepAlive(uint16_t keepAlive) = 0;
    virtual bool setBufferSize(uint16_t size) = 0;
    virtual uint16_t getBufferSize() = 0;
    virtual int state() = 0;
    virtual bool connected() = 0;
    virtual uint32_t getLoopCallCount() const { return 0; }
    virtual bool canWrite(size_t packetLength) { return true; }
};
```

`canWrite(packetLength)` says whether a packet of that length can be handed to the network stack without waiting for the broker's acknowledgements. ESP32 asks lwIP with a zero-timeout `select()` on the socket; ESP8266 compares `WiFiClient::availableForWrite()` with the packet length, or with the whole send buffer (`TCP_SND_BUF`) for a packet larger than that; both answer `true` over TLS, where the socket is not reachable. The native stub exposes a `writable` flag.

### Platform Buffer Sizes

Each platform defines `MQTT_MAX_PACKET_SIZE` before including PubSubClient:

| Platform | `MQTT_MAX_PACKET_SIZE` | Rationale |
|----------|------------------------|-----------|
| ESP32 | 2048 | ~520KB RAM allows larger buffers |
| ESP8266 | 768 | ~80KB RAM; sized for HA discovery payloads (~600 bytes) |
| Native | 1024 | Moderate size for testing |

---

## Connection Internals

The private `connectInternal()` method handles the actual TCP+MQTT handshake. It performs the following before each attempt:

1. **Refreshes the PubSubClient server pointer** -- defensive measure against dangling `const char*` after config changes.
2. **Sets buffer size** to `MQTT_MAX_PACKET_SIZE` -- prevents silent buffer downgrades after reconnections.
3. **Calls `HAL::Platform::yield()`** before and after the blocking PubSubClient `connect()` call. That lets other tasks run and feeds the ESP8266 software watchdog, but it does not feed the ESP32 loop watchdog (`SystemConfig::loopWatchdogSeconds`, 30 s by default): the attempt blocks `loop()` for its whole length, which the client's own limits keep shorter than that (see [TLS/SSL Configuration](#tlsssl-configuration)).

The method branches into four code paths depending on whether LWT and authentication credentials are configured, all delegating to the HAL `connect()` interface.

---

## Thread Safety

The MQTT component is **NOT thread-safe**. All methods must be called from the same task/thread (typically the Arduino `loop()` task). If multi-task access is required, protect calls with FreeRTOS mutexes externally.

The static `instance` pointer used for the PubSubClient callback is set in the constructor and cleared in the destructor. Only one `MQTTComponent` instance may exist at a time.

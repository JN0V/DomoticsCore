<!-- workline
sources: []
-->

# 0001 — `publish()` defers, it never drops; and QoS 0 is the ceiling

**Status**: accepted
**Date**: 2026-09-14

## Context

`MQTTComponent::publish()` accepts a QoS argument, validates it (values
above 2 are clamped, with a warning), and the wire ignores it: the HAL's
`publish()` has no QoS parameter, and PubSubClient publishes at QoS 0 only —
its `publish()` signature carries `retained`, nothing else. `subscribe()` is
different: the HAL passes the QoS through, and the client honours 0 and 1.
The observability design of 2026-09-05 prescribed a "retained QoS 1" crash
record; the code could not deliver it and the sentence was corrected rather
than the client replaced.

The rate limiter (`publishRateLimit`, 10 messages per tumbling second)
used to *discard* what exceeded it. Measured on a live broker on 2026-08-26
(BUG-29): a device declaring twelve Home Assistant entities lost the
configs of the last three, order-dependently and silently — the discovery
path is fire-and-forget across the EventBus, so no return value could have
carried the refusal back. The offline path already queued into
`messageQueue`, bounded by `maxQueueSize`, and drained it on every connected
`loop()`.

## Decision

With the link up, `publish()` never drops a message the caller handed it:
over the rate limit it queues, exactly as it does offline, and returns
`true`; the queue governs the wire at the sustained rate. One exception is a message
that can never be sent — a packet larger than the client's buffer
(`topic + payload + 7` against `getBufferSize()`, 768 bytes on ESP8266),
which is dropped where it is detected, named in a warning and counted in
`publishErrors` (BUG-39), because retrying it forever held everything queued
behind it. The other is MQTT switched off, which is not a deferral (#438): off, `switchOff()`
and a `setConfig()` whose `enabled = false` stands empty the queue, and
`publish()` with no live session queues nothing and returns `false`, so a
person who switched MQTT off hears nothing old at switch-on. A link lost
with MQTT on still queues, and its messages leave when it returns. The
third is a full queue during a link loss (#440): a message published while
the link is down gives way to a newer one, the oldest first and as few as
needed. It is named in a warning and counted in `publishErrors`, and
`publish()` had answered `true` for it. A message published with the link
up never gives way: a queue full of those refuses the newest, and
`publish()` answers `false`.
QoS 0 is the only delivery the component offers on publish; the
parameter is kept for the API's shape and for `subscribe()`, and the
documentation says so instead of promising acknowledgements.

## Consequences

A caller can burst a connect's worth of messages and lose none; the cost is
that a message may leave later than it was handed over, and a caller that
needs *now-or-never* uses `publishNow()`, which does not queue and returns
`false`. Offline, `maxQueueSize` and the platform's byte budget
(`HAL::MQTT::kQueueByteBudget`) are the bounds, not the rate limit, and the
side of them that arrives at return is the latest messages: what the device
says now, its `online` among them, rather than what it said when the link
went. Retained
delivery ("the broker keeps the last one") is the only persistence available;
"at least once" is not, and a design that needs it needs another client.
The drain loop must not call a function that re-queues into the vector it
iterates — it checks the limit itself and stops for the next `loop()`.

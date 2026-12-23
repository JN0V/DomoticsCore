<!-- workline
sources: []
verified: agent:documentalist
-->
# 0003 — the EventBus queue is bounded by bytes, not by a count of entries

**Status**: accepted
**Date**: 2026-09-18

## Context

`EventBus::enqueue()` capped the queue at 32 entries and dropped the oldest to
make room. That 32 was a stand-in for bytes: it exists because an
`MQTTPublishEvent` is 830 B and 32 of them is about what a device can afford to
hold. Applied to a 4-byte event it does not measure the resource it protects.

Nothing drains the queue between the first component `begin()` and the first
`Core::loop()`, and a FullStack application emits about forty events in that
window. Measured on a bench ESP32: eight were dropped at every boot. They were
harmless by an accident of ordering — the survivors happened to be the ones with
subscribers — and ten more emissions would have silently unsubscribed a device
from its own MQTT commands.

Three alternatives were measured and rejected. **Not queueing an event with no
subscriber** breaks the documented `on("component/ready", …)` pattern, since
subscribers are posted after the emission. **Draining at "safe" points inside
`begin()`** has no point at which sketch subscribers exist, and trips the
`assert(!dispatching_)` if a handler subscribes. **Leaving the queue unbounded
during `begin()`** is an undefined bound, which is the constraint this had to
respect in the first place.

## Decision

One thing changes: the unit of the bound. `QueueCost` models what a queued event
costs the heap — a deque slot, a payload block, a topic block — and the queue
holds `kBudgetBytes`, which is 32 events the size of an `MQTTPublishEvent`. The
oldest are evicted until a new event fits. An event larger than the whole budget
is refused, counted and named rather than emptying the queue for nothing, and a
second bound of 256 entries guards against the model drifting from the allocator.

The model takes the **shape** of the allocator, and its constants are **platform
constants** measured on the boards. That is what makes it safe to tighten: the
shape being right, each constant holds its measured value. A single
cross-platform set was tried and could not hold the memory constraint — it
overcharges the *reference* event, which inflates the budget rather than
protecting anything, while being exact for the classes that actually fill it. An
unmeasured target takes a conservative set.

**It is not an upper bound.** This record said "an upper bound by equality on the
target that runs it" until a full queue was weighed against the heap: 32
reference events cost 29 096 B on an ESP32-C3 against 28 192 modelled, and
29 064 B on a nodemcuv2 against 28 576 — 2 to 3 % under on both. The per-event
constants reproduced the allocator exactly for the event of that day (see below:
it has since grown); something outside them does not, and
one measurement per board does not say whether the residue is per-event or a
fixed per-queue cost. The budget is a close estimate of the heap the queue holds,
not a ceiling on it, and the sentence that claimed otherwise was written before
anything compared the two.

**Meant as a bound again, by a residue term (TEST-10); not yet shown on a
board.** What is measured: most of that residue was the probe's own, its 830 B
payload vector allocated after the baseline, 848 B on the ESP32-C3 and 840 B on
the nodemcuv2. Taken out, with the deque's chunk staircase, both weighings leave
the same 56 B outside the per-event constants. Those weighings date from
2026-09-19, before `QueuedEvent` gained `countedPending` (2026-09-27): the event
they weighed was 32 B on an ESP32 and 28 B on an ESP8266.

What is computed: today the compiler gives 36 B on an esp32dev and an esp32c3
(14 a deque chunk) and 32 B on a nodemcuv2 (16 a chunk), so `kDequeNodeBytes` is
now a chunk of today's event over its slots, rounded up: 38 B on an ESP32, 33 B
on an ESP8266, no longer the 33 and 29 weighed. `EventBus.h` asserts it against
`sizeof(QueuedEvent)` on the measured targets, so the next field added to the
event does not compile until it is redone. `QueueCost::of()` also charges the
56 B as `kResidue`, a platform constant of 4 B an event: 64 B at half the
budget, 128 B at full. Computed from those figures, the model is above the heap
at both fill levels whether the 56 B is per queue or per event; that the 56 B
still holds for today's larger event is assumed, not weighed. The default budget
grows with it, to 26 560 B on an ESP32 and 26 912 B on an ESP8266 (26 272 B and
26 656 B before), still 32 reference events.

What is still to be done: the board suite
`DomoticsCore-Core/test/test_eventbus_heap_board` asserts that bound, and that
the model overstates by no more than its residue term past the staircase, at
half and full budget. It has not yet been run on an esp32dev, a nodemcuv2 or an
esp32c3; until it has, the bound is a computation, not a measurement.

## Consequences

The boot burst costs about 6 KB against a 28 KB budget and loses nothing. The
worst case is what it always was — 32 reference events — so no device holds more
than before. A burst of *small* events is no longer truncated at 32, which is a
visible behaviour change and is announced at the top of the release entry.

This does not fix the MQTT connect burst. That one is made of full-size events,
and its cliff is where it was, one entity further out; shrinking it is LO-2's
job, not this one.

**What the bound does not cover**: the sticky store. `publishSticky` keeps the
last payload per topic in `lastByTopic`, its payload-less overload empties the
vector and keeps the key, and only `reset()` erases the map. That store grows
with the number of distinct sticky topics and no budget counts it. Filed as
MEM-8; the title of this record is about the queue.

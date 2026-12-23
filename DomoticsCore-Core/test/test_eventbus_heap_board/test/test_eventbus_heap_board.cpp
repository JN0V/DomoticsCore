/**
 * @file test_eventbus_heap_board.cpp
 * @brief TEST-10: the EventBus byte model against a board's heap.
 *
 * Every other suite takes its expected values from QueueCost::of() or from
 * kBudgetBytes: they test the model, not the silicon, and a kNode set to 12 or
 * a kOverhead set to 0 leaves them green. This suite fills the queue on a board
 * with reference events, never drained, and confronts getQueuedBytes() with the
 * free heap the fill took. It is the fill block of
 * tools/on-device/probes/allocator-shape, turned into assertions.
 *
 * Two fill levels, half the budget and the whole of it. Each asserts that the
 * model is
 *   - an upper bound: the heap never gives more than getQueuedBytes() says, or
 *     the budget lets the queue take more than it was sized for; and
 *   - not a loose one: once the deque's chunk staircase is taken out, it
 *     overstates the heap by no more than its own residue term and 32 B of
 *     rounding, or the budget holds fewer events than the board could. The
 *     staircase is computed from libstdc++'s deque and sizeof(QueuedEvent),
 *     never from QueueCost, so a drifted kNode or kOverhead is not absorbed.
 * Both points print measured, modelled and their difference: a difference that
 * stays the same from half to full is a per-queue term, one that doubles is a
 * per-event term.
 */
#include <unity.h>
#include <Arduino.h>
#include <string.h>
#include <vector>
#include <DomoticsCore/EventBus.h>
#include <DomoticsCore/Platform_HAL.h>

using namespace DomoticsCore;
using namespace DomoticsCore::Utils;

// The reference event QueueCost sizes the budget with: a 770 B payload on a
// 12-character topic. Published through the const char* overload, so no
// temporary String is on the heap while it is sampled.
static const char*  kTopic   = "mqtt/publish";
static const size_t kPayload = 770;

static EventBus bus;

static uint32_t freeHeap() { return HAL::Platform::getAllocatableFreeHeap(); }

static size_t referenceEvents() { return QueueCost::kBudgetBytes / QueueCost::kReference; }

// libstdc++'s deque: a chunk holds 512 / sizeof(T) elements, and push_back
// allocates the next chunk when it fills the last slot of the current one. From
// a fresh deque, whose first chunk is in the baseline, n pushes allocate n / E
// chunks; the n % E events past the last one are charged kNode by the model and
// cost the heap nothing yet. Each is allowed what its share of a chunk weighs:
// sizeof(QueuedEvent), and 1 B for its share of the chunk's block header.
static const size_t kPerChunk =
    sizeof(EventBus::QueuedEvent) < 512 ? 512 / sizeof(EventBus::QueuedEvent) : 1;
static long staircase(size_t n) {
    return (long)((n % kPerChunk) * (sizeof(EventBus::QueuedEvent) + 1));
}
// What kNode's whole-byte rounding leaves over 32 events (an ESP8266 slot is
// 28.4 B, charged 29), plus the residue the heap may not show at all.
static const long kRounding = 32;

struct Fill {
    size_t   events;
    uint32_t modelled;   // getQueuedBytes() once filled
    long     measured;   // free heap before the fill minus free heap after it
    long     residue;    // free heap before the fill minus free heap after the drain
    uint32_t dropped;
};

// N reference events, never drained while the heap is sampled, then drained.
static Fill fill(size_t n) {
    std::vector<uint8_t> payload(kPayload, 0x5A);   // allocated before the first sample
    bus.reset();                                    // a fresh deque: its map and first chunk
    for (int i = 0; i < 8; ++i) bus.poll();         // are in the baseline, as in any firmware
    delay(10);

    Fill f{};
    f.events = n;
    const uint32_t before = freeHeap();
    for (size_t i = 0; i < n; ++i) bus.publish(kTopic, payload.data(), payload.size());
    const uint32_t afterFill = freeHeap();
    f.modelled = bus.getQueuedBytes();
    f.dropped  = bus.getDroppedCount();

    for (size_t i = 0; i < n + 8; ++i) bus.poll();  // maxPerPoll is 8: more than enough
    const uint32_t afterDrain = freeHeap();

    f.measured = (long)before - (long)afterFill;
    f.residue  = (long)before - (long)afterDrain;

    Serial.printf("[%s] %u reference events: measured %ld B, modelled %u B, "
                  "model - measured %ld B, residue after drain %ld B\n",
                  DOMOTICS_PLATFORM_NAME, (unsigned)n, f.measured, (unsigned)f.modelled,
                  (long)f.modelled - f.measured, f.residue);
    return f;
}

static void assertModelBoundsTheHeap(size_t n) {
    const Fill f = fill(n);
    char msg[160];

    // The instrument first: the queue holds what it was given, so the fill's
    // heap is the queue's and getQueuedBytes() is the model of exactly n events.
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, f.dropped, "the fill evicted: it overran the budget");
    TEST_ASSERT_EQUAL_UINT32_MESSAGE((uint32_t)(n * QueueCost::kReference), f.modelled,
                                     "getQueuedBytes() is not n reference events");
    snprintf(msg, sizeof(msg), "the drain did not give the fill back (residue %ld B of %ld B): "
             "the measured delta is not the queue's", f.residue, f.measured);
    TEST_ASSERT_TRUE_MESSAGE(f.residue < (long)QueueCost::kReference / 4, msg);

    // An upper bound: the heap the queue took is no more than the model says.
    snprintf(msg, sizeof(msg), "%u events: the heap took %ld B, the model says %u B: "
             "the model is under by %ld B",
             (unsigned)n, f.measured, (unsigned)f.modelled, f.measured - (long)f.modelled);
    TEST_ASSERT_TRUE_MESSAGE(f.measured <= (long)f.modelled, msg);

    // Not a loose one: past the deque's staircase, the model overstates by no
    // more than what its residue term charges and kRounding. On an ESP32 the
    // staircase is nil at both levels (16 events a chunk); on an ESP8266 it is
    // 16 and 14 slots (18 a chunk).
    const long over   = (long)f.modelled - f.measured - staircase(n);
    const long margin = (long)(n * QueueCost::kResidue) + kRounding;
    snprintf(msg, sizeof(msg), "%u events: the model says %u B, the heap took %ld B: "
             "over by %ld B past a %ld B staircase, the margin is %ld B",
             (unsigned)n, (unsigned)f.modelled, f.measured, over, staircase(n), margin);
    TEST_ASSERT_TRUE_MESSAGE(over <= margin, msg);
}

void setUp() {}
void tearDown() {}

// The event this suite publishes is the one the budget is sized with.
void test_the_published_event_is_the_reference_event() {
    TEST_ASSERT_EQUAL_UINT32((uint32_t)QueueCost::kReference,
                             (uint32_t)QueueCost::of(kPayload, strlen(kTopic)));
    TEST_ASSERT_TRUE_MESSAGE(referenceEvents() >= 4, "the budget holds too few events for two fill levels");
    // The residue term is what a full queue was weighed to take beyond its
    // blocks, 56 B on an ESP32-C3 and a nodemcuv2: spread over half the budget's
    // events, so that a half-full queue is bounded too.
    TEST_ASSERT_TRUE_MESSAGE((referenceEvents() / 2) * QueueCost::kResidue >= 56,
                             "the residue term no longer covers the 56 B a full queue was weighed at");
}

void test_half_full_queue_model_bounds_the_heap() {
    assertModelBoundsTheHeap(referenceEvents() / 2);
}

void test_full_queue_model_bounds_the_heap() {
    assertModelBoundsTheHeap(referenceEvents());
}

void setup() {
    Serial.begin(115200);
    delay(2500);

    Serial.println("\n===== EventBus byte model against the heap (TEST-10) =====");
    Serial.printf("platform: %s  kNode=%u kOverhead=%u kSsoChars=%u kResidue=%u measured-shape=%d\n",
                  DOMOTICS_PLATFORM_NAME, (unsigned)QueueCost::kNode, (unsigned)QueueCost::kOverhead,
                  (unsigned)QueueCost::kSsoChars, (unsigned)QueueCost::kResidue,
                  (int)HAL::Platform::AllocatorShape::kMeasured);
    Serial.printf("sizeof(QueuedEvent)=%u: %u events a deque chunk\n",
                  (unsigned)sizeof(EventBus::QueuedEvent), (unsigned)kPerChunk);
    Serial.printf("budget %u B = %u reference events of %u B; sizeof(EventBus)=%u free=%lu\n",
                  (unsigned)QueueCost::kBudgetBytes, (unsigned)referenceEvents(),
                  (unsigned)QueueCost::kReference, (unsigned)sizeof(EventBus),
                  (unsigned long)freeHeap());

    UNITY_BEGIN();
    RUN_TEST(test_the_published_event_is_the_reference_event);
    RUN_TEST(test_half_full_queue_model_bounds_the_heap);
    RUN_TEST(test_full_queue_model_bounds_the_heap);
    UNITY_END();
}

void loop() { delay(1000); }

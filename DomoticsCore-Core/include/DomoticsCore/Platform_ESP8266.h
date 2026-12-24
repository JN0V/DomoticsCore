#ifndef DOMOTICS_CORE_PLATFORM_ESP8266_H
#define DOMOTICS_CORE_PLATFORM_ESP8266_H

/**
 * @file Platform_ESP8266.h
 * @brief ESP8266-specific platform utilities for DomoticsCore.
 *
 * This file contains ESP8266-specific implementations of platform utilities.
 * It is included by Platform_HAL.h when compiling for ESP8266.
 *
 * Common Arduino utilities are provided by Platform_Arduino.h.
 */

#if DOMOTICS_PLATFORM_ESP8266

// ESP8266-specific resource limits (must be defined before Platform_HAL.h fallback)
// Console history, in lines: 20 lines of 120 characters hold 3.4 KB on a nodemcuv2,
// of the ~20 KB a stack with WiFi and MQTT leaves free.
#define DOMOTICS_LOG_BUFFER_SIZE 20
// The intake the platform's own log lines land in before loop() drains them.
#define DOMOTICS_CORE_LOG_SLOTS 4
#define DOMOTICS_CORE_LOG_LINE 128

#include "Platform_Arduino.h"
#include <bearssl/bearssl_hash.h>

#include <new>      // std::nothrow (crash nothrow, OBS-4)
extern "C" {
#include <user_interface.h>
#include <osapi.h>  // os_get_random() — hardware RNG for the WebUI CSRF token
extern void* umm_last_fail_alloc_addr;   // heap.cpp: the last allocation that returned NULL (OBS-4)
extern int umm_last_fail_alloc_size;
}

// ESP8266 logging macros (ESP32 has these built-in)
// Use printf_P + PSTR to keep format strings in Flash instead of DRAM
#define log_e(fmt, ...) Serial.printf_P(PSTR("[E] " fmt "\n"), ##__VA_ARGS__)
#define log_w(fmt, ...) Serial.printf_P(PSTR("[W] " fmt "\n"), ##__VA_ARGS__)
#define log_i(fmt, ...) Serial.printf_P(PSTR("[I] " fmt "\n"), ##__VA_ARGS__)
#define log_d(fmt, ...) Serial.printf_P(PSTR("[D] " fmt "\n"), ##__VA_ARGS__)
#define log_v(fmt, ...) Serial.printf_P(PSTR("[V] " fmt "\n"), ##__VA_ARGS__)

// Helper: snprintf with PROGMEM format string (snprintf_P doesn't exist on ESP8266)
// Used by DLOG macros (Logger.h) and DSNPRINTF_P (Platform_HAL.h)
#include <stdarg.h>
static inline int _dlog_snprintf_P(char* buf, size_t size, PGM_P fmt, ...)
    __attribute__((format(printf, 3, 4)));
static inline int _dlog_snprintf_P(char* buf, size_t size, PGM_P fmt, ...) {
    va_list args;
    va_start(args, fmt);
    int ret = vsnprintf_P(buf, size, fmt, args);
    va_end(args);
    return ret;
}

// DLOG platform abstraction: format string goes to PROGMEM, buffer reduced for RAM savings
#define DLOG_SNPRINTF(buf, size, fmt, ...) _dlog_snprintf_P(buf, size, PSTR(fmt), ##__VA_ARGS__)
#define DOMOTICS_DLOG_BUF_SIZE 128
// General PROGMEM snprintf for non-DLOG use (WebUI JSON, etc.)
#define DSNPRINTF_P(buf, size, fmt, ...) _dlog_snprintf_P(buf, size, PSTR(fmt), ##__VA_ARGS__)

namespace DomoticsCore {
namespace HAL {
namespace Platform {

// =============================================================================
// ESP8266-Specific: Logging Initialization
// =============================================================================

/**
 * @brief Initialize logging system for ESP8266
 */
inline void initializeLogging(long baudrate = 115200) {
    Serial.begin(baudrate);
    delayMs(500);
}

// =============================================================================
// ESP8266-Specific: Chip Information
// =============================================================================

/**
 * @brief Format chip ID as hexadecimal string for ESP8266
 */
inline String formatChipIdHex() {
    uint32_t chipid = ESP.getChipId();
    return String(chipid, HEX);
}

/**
 * @brief Get chip model/ID for ESP8266
 */
inline String getChipModel() {
    return "ESP8266";
}

/**
 * @brief Get chip revision for ESP8266 (not available)
 */
inline uint8_t getChipRevision() {
    return 0;
}

/**
 * @brief Get unique chip ID for ESP8266
 */
inline uint64_t getChipId() {
    return ESP.getChipId();
}

/**
 * @brief Fill a buffer with cryptographically-usable random bytes (ESP8266).
 *
 * Uses the SDK hardware RNG via os_get_random(). NOT Arduino's random(), which
 * WMath.cpp downgrades to a millis-seeded rand() as soon as any sketch calls
 * randomSeed() — unusable for a CSRF token. Used by the WebUI per-boot token.
 */
inline void getRandomBytes(void* buf, size_t len) {
    os_get_random(static_cast<unsigned char*>(buf), len);
}

/**
 * @brief Get free heap memory for ESP8266
 */
inline uint32_t getFreeHeap() {
    return ESP.getFreeHeap();
}

/**
 * @brief Get CPU frequency in MHz for ESP8266
 */
inline uint32_t getCpuFreqMHz() {
    return ESP.getCpuFreqMHz();
}

/**
 * @brief Software reset for ESP8266
 */
// OBS-3: one hook the recorder installs so a restart the firmware asks for is
// marked as its own; defined in FlightRecorder.cpp.
typedef void (*RestartHook)();
bool installRestartHook(RestartHook hook);
RestartHook restartHook();
inline void restart() {
    if (restartHook()) restartHook()();
    ESP.restart();
}

/**
 * @brief Get chip temperature for ESP8266
 * @return NAN (temperature sensor not available on ESP8266)
 */
inline float getTemperature() {
    return NAN;
}

// =============================================================================
// ESP8266-Specific: System Information (Extended)
// =============================================================================

/**
 * @brief Get total heap size for ESP8266
 * @note ESP8266 doesn't provide a direct API, return typical value
 */
inline uint32_t getTotalHeap() {
    return 81920;  // ~80KB typical for ESP8266
}

/**
 * @brief Get minimum free heap ever recorded for ESP8266
 * @note ESP8266 doesn't track this, return current free heap
 */
inline uint32_t getMinFreeHeap() {
    return ESP.getFreeHeap();
}

/**
 * @brief Get maximum allocatable block size for ESP8266
 */
inline uint32_t getMaxAllocHeap() {
    return ESP.getMaxFreeBlockSize();
}

/**
 * @brief Get flash chip size for ESP8266
 */
inline uint32_t getFlashSize() {
    return ESP.getFlashChipSize();
}

/**
 * @brief Get sketch (program) size for ESP8266
 */
inline uint32_t getSketchSize() {
    return ESP.getSketchSize();
}

/**
 * @brief Get free sketch space for ESP8266
 */
inline uint32_t getFreeSketchSpace() {
    return ESP.getFreeSketchSpace();
}

/**
 * @brief MD5 of the running firmware image, as hex, for ESP8266
 *
 * Hashes the whole running image the first time (the core keeps the result),
 * so it tells the firmware that runs from another one flashed since.
 */
inline String getSketchMD5() {
    return ESP.getSketchMD5();
}

// =============================================================================
// ESP8266-Specific: Reset Reason
// =============================================================================

/**
 * @brief Reset reason codes (platform-agnostic)
 */
enum class ResetReason : uint8_t {
    Unknown = 0,
    PowerOn = 1,
    External = 2,
    Software = 3,
    Panic = 4,
    IntWatchdog = 5,
    TaskWatchdog = 6,
    Watchdog = 7,
    DeepSleep = 8,
    Brownout = 9,
    SDIO = 10
};

/**
 * @brief Get reset reason for ESP8266
 */
inline ResetReason getResetReason() {
    struct rst_info* resetInfo = ESP.getResetInfoPtr();
    if (resetInfo) {
        switch (resetInfo->reason) {
            case REASON_DEFAULT_RST:      return ResetReason::PowerOn;
            case REASON_WDT_RST:          return ResetReason::Watchdog;
            case REASON_EXCEPTION_RST:    return ResetReason::Panic;
            case REASON_SOFT_WDT_RST:     return ResetReason::TaskWatchdog;
            case REASON_SOFT_RESTART:     return ResetReason::Software;
            case REASON_DEEP_SLEEP_AWAKE: return ResetReason::DeepSleep;
            case REASON_EXT_SYS_RST:      return ResetReason::External;
            default:                      return ResetReason::Unknown;
        }
    }
    return ResetReason::Unknown;
}

/**
 * @brief Get human-readable reset reason string
 */
inline String getResetReasonString(ResetReason reason) {
    // Store strings in flash memory (PROGMEM) to save RAM on ESP8266
    switch (reason) {
        case ResetReason::PowerOn:      return F("Power-on");
        case ResetReason::External:     return F("External reset");
        case ResetReason::Software:     return F("Software reset");
        case ResetReason::Panic:        return F("Panic/Exception");
        case ResetReason::IntWatchdog:  return F("Interrupt watchdog");
        case ResetReason::TaskWatchdog: return F("Task watchdog");
        case ResetReason::Watchdog:     return F("Other watchdog");
        case ResetReason::DeepSleep:    return F("Deep sleep wake");
        case ResetReason::Brownout:     return F("Brownout");
        case ResetReason::SDIO:         return F("SDIO reset");
        default:                        return F("Unknown");
    }
}

/**
 * @brief Check if reset reason indicates an unexpected/crash reset
 */
inline bool wasUnexpectedReset(ResetReason reason) {
    return reason == ResetReason::Panic ||
           reason == ResetReason::IntWatchdog ||
           reason == ResetReason::TaskWatchdog ||
           reason == ResetReason::Watchdog ||
           reason == ResetReason::Brownout;
}

// =============================================================================
// Post-mortem diagnostics (OBS-1, OBS-2, OBS-7)
// =============================================================================

/**
 * @brief Exception registers the SDK preserved across the last reset.
 *
 * ESP8266 only. `valid` is true when the reset was an exception or a
 * watchdog (SDK reasons 1-3); `epc1` then locates the fault, or the loop the
 * watchdog interrupted, through `xtensa-lx106-elf-addr2line -e firmware.elf`.
 * An abort(), an assert and an out-of-memory `new` reach the next boot as
 * ResetReason::Software with nothing here — measured 2026-09-05 (OBS-2).
 */
struct ResetDetail {
    uint32_t exccause = 0, epc1 = 0, epc2 = 0, epc3 = 0, excvaddr = 0, depc = 0;
    bool valid = false;
};

/** @brief What the ESP32 core dump partition holds; unsupported elsewhere (OBS-1). */
struct CoreDumpStatus {
    bool supported = false;        // the platform can hold a core dump at all
    bool partitionPresent = false; // a `coredump` partition exists in the table
    bool dumpPresent = false;      // a dump from a previous panic is waiting in it
    uint32_t size = 0;             // its size in bytes
};

inline ResetDetail getResetDetail() {
    ResetDetail d;
    struct rst_info* ri = ESP.getResetInfoPtr();
    if (ri && ri->reason >= REASON_WDT_RST && ri->reason <= REASON_SOFT_WDT_RST) {
        d.exccause = ri->exccause; d.epc1 = ri->epc1; d.epc2 = ri->epc2; d.epc3 = ri->epc3;
        d.excvaddr = ri->excvaddr; d.depc = ri->depc;
        d.valid = true;
    }
    return d;
}

/**
 * @brief What a reset reason hides on this platform, or an empty String.
 *
 * Measured 2026-09-05 on a nodemcuv2: abort(), assert and an out-of-memory
 * `new` all reach the next boot as REASON_SOFT_RESTART, with nothing in
 * rst_info — indistinguishable from ESP.restart() by reason alone. Consumers
 * log this when it is not empty; they never test the platform themselves
 * (Constitution IX).
 */
inline String getResetReasonCaveat(ResetReason reason) {
    if (reason == ResetReason::Software) {
        return F("Software/System restart is also what abort(), assert and an out-of-memory new report on this platform");
    }
    return String();
}

/** @brief getMinFreeHeap() returns the current heap here (see above), so no. */
inline constexpr bool tracksMinFreeHeap() { return false; }

inline CoreDumpStatus getCoreDumpStatus() { return CoreDumpStatus{}; }
inline size_t coreDumpRead(uint32_t, uint8_t*, size_t) { return 0; }   // no core dump on this platform (OBS-1)
inline bool coreDumpErase() { return false; }

// =============================================================================
// Flight recorder primitives (OBS-3)
// =============================================================================

/** @brief Heap malloc() can actually hand out: on this platform the one heap. */
inline uint32_t getAllocatableFreeHeap() { return ESP.getFreeHeap(); }
/** @brief Largest contiguous block. Walks the heap with interrupts off (umm_info); not per-loop. */
inline uint32_t getLargestFreeBlock() { return ESP.getMaxFreeBlockSize(); }
/** @brief Free-heap drop between two ticks that earns one extra largest-block walk (OBS-3 D3). */
inline constexpr uint32_t heapCliffThresholdBytes() { return 4096; }
inline constexpr uint8_t platformId() { return 1; }

// RTC user memory: 128 words at RTC_USER_MEM (0x60001200); words 0-31 are
// eboot's. The recorder's words are 32.. — offsets here are relative to 32.
inline constexpr uint32_t RTC_RECORD_BASE_WORD = 32;
inline constexpr uint32_t rtcWordsAvailable() { return 128 - RTC_RECORD_BASE_WORD; }
inline bool rtcRead(uint32_t wordOffset, uint32_t* dst, size_t words) {
    return ESP.rtcUserMemoryRead(RTC_RECORD_BASE_WORD + wordOffset, dst, words * 4);
}
inline bool rtcWrite(uint32_t wordOffset, const uint32_t* src, size_t words) {
    return ESP.rtcUserMemoryWrite(RTC_RECORD_BASE_WORD + wordOffset, const_cast<uint32_t*>(src), words * 4);
}
/** @brief One volatile store, no SDK call: the phase marker runs per component per loop. */
inline void rtcStoreWord(uint32_t wordOffset, uint32_t value) {
    RTC_USER_MEM[RTC_RECORD_BASE_WORD + wordOffset] = value;
}

/**
 * @brief Hold heap in chunks until about 12 KB stays allocatable (OBS-4 D6: a leaking device an hour
 * before it dies), or give it back. The table is static so the chunks stay reachable.
 */
inline bool squeezeForTest(bool hold, size_t chunk) {
    static void* s_chunks[256];
    static size_t s_held = 0;
    if (!hold) {
        while (s_held > 0) { free(s_chunks[--s_held]); s_chunks[s_held] = nullptr; }
        return true;
    }
    // Never the failing malloc itself: under DEBUG_ESP_OOM the latch would count the squeeze.
    while (s_held < 256 && getAllocatableFreeHeap() > 12 * 1024 && getLargestFreeBlock() >= chunk) {
        void* p = malloc(chunk);
        if (!p) break;
        s_chunks[s_held++] = p;
    }
    return true;
}

/**
 * @brief Provoke one death class on purpose, for the flight recorder's board checks (OBS-3).
 * Compile-gated at the call site (DOMOTICS_ENABLE_CRASH_COMMANDS); returns false for an unknown kind.
 */
inline bool crashForTest(const char* kind) {
    String k(kind);
    if (k == "nothrow") {
        // OBS-4: a survived failure. Kept in a volatile sink or the compiler
        // drops the allocation (Lot B's lesson); the request cannot succeed.
        static volatile uint8_t* volatile s_nothrowKeep = nullptr;
        s_nothrowKeep = new (std::nothrow) uint8_t[1u << 20];
        const bool failed = s_nothrowKeep == nullptr;
        if (s_nothrowKeep) { delete[] s_nothrowKeep; s_nothrowKeep = nullptr; }
        return failed;
    }
    if (k == "squeeze" || k == "release") { return squeezeForTest(k == "squeeze", 1024); }
    if (k == "abort") { abort(); }
    if (k == "oom")   {
        // Through a volatile global, or the compiler elides the whole chain of
        // unused allocations (it did, twice: the loop ran into the soft WDT).
        // operator new aborts on failure: reason 254 with caller and size.
        static volatile uint8_t* volatile s_oomKeep = nullptr;
        for (;;) { volatile uint8_t* p = new uint8_t[1024]; p[0] = 1; s_oomKeep = p; }
    }
    if (k == "null")  { volatile int* p = nullptr; *p = 1; }
    if (k == "swdt")  { for (;;) {} }                                                     // soft WDT, ~3 s
    if (k == "hwdt")  { ESP.wdtDisable(); for (;;) {} }                                   // hardware WDT: no code runs
    if (k == "hang")  { for (;;) {} }
    if (k == "restart") { ESP.restart(); }   // not through the HAL: nothing marks it ours here (no handler on this platform)
    return false;
}

// OBS-4: no heap hook on this platform; the core's two globals are the source.
inline void failGroupEnter() {}
inline void failGroupLeave() {}
typedef void (*FailedAllocHook)(uint32_t size, uint32_t site);
inline constexpr bool supportsFailedAllocHook() { return false; }
inline bool installFailedAllocHook(FailedAllocHook) { return false; }
/**
 * @brief Latch and clear the core's last failed allocation (OBS-4).
 * operator new and newlib's _malloc_r set the pair on every build; the C
 * wrappers only under DEBUG_ESP_OOM. Interrupts off between the two loads so
 * one failure's address is not paired with another's size.
 */
inline bool takeLastFailedAlloc(uint32_t& addr, uint32_t& size) {
    uint32_t ps = xt_rsil(15);
    void* a = umm_last_fail_alloc_addr;
    int sz = umm_last_fail_alloc_size;
    if (a) { umm_last_fail_alloc_addr = nullptr; umm_last_fail_alloc_size = 0; }
    xt_wsr_ps(ps);
    if (!a) return false;
    addr = reinterpret_cast<uint32_t>(a);
    size = static_cast<uint32_t>(sz);
    return true;
}
inline uint32_t getMillisAnyContext() { return millis(); }

// The core-log intake is written from the character sink, which the SDK may call
// from a context that had already masked interrupts. ets_intr_unlock() lowers the
// level unconditionally, so this saves and restores it the way takeLastFailedAlloc()
// above does — a caller's mask survives the section.
inline uint32_t IRAM_ATTR enterCoreLogCritical() { return xt_rsil(15); }
inline void IRAM_ATTR leaveCoreLogCritical(uint32_t state) { xt_wsr_ps(state); }

/** @brief No loop watchdog to arm: the SDK's soft WDT already resets a stuck loop in about 3 s (OBS-7). */
inline constexpr bool supportsLoopWatchdog() { return false; }
inline bool enableLoopWatchdog(uint32_t /*seconds*/) { return false; }
inline void feedLoopWatchdog() {}

// =============================================================================
// ESP8266-Specific: LED Polarity
// =============================================================================

/**
 * @brief Get the correct value to turn LED_BUILTIN ON for ESP8266
 * @return LOW (ESP8266: LED_BUILTIN is inverted)
 */
inline int ledBuiltinOn() {
    return LOW;   // ESP8266: LED_BUILTIN is inverted (LOW = ON)
}

/**
 * @brief Get the correct value to turn LED_BUILTIN OFF for ESP8266
 * @return HIGH (ESP8266: LED_BUILTIN is inverted)
 */
inline int ledBuiltinOff() {
    return HIGH;  // ESP8266: LED_BUILTIN is inverted (HIGH = OFF)
}

/**
 * @brief Check if internal LED (LED_BUILTIN) has inverted logic on ESP8266
 * @return true (ESP8266 LED is active-low)
 */
inline bool isInternalLEDInverted() {
    return true;  // ESP8266: active-low LED
}

// =============================================================================
// ESP8266-Specific: SHA256 (BearSSL)
// =============================================================================

/**
 * @brief SHA256 hash computation for ESP8266 using BearSSL.
 */
class SHA256 {
public:
    SHA256() { begin(); }

    void begin() {
        br_sha256_init(&ctx);
        active = true;
    }

    void update(const uint8_t* data, size_t len) {
        if (!active) return;
        br_sha256_update(&ctx, data, len);
    }

    void finish(uint8_t* digest) {
        if (!active) return;
        br_sha256_out(&ctx, digest);
        active = false;
    }

    void abort() {
        active = false;
    }

    static String toHex(const uint8_t* digest, size_t len = 32) {
        return digestToHex(digest, len);
    }

private:
    bool active = false;
    br_sha256_context ctx;
};

// =============================================================================
// ESP8266-Specific: Built-in LED Pin
// =============================================================================

/**
 * @brief Built-in LED pin number for ESP8266
 */
#define LED_BUILTIN 2


/** @brief A recursive lock, empty here: the SDK calls back into the one task. */
class RecursiveLock {
public:
    RecursiveLock() = default;
    RecursiveLock(const RecursiveLock&) = delete;
    RecursiveLock& operator=(const RecursiveLock&) = delete;

    void lock() {}
    void unlock() {}
};

/**
 * @brief What this platform's allocator and String cost, for callers that size
 *        a buffer or a queue in bytes.
 *
 * Weighed on a nodemcuv2 (2026-12-23, test_eventbus_heap_board): half and full
 * queues of reference events took exactly what these constants charge, past
 * the deque's chunk staircase.
 */
struct AllocatorShape {
    /// A deque chunk over the events it holds, for a 32 B QueuedEvent: 16 a
    /// chunk, 512 B in a 520 B block, over 16, rounded up. EventBus.h asserts it
    /// against sizeof(QueuedEvent).
    static constexpr size_t kDequeNodeBytes = 33;
    /// umm_malloc: a 4 B header, and the block rounded up to its 8 B units, so
    /// a 770 B payload takes 776 B and a 16 B String buffer 24 B.
    static constexpr size_t kBlockOverhead  = 4;
    static constexpr size_t kBlockAlign     = 8;
    static constexpr size_t kSsoChars       = 10;  ///< a String this long or shorter allocates nothing
    static constexpr bool   kMeasured       = true;
};

} // namespace Platform

/** @brief Whether a socket can be opened yet: always, lwIP starts before the sketch. */
inline bool canOpenServer() { return true; }
} // namespace HAL
} // namespace DomoticsCore

#endif // DOMOTICS_PLATFORM_ESP8266

#endif // DOMOTICS_CORE_PLATFORM_ESP8266_H

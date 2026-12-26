#ifndef DOMOTICS_CORE_PLATFORM_ESP32_H
#define DOMOTICS_CORE_PLATFORM_ESP32_H

/**
 * @file Platform_ESP32.h
 * @brief ESP32-specific platform utilities for DomoticsCore.
 *
 * This file contains ESP32-specific implementations of platform utilities.
 * It is included by Platform_HAL.h when compiling for ESP32.
 *
 * Common Arduino utilities are provided by Platform_Arduino.h.
 */

#if DOMOTICS_PLATFORM_ESP32

// ESP32-specific resource limits (must be defined before Platform_HAL.h fallback)
// Console history, in lines: 64 lines of 120 characters hold 11.8 KB on a WROOM-32D,
// taken as lines arrive, so it shows as free heap settling over the first hours.
#define DOMOTICS_LOG_BUFFER_SIZE 64
// The intake the platform's own log lines land in before loop() drains them.
#define DOMOTICS_CORE_LOG_SLOTS 16
#define DOMOTICS_CORE_LOG_LINE 128
// ARDUHAL writes this framework's own lines through ets_printf, which is the
// sink the capture holds: without this guard the console shows every one twice.
#define DOMOTICS_LOG_OWN_OUTPUT_GUARD DomoticsCore::HAL::CoreLog::SuppressOwnOutput _dlog_own;

#include "Platform_Arduino.h"
#include <esp_idf_version.h>
// IDF 6 (Arduino core 4) ships Mbed TLS 4, whose public crypto API is PSA:
// the legacy <mbedtls/sha256.h> is gone from its include path.
#if ESP_IDF_VERSION_MAJOR >= 6
#include <psa/crypto.h>
#else
#include <mbedtls/sha256.h>
#endif
#include <esp_system.h>
#include <esp_core_dump.h>
#include <esp_partition.h>
#include <esp_task_wdt.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <esp_netif.h>

namespace DomoticsCore {
namespace HAL {
namespace Platform {

// =============================================================================
// ESP32-Specific: Logging Initialization
// =============================================================================

/**
 * @brief Initialize logging system for ESP32
 */
inline void initializeLogging(long baudrate = 115200) {
    Serial.begin(baudrate);
    delayMs(100);
}

// =============================================================================
// ESP32-Specific: Chip Information
// =============================================================================

/**
 * @brief Format chip ID as hexadecimal string for ESP32
 */
inline String formatChipIdHex() {
    uint64_t chipid = ESP.getEfuseMac();
    uint32_t id = (uint32_t)(chipid >> 24) ^ (uint32_t)(chipid);
    return String(id, HEX);
}

/**
 * @brief Get chip model/ID for ESP32
 */
inline String getChipModel() {
    return String(ESP.getChipModel());
}

/**
 * @brief Get chip revision for ESP32
 */
inline uint8_t getChipRevision() {
    return ESP.getChipRevision();
}

/**
 * @brief Get unique chip ID for ESP32
 */
inline uint64_t getChipId() {
    return ESP.getEfuseMac();
}

/**
 * @brief Fill a buffer with cryptographically-usable random bytes (ESP32).
 *
 * Uses the hardware RNG via esp_random(). NOT Arduino's random(), which
 * WMath.cpp downgrades to a millis-seeded rand() as soon as any sketch calls
 * randomSeed() — unusable for a CSRF token. Used by the WebUI per-boot token.
 */
inline void getRandomBytes(void* buf, size_t len) {
    uint8_t* p = static_cast<uint8_t*>(buf);
    size_t i = 0;
    while (i < len) {
        uint32_t r = esp_random();
        for (size_t b = 0; b < sizeof(r) && i < len; ++b, ++i) {
            p[i] = static_cast<uint8_t>(r & 0xFF);
            r >>= 8;
        }
    }
}

/**
 * @brief Get free heap memory for ESP32
 */
inline uint32_t getFreeHeap() {
    return ESP.getFreeHeap();
}

/**
 * @brief Get CPU frequency in MHz for ESP32
 */
inline uint32_t getCpuFreqMHz() {
    return ESP.getCpuFreqMHz();
}

/**
 * @brief Software reset for ESP32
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
 * @brief Get chip temperature for ESP32
 * @return Temperature in Celsius, or NAN if not available
 */
inline float getTemperature() {
    return temperatureRead();
}

// =============================================================================
// ESP32-Specific: System Information (Extended)
// =============================================================================

/**
 * @brief Get total heap size for ESP32
 */
inline uint32_t getTotalHeap() {
    return ESP.getHeapSize();
}

/**
 * @brief Get minimum free heap ever recorded for ESP32
 */
inline uint32_t getMinFreeHeap() {
    return ESP.getMinFreeHeap();
}

/**
 * @brief Get maximum allocatable block size for ESP32
 */
inline uint32_t getMaxAllocHeap() {
    return ESP.getMaxAllocHeap();
}

/**
 * @brief Get flash chip size for ESP32
 */
inline uint32_t getFlashSize() {
    return ESP.getFlashChipSize();
}

/**
 * @brief Get sketch (program) size for ESP32
 *
 * ESP.getSketchSize() verifies the whole running image through ESP-IDF's single
 * bootloader_mmap slot, which an OTA commit needs too; the size never changes, so read it once.
 */
inline uint32_t getSketchSize() {
    static const uint32_t size = ESP.getSketchSize();
    return size;
}

/**
 * @brief Get free sketch space for ESP32
 */
inline uint32_t getFreeSketchSpace() {
    return ESP.getFreeSketchSpace();
}

// =============================================================================
// ESP32-Specific: Reset Reason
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
 * @brief Get reset reason for ESP32
 */
inline ResetReason getResetReason() {
    switch (esp_reset_reason()) {
        case ESP_RST_POWERON:   return ResetReason::PowerOn;
        case ESP_RST_EXT:       return ResetReason::External;
        case ESP_RST_SW:        return ResetReason::Software;
        case ESP_RST_PANIC:     return ResetReason::Panic;
        case ESP_RST_INT_WDT:   return ResetReason::IntWatchdog;
        case ESP_RST_TASK_WDT:  return ResetReason::TaskWatchdog;
        case ESP_RST_WDT:       return ResetReason::Watchdog;
        case ESP_RST_DEEPSLEEP: return ResetReason::DeepSleep;
        case ESP_RST_BROWNOUT:  return ResetReason::Brownout;
        case ESP_RST_SDIO:      return ResetReason::SDIO;
        default:                return ResetReason::Unknown;
    }
}

/**
 * @brief Get human-readable reset reason string
 */
inline String getResetReasonString(ResetReason reason) {
    switch (reason) {
        case ResetReason::PowerOn:      return "Power-on";
        case ResetReason::External:     return "External reset";
        case ResetReason::Software:     return "Software reset";
        case ResetReason::Panic:        return "Panic/Exception";
        case ResetReason::IntWatchdog:  return "Interrupt watchdog";
        case ResetReason::TaskWatchdog: return "Task watchdog";
        case ResetReason::Watchdog:     return "Other watchdog";
        case ResetReason::DeepSleep:    return "Deep sleep wake";
        case ResetReason::Brownout:     return "Brownout";
        case ResetReason::SDIO:         return "SDIO reset";
        default:                        return "Unknown";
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

/** @brief Nothing to read here: the core dump carries the registers (OBS-1). */
inline ResetDetail getResetDetail() { return ResetDetail{}; }

/** @brief Nothing hidden here: abort() and a failed `new` panic and say so. */
inline String getResetReasonCaveat(ResetReason /*reason*/) { return String(); }

// =============================================================================
// Flight recorder primitives (OBS-3)
// =============================================================================

/** @brief Heap malloc() can actually hand out. ESP.getFreeHeap() counts 32-bit-only IRAM too (measured: 91 KB "free", 4 KB malloc failed). */
inline uint32_t getAllocatableFreeHeap() { return heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL); }
inline uint32_t getLargestFreeBlock() { return heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL); }
inline constexpr uint32_t heapCliffThresholdBytes() { return 16384; }
inline constexpr uint8_t platformId() { return 2; }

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
    // Internal heap only (a PSRAM board would serve the chunks from outside it),
    // and never the failing malloc itself: the hook must not count the squeeze.
    while (s_held < 256 && getAllocatableFreeHeap() > 12 * 1024 && getLargestFreeBlock() >= chunk) {
        void* p = heap_caps_malloc(chunk, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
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
        // OBS-4: a survived failure; the hook fires inside the allocation. Kept in
        // a volatile sink or the compiler drops the call; internal heap only, so
        // a PSRAM board cannot satisfy it — false if it did.
        static void* volatile s_nothrowKeep = nullptr;
        s_nothrowKeep = heap_caps_malloc(1u << 20, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        const bool failed = s_nothrowKeep == nullptr;
        if (s_nothrowKeep) { free(s_nothrowKeep); s_nothrowKeep = nullptr; }
        return failed;
    }
    if (k == "squeeze" || k == "release") { return squeezeForTest(k == "squeeze", 4096); }
    if (k == "abort") { abort(); }
    if (k == "oom")   { for (;;) { void* p = malloc(4096); if (!p) { volatile int* q = nullptr; *q = 1; } } }  // the probe's shape
    if (k == "null")  { volatile int* p = nullptr; *p = 1; }
    if (k == "hang" || k == "swdt" || k == "hwdt") { for (;;) {} }   // reboots only if the loop watchdog is armed (OBS-7)
    if (k == "restart") { esp_restart(); }   // NOT through the HAL: the shutdown handler alone must mark it ours
    return false;
}

// RTC_NOINIT storage: defined once, in FlightRecorder.cpp (the core compiles
// this header as gnu++11/14, so no inline variable here).
inline constexpr uint32_t rtcWordsAvailable() { return 96; }
bool rtcRead(uint32_t wordOffset, uint32_t* dst, size_t words);
bool rtcWrite(uint32_t wordOffset, const uint32_t* src, size_t words);
void rtcStoreWord(uint32_t wordOffset, uint32_t value);

// OBS-4: the failed-allocation group is written from whichever task failed,
// on either core. These bracket its stores and reads (a portMUX, defined in
// FlightRecorder.cpp with the single heap_caps hook slot).
void failGroupEnter();
void failGroupLeave();
typedef void (*FailedAllocHook)(uint32_t size, uint32_t caps);
#ifndef DOMOTICS_CRASH_HOOKS
#define DOMOTICS_CRASH_HOOKS 1   // FlightRecorder.h's default, needed here first
#endif
inline constexpr bool supportsFailedAllocHook() { return DOMOTICS_CRASH_HOOKS != 0; }   // an opt-out is not a failure
/** @brief Take the heap_caps failed-alloc slot (OBS-4). False when DOMOTICS_CRASH_HOOKS=0 or IDF refuses. */
bool installFailedAllocHook(FailedAllocHook hook);
inline bool takeLastFailedAlloc(uint32_t&, uint32_t&) { return false; }   // no umm globals here: the hook is the source
/** @brief Uptime readable from the heap hook: esp_timer_get_time is IRAM, millis() is not (OBS-4). */
inline uint32_t getMillisAnyContext() { return static_cast<uint32_t>(esp_timer_get_time() / 1000); }

inline constexpr bool tracksMinFreeHeap() { return true; }

// The core-log intake is written from whichever task or interrupt the platform's
// logger ran in, so its indices are bracketed by a spinlock rather than a mutex:
// a mutex cannot be taken from an interrupt.
inline portMUX_TYPE& coreLogMux() {
    static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
    return mux;
}
inline uint32_t enterCoreLogCritical() { portENTER_CRITICAL_ISR(&coreLogMux()); return 0; }
inline void leaveCoreLogCritical(uint32_t /*state*/) { portEXIT_CRITICAL_ISR(&coreLogMux()); }

/**
 * @brief Whether a `coredump` partition exists and whether a dump is waiting in it.
 *
 * Every stock partition table but bare_minimum_2MB.csv carries the partition,
 * and the precompiled core writes an ELF dump there on every panic; nothing
 * read it before OBS-1. Measured 2026-09-05 on a WROOM-32D: ~9 KB per panic.
 */
inline CoreDumpStatus getCoreDumpStatus() {
    CoreDumpStatus s;
    s.supported = true;
    const esp_partition_t* part = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_COREDUMP, nullptr);
    s.partitionPresent = (part != nullptr);
    if (!part) return s;
    size_t addr = 0, size = 0;
    if (esp_core_dump_image_get(&addr, &size) == ESP_OK && size > 0) {
        s.dumpPresent = true;
        s.size = static_cast<uint32_t>(size);
    }
    return s;
}

/**
 * @brief Bytes of the waiting core dump image from `offset`; 0 past its end or on error (OBS-1).
 * The image starts at the partition's first byte: its length word, version, task
 * count, the ELF, a CRC32 — what `esp-coredump --core-format raw` reads.
 */
inline size_t coreDumpRead(uint32_t offset, uint8_t* buf, size_t len) {
    if (!buf || len == 0) return 0;
    static const esp_partition_t* part = nullptr;   // the table does not change while running
    if (!part) part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_COREDUMP, nullptr);
    if (!part) return 0;
    size_t addr = 0, size = 0;
    if (esp_core_dump_image_get(&addr, &size) != ESP_OK || size == 0) return 0;
    if (addr != part->address) return 0;   // not the layout this reads: the image starts the partition
    if (offset >= size) return 0;
    if (len > size - offset) len = size - offset;
    return esp_partition_read(part, offset, buf, len) == ESP_OK ? len : 0;
}

/** @brief Erase the waiting image; false when there is none or the erase failed (OBS-1). */
inline bool coreDumpErase() {
    size_t addr = 0, size = 0;
    if (esp_core_dump_image_get(&addr, &size) != ESP_OK || size == 0) return false;
    return esp_core_dump_image_erase() == ESP_OK;
}

/** @brief This platform can put the task that drives System::loop() on a watchdog. */
inline constexpr bool supportsLoopWatchdog() { return true; }

// Function-local static rather than a C++17 inline variable: this header is
// compiled as gnu++11/14 by the Arduino core and the examples.
inline bool& loopWatchdogArmed_() { static bool armed = false; return armed; }

/**
 * @brief Put the calling task — the one that will call System::loop() — on the task watchdog (OBS-7).
 *
 * The Arduino core creates loopTask with the watchdog off and the TWDT watches
 * IDLE0 only (nothing at all on the C3), so a stuck loop() never reboots —
 * measured 2026-09-05 on a WROOM-32D and a C3. Subscribes the *calling* task,
 * not loopTask, so a sketch that drives System from its own task is watched
 * and fed consistently (feedLoopWatchdog() resets the calling task's entry).
 * With `panic` set, expiry is a panic and leaves a core dump with the hang's
 * backtrace. **Reconfigures the TWDT timeout globally**: on ESP32 the idle
 * task's 5 s becomes the same value. Returns true only once the subscription
 * is verified.
 *
 * Arduino core 2.x (IDF 4) takes the timeout and the panic flag as arguments.
 * Cores 3.x and 4.x (IDF 5 and later) take a config struct: the TWDT is
 * already running there (the core's sdkconfig starts it), so it is
 * reconfigured, and initialised only when the core left it off. The idle
 * tasks it watches stay the ones the core's sdkconfig names.
 */
inline bool enableLoopWatchdog(uint32_t seconds) {
    if (seconds == 0) return false;
#if ESP_IDF_VERSION_MAJOR >= 5
    if (seconds > UINT32_MAX / 1000) return false;
    esp_task_wdt_config_t twdt = {};
    twdt.timeout_ms = seconds * 1000;
    twdt.idle_core_mask = 0;
#if defined(CONFIG_ESP_TASK_WDT_CHECK_IDLE_TASK_CPU0) && CONFIG_ESP_TASK_WDT_CHECK_IDLE_TASK_CPU0
    twdt.idle_core_mask |= 1u << 0;
#endif
#if defined(CONFIG_ESP_TASK_WDT_CHECK_IDLE_TASK_CPU1) && CONFIG_ESP_TASK_WDT_CHECK_IDLE_TASK_CPU1
    twdt.idle_core_mask |= 1u << 1;
#endif
    twdt.trigger_panic = true;
    esp_err_t err = esp_task_wdt_reconfigure(&twdt);
    if (err == ESP_ERR_INVALID_STATE) err = esp_task_wdt_init(&twdt);   // the core left the TWDT off
    if (err != ESP_OK) return false;
#else
    if (esp_task_wdt_init(seconds, true) != ESP_OK) return false;
#endif
    if (esp_task_wdt_status(NULL) != ESP_OK && esp_task_wdt_add(NULL) != ESP_OK) return false;
    if (esp_task_wdt_status(NULL) != ESP_OK) return false;
    loopWatchdogArmed_() = true;
    return true;
}

inline void feedLoopWatchdog() {
    if (loopWatchdogArmed_()) esp_task_wdt_reset();
}

// =============================================================================
// ESP32-Specific: LED Polarity
// =============================================================================

/**
 * @brief Get the correct value to turn LED_BUILTIN ON for ESP32
 * @return HIGH (ESP32: LED_BUILTIN is normal)
 */
inline int ledBuiltinOn() {
    return HIGH;  // ESP32: LED_BUILTIN is normal (HIGH = ON)
}

/**
 * @brief Get the correct value to turn LED_BUILTIN OFF for ESP32
 * @return LOW (ESP32: LED_BUILTIN is normal)
 */
inline int ledBuiltinOff() {
    return LOW;   // ESP32: LED_BUILTIN is normal (LOW = OFF)
}

/**
 * @brief Check if internal LED (LED_BUILTIN) has inverted logic on ESP32
 * @return false (ESP32 LED is active-high)
 */
inline bool isInternalLEDInverted() {
    return false;  // ESP32: active-high LED
}

// =============================================================================
// ESP32-Specific: SHA256 (mbedtls; PSA crypto on IDF 6)
// =============================================================================

/**
 * @brief SHA256 hash computation for ESP32 using mbedtls.
 *
 * IDF 4 and 5 (Arduino cores 2 and 3) use the mbedtls_sha256 API: IDF 4's
 * Mbed TLS 2 through its *_ret functions, IDF 5's Mbed TLS 3 through the same
 * names without the suffix. IDF 6 (Arduino core 4) has only the PSA crypto
 * API, so it hashes with psa_hash_*.
 *
 * A hash that cannot start (PSA or Mbed TLS short of memory) or fails on the
 * way leaves the object inactive, as abort() does: finish() then returns false
 * and zeroes the digest rather than leave it unwritten. A caller that verifies
 * an image refuses it on false (OTA does).
 */
class SHA256 {
public:
    SHA256() { begin(); }

#if ESP_IDF_VERSION_MAJOR >= 6
    void begin() {
        if (active) psa_hash_abort(&op);
        op = psa_hash_operation_init();
        active = psa_crypto_init() == PSA_SUCCESS
              && psa_hash_setup(&op, PSA_ALG_SHA_256) == PSA_SUCCESS;
        if (!active) psa_hash_abort(&op);
    }

    void update(const uint8_t* data, size_t len) {
        if (!active) return;
        if (psa_hash_update(&op, data, len) != PSA_SUCCESS) abort();
    }

    /** @return true when `digest` holds the hash; false (digest zeroed) when it could not run. */
    bool finish(uint8_t* digest) {
        if (!active) { memset(digest, 0, 32); return false; }
        size_t written = 0;
        const bool ok = psa_hash_finish(&op, digest, 32, &written) == PSA_SUCCESS && written == 32;
        if (!ok) {
            psa_hash_abort(&op);
            memset(digest, 0, 32);
        }
        active = false;
        return ok;
    }

    void abort() {
        if (!active) return;
        psa_hash_abort(&op);
        active = false;
    }
#else
    void begin() {
        if (active) mbedtls_sha256_free(&ctx);
        mbedtls_sha256_init(&ctx);
        active = sha256Starts(&ctx) == 0;
        if (!active) mbedtls_sha256_free(&ctx);
    }

    void update(const uint8_t* data, size_t len) {
        if (!active) return;
        if (sha256Update(&ctx, data, len) != 0) abort();
    }

    /** @return true when `digest` holds the hash; false (digest zeroed) when it could not run. */
    bool finish(uint8_t* digest) {
        if (!active) { memset(digest, 0, 32); return false; }
        const bool ok = sha256Finish(&ctx, digest) == 0;
        if (!ok) memset(digest, 0, 32);
        mbedtls_sha256_free(&ctx);
        active = false;
        return ok;
    }

    void abort() {
        if (!active) return;
        mbedtls_sha256_free(&ctx);
        active = false;
    }
#endif

    static String toHex(const uint8_t* digest, size_t len = 32) {
        return digestToHex(digest, len);
    }

private:
    bool active = false;
#if ESP_IDF_VERSION_MAJOR >= 6
    psa_hash_operation_t op = psa_hash_operation_init();
#else
    mbedtls_sha256_context ctx;
#if ESP_IDF_VERSION_MAJOR >= 5
    static int sha256Starts(mbedtls_sha256_context* c) { return mbedtls_sha256_starts(c, 0); }
    static int sha256Update(mbedtls_sha256_context* c, const uint8_t* d, size_t n) { return mbedtls_sha256_update(c, d, n); }
    static int sha256Finish(mbedtls_sha256_context* c, uint8_t* out) { return mbedtls_sha256_finish(c, out); }
#else
    static int sha256Starts(mbedtls_sha256_context* c) { return mbedtls_sha256_starts_ret(c, 0); }
    static int sha256Update(mbedtls_sha256_context* c, const uint8_t* d, size_t n) { return mbedtls_sha256_update_ret(c, d, n); }
    static int sha256Finish(mbedtls_sha256_context* c, uint8_t* out) { return mbedtls_sha256_finish_ret(c, out); }
#endif
#endif
};

// =============================================================================
// ESP32-Specific: Built-in LED Pin
// =============================================================================

/**
 * @brief Built-in LED pin number for ESP32
 * @note Only define if not already provided by the board variant
 */
#ifndef LED_BUILTIN
#define LED_BUILTIN 2
#endif


/** @brief A recursive lock. Statically allocated: no heap block per instance. */
class RecursiveLock {
public:
    RecursiveLock() : handle_(xSemaphoreCreateRecursiveMutexStatic(&storage_)) {}
    RecursiveLock(const RecursiveLock&) = delete;
    RecursiveLock& operator=(const RecursiveLock&) = delete;

    void lock() { xSemaphoreTakeRecursive(handle_, portMAX_DELAY); }
    void unlock() { xSemaphoreGiveRecursive(handle_); }

private:
    StaticSemaphore_t storage_{};
    SemaphoreHandle_t handle_;
};

/**
 * @brief What this platform's allocator and String cost, for callers that size
 *        a buffer or a queue in bytes.
 *
 * Weighed on an esp32dev and an esp32c3 (2026-12-23, test_eventbus_heap_board):
 * half and full queues of reference events took exactly what these constants
 * charge, past the deque's chunk staircase. The S2 and S3 are unmeasured and
 * take a deliberately pessimistic set.
 */
#if defined(CONFIG_IDF_TARGET_ESP32) || defined(CONFIG_IDF_TARGET_ESP32C3)
struct AllocatorShape {
    /// A deque chunk over the events it holds, for a 36 B QueuedEvent: 14 a
    /// chunk, 504 + 16 B, over 14, rounded up. EventBus.h asserts it against
    /// sizeof(QueuedEvent).
    static constexpr size_t kDequeNodeBytes = 38;
    static constexpr size_t kBlockOverhead  = 16;  ///< TLSF header 4 + light poisoning 12
    static constexpr size_t kBlockAlign     = 4;   ///< a block is its request rounded up to this, plus the overhead
    static constexpr size_t kSsoChars       = 14;  ///< a String this long or shorter allocates nothing
    static constexpr bool   kMeasured       = true;
};
#else
struct AllocatorShape {
    static constexpr size_t kDequeNodeBytes = 80;
    static constexpr size_t kBlockOverhead  = 24;
    static constexpr size_t kBlockAlign     = 4;
    static constexpr size_t kSsoChars       = 10;
    static constexpr bool   kMeasured       = false;
};
#endif

} // namespace Platform

/**
 * @brief Whether a socket can be opened yet.
 *
 * lwIP is started with the first network interface, whatever creates it — the
 * radio, or an Ethernet driver. Reaching it before that stops the firmware on an
 * invalid mbox, so a server or a network client asks first.
 */
inline bool canOpenServer() { return esp_netif_get_nr_of_ifs() > 0; }
} // namespace HAL
} // namespace DomoticsCore

#endif // DOMOTICS_PLATFORM_ESP32

#endif // DOMOTICS_CORE_PLATFORM_ESP32_H

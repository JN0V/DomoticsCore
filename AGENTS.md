# DomoticsCore — for agents

A modular framework for ESP32, ESP32-C3 and ESP8266 boards, published on
the PlatformIO Registry: people install it by version. The project's
principles are in `.specify/memory/constitution.md`; read it first.

## Reviewing a change: read it as code on a board

This library runs on ESP32, ESP32-C3 and ESP8266 boards (the ESP8266 with
about 40 KB of free heap), in Arduino's `setup()` and `loop()`, for weeks
without a reboot. Read what a change adds or touches as code on a board,
not on the host:

- **Heap fragmentation**: `new`, `malloc`, `std::vector`/`std::string`
  growth, `String` built or copied in `loop()`, a callback or a handler
  that runs again and again; a buffer that could be reserved once, or
  fixed in size.
- **`String` concatenation**: `+` or `+=` in a loop or a hot path, each a
  new allocation; a `String` passed by value; `String(x).c_str()` kept
  past its statement.
- **Flash, not RAM**: a constant string literal or table left in RAM
  where `F("…")`, `PROGMEM` or `const` in flash would do (ESP8266 above
  all, where literals live in RAM); a `PROGMEM` value read without
  `pgm_read_*` or `_P` functions. A `DLOG_*` format string is already in
  flash on ESP8266 (`DLOG_SNPRINTF` wraps it in `PSTR`): never a defect.
- **Stack size**: a large local array or struct, recursion, or a deep
  call in a FreeRTOS task, a timer or an interrupt callback, against the
  task's stack (8 KB for `loop()` on ESP32, about 4 KB on ESP8266).
- **ESP8266 against ESP32**: an API, a header or a feature present on one
  only (FreeRTOS tasks, `xTaskCreate`, mutexes, `esp_*` calls, a second
  core: the ESP32-C3 has one) used without a guard for the other; a
  buffer sized for the ESP32's heap that the ESP8266 cannot hold. A
  platform `#ifdef` belongs in a HAL file only (`Platform_HAL.h`,
  `Filesystem_HAL.h` and the `Platform_*.h` they dispatch to).
- **Blocking calls in `loop()`**: `delay()`, a busy wait, a network or
  flash call with no timeout, a `while` waiting on a peer; on ESP8266 a
  loop that never yields trips the watchdog, and `delay()` or `yield()`
  in an async web server's handler panics.

For each, say on which board it fails, and how: heap exhausted, a
fragment too small for the next allocation, a stack overflow, a watchdog
reset, a missed event.

**Not a defect on a board**: code that runs only on the host (a native
test, a tool); a size that is bounded and small; an allocation or a
`delay()` that runs once at start-up; what you only guess without the
code quoted showing it.

## What CI proves

CI runs the native suites on the host and compiles for `esp32dev`,
`esp8266dev` and `esp32c3`, and the on-device suites; no test runs on a
board. A green build proves compilation, not behaviour on a board.

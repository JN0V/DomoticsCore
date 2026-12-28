#pragma once

// Fake of lwIP's tcpip.h, for esp32_fakes.h's suites: the core lock as
// ESP-IDF builds the Arduino core, core locking on, each take and give written down.

#include "../esp32_fakes.h"

#define LWIP_TCPIP_CORE_LOCKING 1
#define LOCK_TCPIP_CORE()                                \
    do {                                                 \
        ++esp32_fakes::calls.coreLockDepth;              \
        esp32_fakes::calls.trace += "lock ";             \
    } while (0)
#define UNLOCK_TCPIP_CORE()                              \
    do {                                                 \
        --esp32_fakes::calls.coreLockDepth;              \
        esp32_fakes::calls.trace += "unlock ";           \
    } while (0)

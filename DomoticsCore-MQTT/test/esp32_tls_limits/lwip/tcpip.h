#pragma once

// Fake of lwIP's tcpip.h, for esp32_fakes.h's suites: LOCK_TCPIP_CORE() and
// UNLOCK_TCPIP_CORE() take and give lwIP's core lock, as on a board built with
// CONFIG_LWIP_TCPIP_CORE_LOCKING (Arduino cores 3 and later). Here they write
// themselves down and mark the lock held (issue #577).

#include <string>
#include "../esp32_fakes.h"

inline void esp32_fakes_lock_tcpip_core() {
    esp32_fakes::calls.trace += "lock ";
    if (esp32_fakes::calls.coreLocked) ++esp32_fakes::calls.lockMisuses;  // not recursive
    esp32_fakes::calls.coreLocked = true;
}

inline void esp32_fakes_unlock_tcpip_core() {
    esp32_fakes::calls.trace += "unlock ";
    if (!esp32_fakes::calls.coreLocked) ++esp32_fakes::calls.lockMisuses;
    esp32_fakes::calls.coreLocked = false;
}

#define LOCK_TCPIP_CORE() esp32_fakes_lock_tcpip_core()
#define UNLOCK_TCPIP_CORE() esp32_fakes_unlock_tcpip_core()

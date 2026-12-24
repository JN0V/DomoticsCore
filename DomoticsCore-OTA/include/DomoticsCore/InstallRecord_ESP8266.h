#ifndef DOMOTICS_CORE_INSTALL_RECORD_ESP8266_H
#define DOMOTICS_CORE_INSTALL_RECORD_ESP8266_H

/**
 * @file InstallRecord_ESP8266.h
 * @brief ESP8266 OTA install record (#454), a file on LittleFS. See
 *        InstallRecord_HAL.h.
 *
 * #472: LittleFS is mounted without formatting, so a flash area holding
 * something else is never erased. A new or erased board's file area is all
 * erased flash (0xFF) and LittleFS cannot mount it: the record was then never
 * kept, and the same firmware was installed at every check. Such an area holds
 * nothing to lose, so the write formats it, and only it.
 *
 * The scan yields and the format takes seconds: both run only where the core
 * lets the caller yield (loop(), where a check from the update address
 * installs). A web upload commits from the async server's callback, in the
 * network stack's context, where yield() panics: there the write returns
 * false as before #472. An upload's record is empty, and no record already
 * means no check skips, so nothing is lost by it.
 */

#if DOMOTICS_PLATFORM_ESP8266

#include <Arduino.h>
#include <LittleFS.h>
#include <flash_hal.h>
#include <coredecls.h>  // can_yield()

namespace DomoticsCore {
namespace HAL {
namespace InstallRecord {

constexpr const char* kPath = "/dc_ota_installed.txt";

// Mounts LittleFS without formatting it. On failure the default config is
// put back, so a later LittleFS.begin() of another part formats as it would
// have.
inline bool mountNoFormat() {
    LittleFSConfig noFormat(false);
    const bool restore = LittleFS.setConfig(noFormat);  // false when already mounted
    const bool ok = LittleFS.begin();
    if (restore && !ok) {
        LittleFS.setConfig(LittleFSConfig(true));
    }
    return ok;
}

// True when the whole file area is erased flash: never formatted, holding
// nothing. Read in small pieces (the stack is about 4 KB), yielding at each
// sector. Runs only when the mount failed, at an install's commit.
inline bool fileAreaErased() {
    const uint32_t start = FS_PHYS_ADDR;
    const uint32_t size = FS_PHYS_SIZE;
    if (size == 0) return false;  // no file area in this flash layout
    uint32_t words[32];
    for (uint32_t offset = 0; offset < size; offset += sizeof(words)) {
        const uint32_t len = (size - offset) < sizeof(words) ? (size - offset) : sizeof(words);
        if (flash_hal_read(start + offset, len, reinterpret_cast<uint8_t*>(words)) != FLASH_HAL_OK) {
            return false;
        }
        for (uint32_t i = 0; i < len / sizeof(uint32_t); ++i) {
            if (words[i] != 0xFFFFFFFFUL) return false;
        }
        if ((offset % 4096UL) == 0) {  // each flash sector
            ::yield();
        }
    }
    return true;
}

inline bool read(String& url, String& fingerprint) {
    if (!mountNoFormat() || !LittleFS.exists(kPath)) return false;
    File file = LittleFS.open(kPath, "r");
    if (!file) return false;
    url = file.readStringUntil('\n');
    fingerprint = file.readStringUntil('\n');
    file.close();
    return true;
}

inline bool write(const String& url, const String& fingerprint) {
    if (!mountNoFormat()) {
        // Not from loop() (a web upload's callback): no scan, no format.
        if (!can_yield() || !fileAreaErased() || !LittleFS.format() || !mountNoFormat()) {
            return false;
        }
    }
    File file = LittleFS.open(kPath, "w");
    if (!file) return false;
    file.print(url);
    file.print('\n');
    file.print(fingerprint);
    file.print('\n');
    file.close();
    return true;
}

} // namespace InstallRecord
} // namespace HAL
} // namespace DomoticsCore

#endif // DOMOTICS_PLATFORM_ESP8266

#endif // DOMOTICS_CORE_INSTALL_RECORD_ESP8266_H

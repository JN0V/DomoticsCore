#ifndef DOMOTICS_CORE_INSTALL_RECORD_ESP32_H
#define DOMOTICS_CORE_INSTALL_RECORD_ESP32_H

/**
 * @file InstallRecord_ESP32.h
 * @brief ESP32 OTA install record (#454), in NVS. See InstallRecord_HAL.h.
 */

#if DOMOTICS_PLATFORM_ESP32

#include <Arduino.h>
#include <Preferences.h>

namespace DomoticsCore {
namespace HAL {
namespace InstallRecord {

constexpr const char* kNamespace = "dc_ota";

inline bool read(String& url, String& fingerprint) {
    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) return false;
    url = prefs.getString("url", "");
    fingerprint = prefs.getString("fp", "");
    prefs.end();
    return true;
}

inline bool write(const String& url, const String& fingerprint) {
    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) return false;
    prefs.putString("url", url);
    prefs.putString("fp", fingerprint);
    prefs.end();
    return true;
}

} // namespace InstallRecord
} // namespace HAL
} // namespace DomoticsCore

#endif // DOMOTICS_PLATFORM_ESP32

#endif // DOMOTICS_CORE_INSTALL_RECORD_ESP32_H

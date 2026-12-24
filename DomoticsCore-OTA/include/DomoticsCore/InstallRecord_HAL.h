#ifndef DOMOTICS_CORE_INSTALL_RECORD_HAL_H
#define DOMOTICS_CORE_INSTALL_RECORD_HAL_H

/**
 * @file InstallRecord_HAL.h
 * @brief Hardware Abstraction Layer routing header for the OTA install record.
 *
 * #454: the record of the last firmware the OTA component committed, kept
 * across a restart: the address it came from (empty for an upload) and its
 * fingerprint. Written on each commit only, so it costs no flash wear of its
 * own. Each platform file gives, in `DomoticsCore::HAL::InstallRecord`:
 *
 * - `bool read(String& url, String& fingerprint)`: false when no record can be
 *   read (none kept yet, or no store).
 * - `bool write(const String& url, const String& fingerprint)`: false when the
 *   record could not be kept; the caller then says why (#472).
 *
 * - ESP32: NVS, namespace `dc_ota`
 * - ESP8266: `/dc_ota_installed.txt` on LittleFS; a file area never formatted
 *   (all erased) is formatted, one holding anything else is left as it is;
 *   a record cut short (a full file area) is not kept (InstallRecord_Text.h)
 * - Other: in memory, with hooks for the native tests
 */

#include "DomoticsCore/Platform_HAL.h"

#if DOMOTICS_PLATFORM_ESP32
    #include "InstallRecord_ESP32.h"
#elif DOMOTICS_PLATFORM_ESP8266
    #include "InstallRecord_ESP8266.h"
#else
    #include "InstallRecord_Stub.h"
#endif

#endif // DOMOTICS_CORE_INSTALL_RECORD_HAL_H

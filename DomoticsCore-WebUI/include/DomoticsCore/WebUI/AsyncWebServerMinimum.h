#pragma once

/**
 * @file AsyncWebServerMinimum.h
 * @brief Refuses to build against an ESPAsyncWebServer older than 3.11.2.
 *
 * 3.11.1 fixes CVE-2026-54571; 3.11.2 fixes CVE-2026-62966, where a crafted
 * request to an upload or OTA route reboots the device, with no login needed.
 * The manifests ask for 3.11.2 or later, but PlatformIO lets a project's own
 * lib_deps pin win: it installs the version the manifest asks beside the
 * pinned one and builds the pinned one, reporting nothing. This check makes
 * such a build stop and say why.
 */

#include <ESPAsyncWebServer.h>

#define DOMOTICSCORE_ASYNCWEBSERVER_VAL(major, minor, patch) \
    (((major) << 16) | ((minor) << 8) | (patch))

/** The oldest ESPAsyncWebServer DomoticsCore builds against: 3.11.2. */
#define DOMOTICSCORE_ASYNCWEBSERVER_MIN_NUM DOMOTICSCORE_ASYNCWEBSERVER_VAL(3, 11, 2)

// ESPAsyncWebServer.h includes AsyncWebServerVersion.h, which defines
// ASYNCWEBSERVER_VERSION_MAJOR/MINOR/PATCH; a version without them predates
// the fix too.
#if !defined(ASYNCWEBSERVER_VERSION_MAJOR) || !defined(ASYNCWEBSERVER_VERSION_MINOR) || \
    !defined(ASYNCWEBSERVER_VERSION_PATCH)
#error "DomoticsCore needs ESPAsyncWebServer 3.11.2 or later (CVE-2026-54571, CVE-2026-62966): set ESP32Async/ESPAsyncWebServer@^3.11.2 in lib_deps"
#elif DOMOTICSCORE_ASYNCWEBSERVER_VAL(ASYNCWEBSERVER_VERSION_MAJOR, ASYNCWEBSERVER_VERSION_MINOR, \
                                      ASYNCWEBSERVER_VERSION_PATCH) < DOMOTICSCORE_ASYNCWEBSERVER_MIN_NUM
#error "DomoticsCore needs ESPAsyncWebServer 3.11.2 or later (CVE-2026-54571, CVE-2026-62966): set ESP32Async/ESPAsyncWebServer@^3.11.2 in lib_deps"
#endif

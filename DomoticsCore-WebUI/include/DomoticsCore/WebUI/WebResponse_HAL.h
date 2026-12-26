#pragma once

/**
 * @file WebResponse_HAL.h
 * @brief HAL for ESPAsyncWebServer response creation.
 * 
 * Abstracts API differences between ESP32 and ESP8266 versions of ESPAsyncWebServer.
 * Constitution IX: Platform detection only in HAL files.
 */

#include "DomoticsCore/WebUI/AsyncWebServerMinimum.h"  // <ESPAsyncWebServer.h>, 3.11.2 or later
#include "DomoticsCore/Platform_HAL.h"

// Flash-string helpers (memcpy_P, pgm_read_*): the Arduino cores provide them
// through <pgmspace.h>; the host has one address space, so they are the
// ordinary accessors there.
#if DOMOTICS_PLATFORM_ESP32 || DOMOTICS_PLATFORM_ESP8266
    #include <pgmspace.h>
#else
    #include <cstring>
    #include <cstdint>
    #ifndef memcpy_P
        #define memcpy_P(dest, src, n) memcpy((dest), (src), (n))
    #endif
    #ifndef strlen_P
        #define strlen_P(s) strlen(s)
    #endif
    #ifndef strcmp_P
        #define strcmp_P(a, b) strcmp((a), (b))
    #endif
    #ifndef pgm_read_byte
        #define pgm_read_byte(addr) (*reinterpret_cast<const uint8_t*>(addr))
    #endif
#endif

namespace DomoticsCore {
namespace HAL {
namespace WebResponse {

/**
 * @brief Create a response with PROGMEM/flash data (gzipped assets)
 * @param request The web request
 * @param code HTTP status code
 * @param contentType MIME type
 * @param data Pointer to data (PROGMEM on ESP8266, flash on ESP32)
 * @param len Length of data
 * @return AsyncWebServerResponse pointer
 */
inline AsyncWebServerResponse* createProgmemResponse(
    AsyncWebServerRequest* request,
    int code,
    const String& contentType,
    const uint8_t* data,
    size_t len
) {
#if DOMOTICS_PLATFORM_ESP32 || DOMOTICS_PLATFORM_ESP8266
    // ESPAsyncWebServer 3.11.2 or later, which WebUI requires: this overload
    // builds an AsyncProgmemResponse, read with memcpy_P, so it serves PROGMEM
    // on ESP8266 and flash on ESP32. beginResponse_P, the ESP8266 path before,
    // only forwards here and is deprecated.
    return request->beginResponse(code, contentType, data, len);
#else
    // Stub: Return simple response
    return request->beginResponse(code, contentType, "Not supported");
#endif
}

/**
 * @brief Send a PROGMEM response with gzip encoding
 * @param request The web request
 * @param contentType MIME type
 * @param data Pointer to gzipped data
 * @param len Length of data
 * @param cacheSeconds Cache duration (0 = no cache, default = 1 hour for static assets)
 */
inline void sendGzipResponse(
    AsyncWebServerRequest* request,
    const String& contentType,
    const uint8_t* data,
    size_t len,
    int cacheSeconds = 3600
) {
    auto* resp = createProgmemResponse(request, 200, contentType, data, len);
    resp->addHeader("Content-Encoding", "gzip");
    if (cacheSeconds > 0) {
        // Cache static assets to reduce concurrent requests on ESP8266
        char cacheHeader[64];
        snprintf(cacheHeader, sizeof(cacheHeader), "public, max-age=%d", cacheSeconds);
        resp->addHeader("Cache-Control", cacheHeader);
    } else {
        resp->addHeader("Cache-Control", "no-store, no-cache, must-revalidate");
    }
    request->send(resp);
}

} // namespace WebResponse
} // namespace HAL
} // namespace DomoticsCore

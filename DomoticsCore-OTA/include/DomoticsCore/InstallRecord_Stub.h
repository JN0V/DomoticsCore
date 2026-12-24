#ifndef DOMOTICS_CORE_INSTALL_RECORD_STUB_H
#define DOMOTICS_CORE_INSTALL_RECORD_STUB_H

/**
 * @file InstallRecord_Stub.h
 * @brief The host's OTA install record (#454): in memory, it outlives a
 *        component as the record outlives a restart on a board. See
 *        InstallRecord_HAL.h.
 */

#include <DomoticsCore/Platform_HAL.h>
#include "InstallRecord_Text.h"

namespace DomoticsCore {
namespace HAL {
namespace InstallRecord {

inline String s_stubUrl;
inline String s_stubFingerprint;
// A test sets this for a device that cannot keep the record at all (#472):
// a read finds none, a write keeps nothing.
inline bool s_stubCannotKeep = false;
// A test sets this for a store with room for that many bytes of the record's
// text, as a full file area (#472): a longer write keeps only its start, as
// LittleFS does, and is told by reading it back. 0: no limit.
inline size_t s_stubCapacity = 0;

inline bool read(String& url, String& fingerprint) {
    if (s_stubCannotKeep) return false;
    url = s_stubUrl;
    fingerprint = s_stubFingerprint;
    return true;
}

inline bool write(const String& url, const String& fingerprint) {
    if (s_stubCannotKeep) return false;
    String stored = recordText(url, fingerprint);
    if (s_stubCapacity > 0 && stored.length() > s_stubCapacity) {
        stored = stored.substring(0, static_cast<int>(s_stubCapacity));
    }
    if (!recordTextKept(stored, url, fingerprint)) {
        // As the ESP8266 write: a record cut short is removed, never read.
        s_stubUrl = "";
        s_stubFingerprint = "";
        return false;
    }
    s_stubUrl = url;
    s_stubFingerprint = fingerprint;
    return true;
}

} // namespace InstallRecord
} // namespace HAL
} // namespace DomoticsCore

#endif // DOMOTICS_CORE_INSTALL_RECORD_STUB_H

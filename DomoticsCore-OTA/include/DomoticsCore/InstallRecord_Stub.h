#ifndef DOMOTICS_CORE_INSTALL_RECORD_STUB_H
#define DOMOTICS_CORE_INSTALL_RECORD_STUB_H

/**
 * @file InstallRecord_Stub.h
 * @brief The host's OTA install record (#454): in memory, it outlives a
 *        component as the record outlives a restart on a board. See
 *        InstallRecord_HAL.h.
 */

#include <DomoticsCore/Platform_HAL.h>

namespace DomoticsCore {
namespace HAL {
namespace InstallRecord {

inline String s_stubUrl;
inline String s_stubFingerprint;
// A test sets this for a device that cannot keep the record at all (#472):
// a read finds none, a write keeps nothing.
inline bool s_stubCannotKeep = false;

inline bool read(String& url, String& fingerprint) {
    if (s_stubCannotKeep) return false;
    url = s_stubUrl;
    fingerprint = s_stubFingerprint;
    return true;
}

inline bool write(const String& url, const String& fingerprint) {
    if (s_stubCannotKeep) return false;
    s_stubUrl = url;
    s_stubFingerprint = fingerprint;
    return true;
}

} // namespace InstallRecord
} // namespace HAL
} // namespace DomoticsCore

#endif // DOMOTICS_CORE_INSTALL_RECORD_STUB_H

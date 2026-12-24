#ifndef DOMOTICS_CORE_INSTALL_RECORD_TEXT_H
#define DOMOTICS_CORE_INSTALL_RECORD_TEXT_H

/**
 * @file InstallRecord_Text.h
 * @brief The OTA install record as text (#472), for the stores that keep it
 *        as bytes: the ESP8266 file and the host's stub. See
 *        InstallRecord_HAL.h.
 *
 * The record is the address, then the fingerprint, each ended by a newline. A
 * store that runs out of room part way (a full LittleFS) keeps only the start
 * of it: the address alone looked like a record with no fingerprint, and was
 * counted as kept. A write is kept only when the store gives back the whole
 * text, and a read takes only a whole one.
 */

#include <DomoticsCore/Platform_HAL.h>

namespace DomoticsCore {
namespace HAL {
namespace InstallRecord {

inline String recordText(const String& url, const String& fingerprint) {
    String text;
    text.reserve(url.length() + fingerprint.length() + 2);
    text += url;
    text += '\n';
    text += fingerprint;
    text += '\n';
    return text;
}

// True when the text a store gives back is the whole record written.
inline bool recordTextKept(const String& storedText, const String& url, const String& fingerprint) {
    return storedText == recordText(url, fingerprint);
}

// Reads a whole record: false for a text cut short (a write that ran out of
// room), which holds no fingerprint to trust.
inline bool parseRecordText(const String& text, String& url, String& fingerprint) {
    const int first = text.indexOf('\n');
    if (first < 0) return false;
    const int second = text.indexOf('\n', first + 1);
    if (second < 0 || second != static_cast<int>(text.length()) - 1) return false;
    url = text.substring(0, first);
    fingerprint = text.substring(first + 1, second);
    return true;
}

} // namespace InstallRecord
} // namespace HAL
} // namespace DomoticsCore

#endif // DOMOTICS_CORE_INSTALL_RECORD_TEXT_H

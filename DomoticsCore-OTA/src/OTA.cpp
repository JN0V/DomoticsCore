#include "DomoticsCore/OTA.h"
#include "DomoticsCore/Events.h"
#include "DomoticsCore/OTAEvents.h"
#include "DomoticsCore/Platform_HAL.h"  // For HAL::SHA256
#include "DomoticsCore/Update_HAL.h"
#include "DomoticsCore/InstallRecord_HAL.h"
#include <ArduinoJson.h>
#include <cstring>

#include "DomoticsCore/Logger.h"

using namespace DomoticsCore::Components;

namespace {

// #506: what an install refused for a hash that could not run says. On an ESP32
// the hash needs memory of its own (PSA crypto on Arduino core 4) and may find none.
const char* const SHA256_UNAVAILABLE = "SHA256 could not be computed";

// #454: a fingerprint of a firmware's bytes, to tell whether the update
// address still serves the firmware installed from it. Not a trust decision
// (a match only skips an install), so FNV-1a 64 and the byte count suffice,
// and unlike HAL::SHA256 it needs no platform: the native stub digests
// everything to zeros.
class Fingerprint {
public:
    void update(const uint8_t* data, size_t len) {
        for (size_t i = 0; i < len; ++i) {
            hash_ ^= data[i];
            hash_ *= 0x100000001B3ULL;
        }
        size_ += len;
    }
    String toString() const {
        char buf[40];
        snprintf(buf, sizeof(buf), "%lu:%08lx%08lx",
                 static_cast<unsigned long>(size_),
                 static_cast<unsigned long>((hash_ >> 32) & 0xFFFFFFFFUL),
                 static_cast<unsigned long>(hash_ & 0xFFFFFFFFUL));
        return String(buf);
    }
private:
    uint64_t hash_ = 0xCBF29CE484222325ULL;
    size_t size_ = 0;
};

// The status after an install whose reboot is left to a person.
const char* const kAppliedAwaitingReboot = "Update applied. Reboot to finish.";
// #472: the status after an install from the update address whose record
// could not be kept. Restarting by itself, the device would install the same
// firmware again at the next check, and so on every check.
const char* const kAppliedRecordNotKept =
    "Update applied. Reboot to finish: the device cannot keep the record of this install, so it does not restart by itself";

String toHex(const uint8_t* data, size_t len) {
    static const char* hex = "0123456789ABCDEF";
    String out;
    out.reserve(len * 2);
    for (size_t i = 0; i < len; ++i) {
        out += hex[(data[i] >> 4) & 0x0F];
        out += hex[data[i] & 0x0F];
    }
    return out;
}

const char* stateToString(OTAComponent::State state) {
    switch (state) {
        case OTAComponent::State::Idle: return "idle";
        case OTAComponent::State::Checking: return "checking";
        case OTAComponent::State::Downloading: return "downloading";
        case OTAComponent::State::Applying: return "applying";
        case OTAComponent::State::RebootPending: return "reboot_pending";
        case OTAComponent::State::Error: return "error";
    }
    return "unknown";
}

} // namespace

// Restore constructor and helper methods outside anonymous namespace
OTAComponent::OTAComponent(const OTAConfig& cfg) : config(cfg) {
    metadata.name = "OTA";
    metadata.version = "1.11.3";  // x-release-please-version
    metadata.description = "Secure over-the-air firmware updates";
    metadata.author = "DomoticsCore";
    metadata.category = "system";
}

void OTAComponent::transition(State nextState, const String& reason) {
    state = nextState;
    stateChangeMillis = HAL::Platform::getMillis();
    lastProgressPublishMillis = stateChangeMillis;
    if (!reason.isEmpty()) {
        lastResult = reason;
    }
    const String reasonSuffix = reason.isEmpty() ? String("") : String(" | ") + reason;
    DLOG_I(LOG_OTA, "State -> %s%s", stateToString(state), reasonSuffix.c_str());
}

bool OTAComponent::shouldCheckNow() const {
    if (config.checkIntervalMs == 0) return false;
    // Elapsed time since the check was scheduled: unsigned subtraction
    // stays right across the wrap of the millisecond counter.
    return HAL::Platform::getMillis() - checkScheduledMillis >= checkDelayMillis;
}

bool OTAComponent::triggerUpdateFromUrl(const String& url, bool force) {
    return triggerUpdateFromUrl(url, String(""), force);
}

bool OTAComponent::triggerUpdateFromUrl(const String& url, const String& expectedSha256, bool force) {
    if (url.isEmpty()) return false;
    if (config.requireDownloadHash && expectedSha256.isEmpty()) {
        lastError = "Firmware hash required";
        DLOG_W(LOG_OTA, "URL install refused: requireDownloadHash is set and no SHA-256 was supplied");
        return false;
    }
    pendingUrl = url;
    pendingUrlSha256 = expectedSha256;
    pendingUrlForce = force;
    pendingUrlUpdate = true;
    return true;
}

ComponentStatus OTAComponent::begin() {
    state = State::Idle;
    stateChangeMillis = HAL::Platform::getMillis();
    lastProgressPublishMillis = stateChangeMillis;
    checkScheduledMillis = HAL::Platform::getMillis();
    checkDelayMillis = config.checkIntervalMs;
    lastResult = "Idle";
    lastError.clear();
    pendingCheck = false;
    pendingForce = false;
    pendingUrlUpdate = false;
    pendingUrlForce = false;
    pendingUrl.clear();
    pendingUrlSha256.clear();
    installAwaitingReboot = false;
    awaitingRebootStatus = nullptr;
    awaitingUnkeptFingerprint.clear();
    uploadSession = UploadSession{};
    progress = 0.0f;
    downloadedBytes = 0;
    totalBytes = 0;
    lastLoggedProgress = -1.0f;
    lastLoggedBytes = 0;
    return ComponentStatus::Success;
}

void OTAComponent::loop() {
    if (state == State::RebootPending && config.autoReboot) {
        // #423: a firmware is installed and the restart onto it is waiting its
        // two seconds. A second install asked now (a double click) used to run:
        // its failed download left the Error state and the restart never came,
        // its good one wrote the firmware again and moved the restart later.
        // A check, by hand or periodic, would do the same through the update
        // address, or write "No update URL configured" over the message. Drop
        // them all: the restart, at its time, is the only thing left to do.
        if (pendingUrlUpdate || pendingCheck) {
            DLOG_W(LOG_OTA, "Update or check ignored: restart onto the installed firmware pending");
        }
        pendingUrlUpdate = false;
        pendingUrlForce = false;
        pendingUrl.clear();
        pendingUrlSha256.clear();
        pendingCheck = false;
        pendingForce = false;
        if (shouldCheckNow()) {
            scheduleNextCheck();
        }
    } else if (pendingUrlUpdate) {
        const bool force = pendingUrlForce;
        const String url = pendingUrl;
        const String sha256 = pendingUrlSha256;
        pendingUrlUpdate = false;
        pendingUrlForce = false;
        pendingUrl.clear();
        pendingUrlSha256.clear();
        installFromUrl(url, sha256, force);
    } else if (pendingCheck) {
        const bool force = pendingForce;
        pendingCheck = false;
        pendingForce = false;
        performCheck(force);
    } else if (shouldCheckNow()) {
        // Move the next due time on before running: performCheck() returns
        // early without rescheduling when no update address is configured,
        // which left the check due on every later loop, erasing whatever the
        // status said (an install's result included) every few milliseconds.
        // The paths of performCheck() that reschedule still do, after this.
        scheduleNextCheck();
        // With no update address the automatic check has nothing to fetch and
        // only writes "No update URL configured". After an install with the
        // reboot left to a person, that text replaced the message asking for
        // the restart within the hour (#408): leave the message in place until
        // the restart. A check asked by hand still answers.
        const bool noAddress = config.manifestUrl.isEmpty() && config.updateUrl.isEmpty();
        if (!(noAddress && lastResult == kAppliedAwaitingReboot)) {
            performCheck(false);
        }
    }

    if (state == State::RebootPending && config.autoReboot) {
        // Read the clock here, after the work above: an install in this very
        // loop stamps stateChangeMillis later than a time read at the top of
        // the loop, and the unsigned difference then wraps to a huge value,
        // restarting at once instead of two seconds later.
        const unsigned long now = HAL::Platform::getMillis();
        if (now - stateChangeMillis > 2000UL) {  // 2 seconds to allow final UI update
            DLOG_I(LOG_OTA, "Rebooting to apply firmware update");
            HAL::Platform::delayMs(100);
            HAL::restart();
        }
    }
}

ComponentStatus OTAComponent::shutdown() {
    if (uploadSession.active) {
        HAL::OTAUpdate::abort();
        uploadSha.abort();
    }
    state = State::Idle;
    return ComponentStatus::Success;
}

bool OTAComponent::triggerImmediateCheck(bool force) {
    pendingCheck = true;
    pendingForce = force;
    return true;
}

bool OTAComponent::beginUpload(size_t expectedSize, const String& expectedSha256) {
    if (uploadSession.active) {
        lastError = "Upload already in progress";
        return false;
    }
    // #423: an installed firmware is waiting its restart. Opening a new update
    // would erase it and leave the restart cancelled; refused before begin().
    if (state == State::RebootPending && config.autoReboot) {
        lastError = "Restart pending";
        DLOG_W(LOG_OTA, "Upload rejected: restart onto the installed firmware pending");
        return false;
    }

    // SEC-7: refuse before HAL::OTAUpdate::begin(), which erases flash. A refusal
    // after that point would have destroyed the running firmware to reject an
    // upload it never intended to install.
    if (config.requireUploadHash && expectedSha256.isEmpty()) {
        lastError = "Firmware hash required";
        DLOG_W(LOG_OTA, "Upload rejected: requireUploadHash is set and no SHA-256 was supplied");
        return false;
    }

    // SEC-8: maxDownloadSize used to apply only to the transfer this device
    // initiates, and not to the one anybody could POST. Refused here, before
    // begin() opens an update, for the same reason as the hash check above.
    //
    // SEC-9: expectedSize is what the sender *announced*, and on the browser
    // path OTAWebUI announces request->contentLength() — the whole multipart
    // body, framing included, measured at 220 bytes over the firmware on both
    // boards. That makes it an upper bound rather than a size, so this check
    // can only ever over-refuse, never under-refuse, and the log has to say
    // which number it compared. The ceiling that *decides* is the one in
    // acceptUploadChunk(), which counts the bytes that actually arrive; this
    // one exists to refuse the obviously-oversized before an update is opened
    // at all. That ordering is not cosmetic: HAL::OTAUpdate::begin() targets
    // esp_ota_get_next_update_partition(), which holds the image canRollBack()
    // would boot — and on a single-slot ESP32 is the running code itself. See
    // the partition note in DomoticsCore-OTA/platformio.ini.
    if (config.maxDownloadSize > 0 && expectedSize > config.maxDownloadSize) {
        lastError = "Firmware too large";
        // Kept short on purpose: DLOG_W formats into DOMOTICS_DLOG_BUF_SIZE, which
        // is 128 bytes on ESP8266 (Platform_ESP8266.h:49). At 96 characters with
        // two 10-digit figures this fits; a longer sentence would be truncated on
        // the one platform where the ceiling is tightest.
        DLOG_W(LOG_OTA, "Upload rejected: %lu announced bytes (framing included) against a %lu byte ceiling",
               static_cast<unsigned long>(expectedSize),
               static_cast<unsigned long>(config.maxDownloadSize));
        return false;
    }

    size_t updateSize = expectedSize > 0 ? expectedSize : UPDATE_SIZE_UNKNOWN;
    if (!HAL::OTAUpdate::begin(updateSize)) {
        lastError = HAL::OTAUpdate::errorString();
        return false;
    }
    // The update opened rewrites whatever a previous install staged.
    installAwaitingReboot = false;
    awaitingRebootStatus = nullptr;
    awaitingUnkeptFingerprint.clear();

    // A previous session may have been abandoned without finishing its digest.
    uploadSha.abort();
    uploadSha.begin();

    uploadSession = UploadSession{};
    uploadSession.active = true;
    uploadSession.expected = expectedSize;
    uploadSession.received = 0;
    uploadSession.success = false;
    uploadSession.error.clear();
    uploadSession.expectedSha256 = expectedSha256;

    totalBytes = expectedSize;
    downloadedBytes = 0;
    progress = 0.0f;
    lastLoggedProgress = 0.0f;
    lastLoggedBytes = 0;

    transition(State::Downloading, "Manual upload started");
    lastResult = "Uploading firmware";
    if (expectedSize > 0) {
        DLOG_I(LOG_OTA, "Upload started | expected bytes=%lu", static_cast<unsigned long>(expectedSize));
    } else {
        DLOG_I(LOG_OTA, "Upload started | expected bytes=unknown");
    }
    // BUG-21: the lifecycle event. EVENT_INFO below is kept because the published
    // reference names it as the upload-start signal and this library is installed
    // by version — removing it would break whoever followed the documentation.
    publishStatusEvent(DomoticsCore::OTAEvents::EVENT_START, [this](JsonDocument& doc){
        doc["success"] = true;
        doc["source"] = "upload";
        doc["total"] = totalBytes;
    }, false);
    publishStatusEvent(DomoticsCore::OTAEvents::EVENT_INFO, [this](JsonDocument& doc){
        doc["success"] = true;
        doc["message"] = "Upload started";
        doc["source"] = "upload";
    }, false);
    return true;
}

bool OTAComponent::acceptUploadChunk(const uint8_t* data, size_t length) {
    if (!uploadSession.active) {
        // A session closed by its own failure keeps that failure as the answer.
        lastError = uploadSession.error.isEmpty() ? String("Upload not active") : uploadSession.error;
        return false;
    }
    if (!data || length == 0) {
        return true;
    }

    // SEC-8: the announced size is a number the sender chose, and beginUpload(0)
    // means it announced nothing at all. Counting what actually arrives is the
    // only check that holds in either case.
    if (config.maxDownloadSize > 0 &&
        uploadSession.received + length > config.maxDownloadSize) {
        lastError = "Firmware too large";
        DLOG_W(LOG_OTA, "Upload aborted: %lu bytes would pass a %lu byte ceiling",
               static_cast<unsigned long>(uploadSession.received + length),
               static_cast<unsigned long>(config.maxDownloadSize));
        uploadSession.error = lastError;
        HAL::OTAUpdate::abort();
        uploadSha.abort();
        uploadSession.active = false;
        transition(State::Error, lastError);
        publishStatusEvent(DomoticsCore::OTAEvents::EVENT_ERROR, [this](JsonDocument& doc){
            doc["success"] = false;
            doc["error"] = lastError.c_str();
            doc["source"] = "upload";
        }, false);
        return false;
    }

    size_t written = HAL::OTAUpdate::write(const_cast<uint8_t*>(data), length);
    if (written != length) {
        lastError = HAL::OTAUpdate::errorString();
        uploadSession.error = lastError;
        HAL::OTAUpdate::abort();
        uploadSha.abort();
        uploadSession.active = false;
        transition(State::Error, lastError);
        publishStatusEvent(DomoticsCore::OTAEvents::EVENT_ERROR, [this](JsonDocument& doc){
            doc["success"] = false;
            doc["error"] = lastError.c_str();
            doc["source"] = "upload";
        }, false);
        return false;
    }

    // Hash what was written, not what was offered — the same distinction
    // installFromUrl makes.
    uploadSha.update(data, written);

    uploadSession.received += written;

    downloadedBytes = uploadSession.received;

    // Update progress based on received bytes
    if (uploadSession.expected > 0) {
        progress = (uploadSession.received * 100.0f) / static_cast<float>(uploadSession.expected);
    } else {
        progress = 0.0f;
    }

    // Log progress periodically
    if (uploadSession.expected > 0) {
        float delta = fabs(progress - lastLoggedProgress);
        if (delta >= 10.0f || (uploadSession.received - lastLoggedBytes) >= 256 * 1024) {
            DLOG_I(LOG_OTA, "Upload progress: %.1f%% (%lu/%lu bytes)",
                   static_cast<double>(progress),
                   static_cast<unsigned long>(uploadSession.received),
                   static_cast<unsigned long>(uploadSession.expected));
            lastLoggedProgress = progress;
            lastLoggedBytes = uploadSession.received;
        }
    } else if ((uploadSession.received - lastLoggedBytes) >= 256 * 1024) {
        DLOG_I(LOG_OTA, "Upload received: %lu bytes (no size known)", static_cast<unsigned long>(uploadSession.received));
        lastLoggedBytes = uploadSession.received;
    }

    // Throttle progress broadcasts to avoid EventBus queue overflow (every 1 second)
    const unsigned long now = HAL::Platform::getMillis();
    if ((now - lastProgressPublishMillis) > 1000) {
        publishStatusEvent(DomoticsCore::OTAEvents::EVENT_PROGRESS, [this](JsonDocument& doc){
            doc["success"] = true;
            doc["source"] = "upload";
            doc["bytes"] = uploadSession.received;
            doc["total"] = uploadSession.expected;
        }, false);
        lastProgressPublishMillis = now;
    }
    return true;
}

bool OTAComponent::finalizeUpload() {
    if (!uploadSession.active) {
        // A session closed by its own failure keeps that failure as the answer.
        lastError = uploadSession.error.isEmpty() ? String("Upload not active") : uploadSession.error;
        return false;
    }

    DLOG_I(LOG_OTA, "Upload finalizing | received=%lu bytes",
           static_cast<unsigned long>(uploadSession.received));

    // SEC-9: the transfer is over, so the announced figure has outlived its
    // usefulness and the counted one is now known exactly. Narrowed here, above
    // the first event that reports it, so ota/end and ota/completed cannot give
    // two different totals for one upload. The announced figure survives only as
    // ota/progress's denominator, where it is the only number there is.
    //
    // finalizeUpdateOperation() later does downloadedBytes = totalBytes to make
    // the completion event self-consistent. That is defensible for a download,
    // where totalBytes is what the server announced, and wrong for an upload,
    // where it is the multipart envelope. Narrowing here rather than in that
    // shared helper leaves the download path exactly as it was — including its
    // own version of this overstatement, which is recorded in TEST-8.
    //
    // NOT PINNED BY ANY TEST. The ordering is invisible to the native suite: the
    // EventBus dispatches after publish, so a subscriber reading getTotalBytes()
    // always sees the narrowed value whatever the order, and reading the payload
    // itself needs on<String>, which is BUG-30's use-after-free. A test asserting
    // this was written, was proved vacuous by moving this line back, and was
    // deleted rather than kept as decoration.
    totalBytes = uploadSession.received;

    // BUG-21: the transfer is over and the verdict is not in yet — which is what
    // "before verification" in the OTAEvents.h contract means. Emitted here so a
    // subscriber can tell a transfer that died from an image that was rejected.
    publishStatusEvent(DomoticsCore::OTAEvents::EVENT_END, [this](JsonDocument& doc){
        doc["success"] = true;
        doc["source"] = "upload";
        doc["bytes"] = uploadSession.received;
        doc["total"] = totalBytes;
    }, false);

    // SEC-7: verify before committing, on the ordering SEC-2 established.
    // end(true) is the point of no return — it switches the ESP32 boot partition
    // and stages the ESP8266 eboot copy — and no Arduino core lets the
    // application undo it. See the contract in Update_HAL.h.
    // #506: a hash that could not start (an ESP32 short of memory for it) leaves
    // no digest to verify, and the image is refused for that, saying so.
    uint8_t digest[32];
    const bool hashed = uploadSha.finish(digest);
    const char* refusal = nullptr;
    if (!hashed) {
        refusal = SHA256_UNAVAILABLE;
    } else if (!uploadSession.expectedSha256.isEmpty() &&
               !verifySha256(digest, uploadSession.expectedSha256)) {
        refusal = "SHA256 mismatch";
    }

    if (refusal) {
        if (!hashed) DLOG_E(LOG_OTA, "Upload refused: the SHA-256 of the image could not be computed");
        lastError = refusal;
        uploadSession.error = lastError;
        HAL::OTAUpdate::abort();
        uploadSession.active = false;
        transition(State::Error, lastError);
        publishStatusEvent(DomoticsCore::OTAEvents::EVENT_ERROR, [this](JsonDocument& doc){
            doc["success"] = false;
            doc["error"] = lastError.c_str();
            doc["source"] = "upload";
        }, false);
        return false;
    }

    if (!HAL::OTAUpdate::end(true)) {
        lastError = HAL::OTAUpdate::errorString();
        uploadSession.error = lastError;
        HAL::OTAUpdate::abort();
        uploadSession.active = false;
        transition(State::Error, lastError);
        publishStatusEvent(DomoticsCore::OTAEvents::EVENT_ERROR, [this](JsonDocument& doc){
            doc["success"] = false;
            doc["error"] = lastError.c_str();
            doc["source"] = "upload";
        }, false);
        return false;
    }

    // An upload comes from no address: no check skips for it (#454).
    recordInstall("", "");
    uploadSession.success = true;
    uploadSession.active = false;
    DLOG_I(LOG_OTA, "Upload finalized | bytes=%lu", static_cast<unsigned long>(uploadSession.received));
    finalizeUpdateOperation("upload", config.autoReboot);
    return true;
}

void OTAComponent::abortUpload(const String& reason) {
    if (!uploadSession.active) {
        return;
    }
    HAL::OTAUpdate::abort();
    uploadSha.abort();
    uploadSession.active = false;
    uploadSession.success = false;
    uploadSession.error = reason;
    lastError = reason;
    transition(State::Error, reason);
    publishStatusEvent(DomoticsCore::OTAEvents::EVENT_ERROR, [this](JsonDocument& doc){
        doc["success"] = false;
        doc["error"] = lastError.c_str();
        doc["source"] = "upload";
    }, false);
}

bool OTAComponent::isIdle() const {
    return state == State::Idle || state == State::Error;
}

bool OTAComponent::isBusy() const {
    return state == State::Checking || state == State::Downloading || state == State::Applying;
}

void OTAComponent::scheduleNextCheck(uint32_t delayMs) {
    if (config.checkIntervalMs == 0 && delayMs == 0) {
        return;
    }
    unsigned long interval = delayMs ? delayMs : config.checkIntervalMs;
    checkScheduledMillis = HAL::Platform::getMillis();
    checkDelayMillis = interval;
}

bool OTAComponent::performCheck(bool force) {
    if (!force && config.manifestUrl.isEmpty() && config.updateUrl.isEmpty()) {
        lastResult = "No update URL configured";
        return false;
    }

    // #436: with no manifest the update address carries no version, so a
    // check cannot tell the firmware it serves from the one just installed.
    // Once that install waits a person's restart, every later check (the
    // hourly one, or "check now") downloaded and wrote it again, wearing
    // the flash, until someone restarted. Leave the installed firmware and
    // the message asking for the restart in place; the first check after
    // the restart runs as on any start. This holds for a forced check too:
    // the page's "Check for Updates" and POST /api/ota/check ask with force,
    // and with no manifest there is no version force could override. An
    // upload, or an install from an address a person gives, still installs.
    //
    // #472: an install from the update address whose record was not kept
    // waits a restart too, but that is the device's own doing, not a
    // person's choice: the address may serve another firmware meanwhile.
    // Such a check, forced or not, downloads without writing and compares;
    // only a firmware other than the one waiting is installed.
    if (config.manifestUrl.isEmpty() && installAwaitingReboot) {
        if (awaitingUnkeptFingerprint.isEmpty() || config.updateUrl.isEmpty()) {
            DLOG_I(LOG_OTA, "Check skipped: installed firmware waits a manual reboot");
            scheduleNextCheck();
            return true;
        }
        transition(State::Checking, "Checking for updates");
        String served;
        if (!fingerprintFromUrl(config.updateUrl, served)) {
            keepAskingForRestart();
            scheduleNextCheck();
            return false;
        }
        if (served == awaitingUnkeptFingerprint) {
            DLOG_I(LOG_OTA, "Check: the update address serves the firmware waiting a reboot");
            transition(State::Idle, "No update needed");
            lastResult = kAppliedRecordNotKept;  // still the restart to ask for
            scheduleNextCheck();
            return true;
        }
        const bool ok = installFromUrl(config.updateUrl, String(""), force || config.allowDowngrades);
        scheduleNextCheck();
        return ok;
    }

    transition(State::Checking, "Checking for updates");

    ManifestInfo manifest;
    if (!config.manifestUrl.isEmpty()) {
        manifest = fetchManifest();
        if (!manifest.valid) {
            lastError = "Failed to fetch manifest";
            transition(State::Error, lastError);
            keepAskingForRestart();
            scheduleNextCheck();
            return false;
        }
        // #524: a manifest's version is compared with the running firmware's
        // (OTAConfig::firmwareVersion), never with this library's release.
        // With none given there is nothing to compare with: refuse rather
        // than guess, since a guess installs the same firmware every hour.
        // A forced check still installs, as the page's button always did.
        if (!force && !manifest.version.isEmpty() && config.firmwareVersion.isEmpty()) {
            DLOG_W(LOG_OTA, "Manifest version %s ignored: OTAConfig::firmwareVersion not set",
                   manifest.version.c_str());
            transition(State::Idle, "Firmware version not set");
            scheduleNextCheck();
            return false;
        }
        if (!force && !manifest.version.isEmpty() && !isNewerVersion(manifest.version) && !config.allowDowngrades) {
            lastResult = "Firmware already up to date";
            transition(State::Idle, "No update needed");
            scheduleNextCheck();
            return true;
        }
    } else {
        manifest.url = config.updateUrl;
        manifest.valid = true;
        // #454: the address carries no version. Once the firmware installed
        // from it runs (installed with automatic reboot on, then restarted
        // onto), a check that is not
        // forced downloads without writing and compares: the same firmware
        // is not written again, so no restart follows it every hour. A forced
        // check, an upload and an install from an address a person gives
        // still install. Before that firmware runs (a first install, a failed
        // one, another address) the check installs at once, as before.
        loadRunningRecord();
        if (!force && !runningFingerprint.isEmpty() && runningFromUrl == config.updateUrl) {
            String served;
            if (!fingerprintFromUrl(config.updateUrl, served)) {
                scheduleNextCheck();
                return false;
            }
            if (served == runningFingerprint) {
                DLOG_I(LOG_OTA, "Check: the update address serves the firmware running");
                lastResult = "Firmware already up to date";
                transition(State::Idle, "No update needed");
                scheduleNextCheck();
                return true;
            }
        }
    }

    if (manifest.url.isEmpty()) {
        lastError = "Manifest missing URL";
        transition(State::Error, lastError);
        scheduleNextCheck();
        return false;
    }

    bool ok = installFromUrl(manifest.url, manifest.sha256, force || config.allowDowngrades);
    if (!manifest.version.isEmpty()) {
        lastVersionSeen = manifest.version;
    }
    scheduleNextCheck();
    return ok;
}

void OTAComponent::loadRunningRecord() {
    if (runningRecordLoaded) return;
    runningRecordLoaded = true;
    if (!HAL::InstallRecord::read(runningFromUrl, runningFingerprint)) {
        runningFromUrl.clear();
        runningFingerprint.clear();
    }
}

void OTAComponent::keepAskingForRestart() {
    // #483: a check that failed (the update server down) wrote its error over
    // the message asking for the restart, and the page said nothing of the
    // installed firmware still waiting until a check succeeded. The error
    // stays in getLastError() and the state; the status names both.
    if (!installAwaitingReboot) return;
    const char* waiting = awaitingRebootStatus ? awaitingRebootStatus : kAppliedAwaitingReboot;
    String status;
    status.reserve(lastResult.length() + strlen(waiting) + 16);
    status = "Check failed (";
    status += lastResult;
    status += "). ";
    status += waiting;
    lastResult = status;
    DLOG_W(LOG_OTA, "Check failed; the firmware waiting a reboot stays as it is");
}

bool OTAComponent::recordInstall(const String& url, const String& fingerprint) {
    // Read this boot's record first: the one written now describes the
    // firmware after the restart, not the one running.
    loadRunningRecord();
    if (!HAL::InstallRecord::write(url, fingerprint)) {
        // #483: what follows depends on the caller (a restart left to a
        // person, see installFromUrl()); this line only says what failed.
        DLOG_W(LOG_OTA, "Install record not kept: this install is not known after a restart");
        return false;
    }
    return true;
}

bool OTAComponent::fingerprintFromUrl(const String& url, String& outFingerprint) {
    if (!downloader) {
        lastError = "No downloader set";
        transition(State::Error, lastError);
        return false;
    }
    Fingerprint fingerprint;
    size_t received = 0;
    size_t announcedSize = 0;
    lastError.clear();
    // Nothing is opened for writing: the bytes are only counted and hashed.
    const bool ok = downloader(url, announcedSize, [this, &fingerprint, &received, &announcedSize](const uint8_t* data, size_t len) -> bool {
        if (config.maxDownloadSize > 0 &&
            (announcedSize > config.maxDownloadSize || received + len > config.maxDownloadSize)) {
            lastError = "Firmware too large";
            return false;
        }
        if (len == 0) return true;
        fingerprint.update(data, len);
        received += len;
        // #516: this download runs in loop(); bytes arriving feed the loop
        // watchdog (yield() does not), an empty read does not.
        HAL::Platform::feedLoopWatchdog();
        HAL::Platform::yield();
        return true;
    });
    if (!ok) {
        transition(State::Error, lastError.isEmpty() ? String("Download failed") : lastError);
        publishStatusEvent(DomoticsCore::OTAEvents::EVENT_ERROR, [this](JsonDocument& doc){
            doc["success"] = false;
            doc["error"] = lastError.c_str();
            doc["source"] = "download";
        }, false);
        return false;
    }
    outFingerprint = fingerprint.toString();
    return true;
}

OTAComponent::ManifestInfo OTAComponent::fetchManifest() {
    ManifestInfo info;
    if (config.manifestUrl.isEmpty()) {
        return info;
    }
    if (!manifestFetcher) {
        DLOG_E(LOG_OTA, "No manifest fetcher set");
        return info;
    }
    String payload;
    if (!manifestFetcher(config.manifestUrl, payload)) {
        DLOG_E(LOG_OTA, "Manifest fetch failed");
        return info;
    }
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, payload.c_str());
    if (err) {
        DLOG_E(LOG_OTA, "Manifest JSON parse failed: %s", err.c_str());
        return info;
    }

    const char* ver = doc["version"] | "";
    const char* urlStr = doc["url"] | "";
    const char* sha = doc["sha256"] | "";
    const char* sig = doc["signature"] | "";
    info.version = ver;
    info.url = urlStr;
    info.sha256 = sha;
    info.signature = sig;
    info.valid = true;
    return info;
}

bool OTAComponent::installFromUrl(const String& url, const String& expectedSha256, bool allowDowngrade) {
    if (url.isEmpty()) {
        return false;
    }
    // #436: an install from an address replaces the message asking for the
    // restart, whatever its outcome. A failed one (no answer, refused) leaves
    // the device as before any install on main: the next check, periodic or
    // by hand, downloads and installs again. Only a check skips while the
    // flag is set, so this runs for a person's install alone.
    installAwaitingReboot = false;
    awaitingRebootStatus = nullptr;
    awaitingUnkeptFingerprint.clear();
    if (!downloader) {
        lastError = "No downloader set";
        transition(State::Error, lastError);
        return false;
    }
    // Refused before the download opens an update, as beginUpload() refuses before erasing.
    if (config.requireDownloadHash && expectedSha256.isEmpty()) {
        lastError = "Firmware hash required";
        transition(State::Error, lastError);
        return false;
    }

    // Prepare update
    transition(State::Downloading, "Downloading firmware");
    downloadedBytes = 0;
    progress = 0.0f;

    // BUG-21: see beginUpload() — same lifecycle event, other entry point.
    publishStatusEvent(DomoticsCore::OTAEvents::EVENT_START, [this, &url](JsonDocument& doc){
        doc["success"] = true;
        doc["source"] = "download";
        doc["url"] = url.c_str();
    }, false);

    HAL::SHA256 shaCtx;
    Fingerprint fingerprint;

    bool started = false;
    size_t announcedSize = 0;
    bool ok = downloader(url, announcedSize, [this, &started, &announcedSize, &shaCtx, &fingerprint](const uint8_t* data, size_t len) -> bool {
        if (!started) {
            totalBytes = announcedSize;
            if (config.maxDownloadSize > 0 && totalBytes > config.maxDownloadSize) {
                lastError = "Firmware too large";
                return false;
            }
            size_t updateSize = totalBytes > 0 ? totalBytes : UPDATE_SIZE_UNKNOWN;
            if (!HAL::OTAUpdate::begin(updateSize)) {
                lastError = HAL::OTAUpdate::errorString();
                return false;
            }
            started = true;
        }
        if (len == 0) return true;
        // SEC-8: the check above trusts the size the server announced. This one
        // counts what it actually sent, which is the only figure a lying server
        // does not control.
        if (config.maxDownloadSize > 0 && downloadedBytes + len > config.maxDownloadSize) {
            lastError = "Firmware too large";
            DLOG_W(LOG_OTA, "Download aborted: %lu bytes would pass a %lu byte ceiling",
                   static_cast<unsigned long>(downloadedBytes + len),
                   static_cast<unsigned long>(config.maxDownloadSize));
            return false;
        }
        size_t written = HAL::OTAUpdate::write(const_cast<uint8_t*>(data), len);
        if (written != len) {
            lastError = HAL::OTAUpdate::errorString();
            return false;
        }
        shaCtx.update(data, written);
        fingerprint.update(data, written);
        downloadedBytes += written;
        if (totalBytes > 0) {
            progress = (downloadedBytes * 100.0f) / static_cast<float>(totalBytes);
        }
        // #516: this download runs in loop(), which the loop watchdog guards;
        // yield() does not feed it, so each piece that brought bytes does. An
        // empty read (len 0, returned above) does not: a stalled server still
        // lets the watchdog restart the device.
        HAL::Platform::feedLoopWatchdog();
        HAL::Platform::yield();
        return true;
    });

    if (!ok) {
        HAL::OTAUpdate::abort();
        shaCtx.abort();
        transition(State::Error, lastError.isEmpty() ? String("Download failed") : lastError);
        publishStatusEvent(DomoticsCore::OTAEvents::EVENT_ERROR, [this](JsonDocument& doc){
            doc["success"] = false;
            doc["error"] = lastError.c_str();
            doc["source"] = "download";
        }, false);
        return false;
    }

    // TEST-8: the download half of what SEC-9 fixed for uploads, and it fails
    // both ways. totalBytes is the size the *server* announced, and
    // finalizeUpdateOperation() copies it over downloadedBytes to make the
    // completion event self-consistent — so a server announcing nothing, which is
    // what a chunked response does, completed reporting **zero bytes
    // downloaded** after transferring the whole image, and a server announcing
    // more than it sent completed reporting the larger number. SEC-8 exists
    // because that figure is one a lying server controls; it has no business
    // outliving the transfer that can be counted instead.
    //
    // Narrowed here, above the first event that reports it, for the same reason
    // finalizeUpload() narrows above its own: otherwise ota/end and ota/completed
    // give two different totals for one transfer.
    totalBytes = downloadedBytes;

    // BUG-21: transfer over, verdict not in yet. Same point in the sequence as
    // the one finalizeUpload() emits.
    publishStatusEvent(DomoticsCore::OTAEvents::EVENT_END, [this](JsonDocument& doc){
        doc["success"] = true;
        doc["source"] = "download";
        doc["bytes"] = downloadedBytes;
        doc["total"] = totalBytes;
    }, false);

    // Verify BEFORE committing. end(true) is the point of no return — it switches
    // the ESP32 boot partition and stages the ESP8266 eboot copy — and no Arduino
    // core lets the application undo it. An image that fails its hash must never
    // reach that call. See the abort()-before-end() contract in Update_HAL.h.
    // finish() releases the hash context on every platform, so the error paths
    // below need no shaCtx.abort() — only the download failure above, which
    // returns before the digest is ever finalized.
    // #506: with a hash to match, one that could not be computed refuses the
    // image under its own name rather than as a mismatch. Without one the
    // download installs unverified, as it always has.
    uint8_t digest[32];
    const bool hashed = shaCtx.finish(digest);

    if (!expectedSha256.isEmpty() && (!hashed || !verifySha256(digest, expectedSha256))) {
        lastError = hashed ? "SHA256 mismatch" : SHA256_UNAVAILABLE;
        if (!hashed) DLOG_E(LOG_OTA, "Download refused: the SHA-256 of the image could not be computed");
        HAL::OTAUpdate::abort();
        transition(State::Error, lastError);
        publishStatusEvent(DomoticsCore::OTAEvents::EVENT_ERROR, [this](JsonDocument& doc){
            doc["success"] = false;
            doc["error"] = lastError.c_str();
            doc["source"] = "download";
        }, false);
        return false;
    }

    if (!HAL::OTAUpdate::end(true)) {
        lastError = HAL::OTAUpdate::errorString();
        HAL::OTAUpdate::abort();
        transition(State::Error, lastError);
        return false;
    }

    // #454: recorded for the restart the component itself makes. With
    // automatic reboot off the restart is a person's, and #436 leaves the
    // checks after it as they were: the record is cleared, never kept stale.
    //
    // #472: a firmware from the update address whose record could not be
    // kept is left for a person's restart. Restarting by itself, the device
    // would find no record after it and install the same firmware again at
    // the next check, writing the flash and restarting every check; waiting
    // a restart, the checks install nothing (#436). The status says why.
    bool restartBySelf = config.autoReboot;
    if (config.autoReboot) {
        if (!recordInstall(url, fingerprint.toString()) && url == config.updateUrl) {
            restartBySelf = false;
        }
    } else {
        recordInstall("", "");
    }
    if (config.autoReboot && !restartBySelf) {
        DLOG_W(LOG_OTA, "Restart left to a person: the install record was not kept, a restart by itself would install the same firmware at every check");
        finalizeUpdateOperation("download", false, kAppliedRecordNotKept);
        awaitingUnkeptFingerprint = fingerprint.toString();
    } else {
        finalizeUpdateOperation("download", restartBySelf);
    }
    return true;
}

bool OTAComponent::verifySha256(const uint8_t* digest, const String& expectedHex) {
    String candidate = toHex(digest, 32);
    String expected = expectedHex;
    expected.toUpperCase();
    expected.replace(" ", "");
    expected.replace(":", "");
    return candidate.equalsIgnoreCase(expected);
}

bool OTAComponent::isNewerVersion(const String& candidate) const {
    // Parse semantic versions (major.minor.patch)
    struct Version {
        int major = 0;
        int minor = 0;
        int patch = 0;

        Version(const String& raw) {
            String v = raw;
            v.trim();
            if (v.length() > 0 && (v.charAt(0) == 'v' || v.charAt(0) == 'V')) v = v.substring(1);
            int pos1 = v.indexOf('.');
            int pos2 = pos1 >= 0 ? v.indexOf('.', pos1 + 1) : -1;

            if (pos1 > 0) major = v.substring(0, pos1).toInt();
            if (pos2 > pos1 + 1) {
                minor = v.substring(pos1 + 1, pos2).toInt();
                patch = v.substring(pos2 + 1).toInt();
            } else if (pos1 > 0) {
                minor = v.substring(pos1 + 1).toInt();
            }
        }
    };

    Version current(config.firmwareVersion);
    Version cand(candidate);

    if (cand.major > current.major) return true;
    if (cand.major < current.major) return false;
    if (cand.minor > current.minor) return true;
    if (cand.minor < current.minor) return false;
    if (cand.patch > current.patch) return true;
    return false;
}

bool OTAComponent::finalizeUpdateOperation(const String& source, bool autoRebootPending,
                                           const char* awaitingRebootResult) {
    progress = 100.0f;
    // Both live callers now narrow totalBytes to what they counted before they
    // get here — finalizeUpload() for SEC-9, installFromUrl() for TEST-8 — so
    // this is a no-op on every path a board takes, and kept only so the two
    // figures cannot disagree if a third caller ever appears. It used to be the
    // line that put the announced size back after the counted one was known.
    downloadedBytes = totalBytes;

    if (autoRebootPending) {
        transition(State::RebootPending, source + " complete");
        lastResult = "Update complete - rebooting in 2s";
        DLOG_I(LOG_OTA, "%s complete. Reboot scheduled in 2s.", source.c_str());
    } else {
        transition(State::Idle, source + " complete");
        lastResult = awaitingRebootResult ? awaitingRebootResult : kAppliedAwaitingReboot;
        installAwaitingReboot = true;
        awaitingRebootStatus = awaitingRebootResult;
        DLOG_I(LOG_OTA, "%s complete. Manual reboot required.", source.c_str());
    }

    // DC-6: Emit on the canonical EVENT_COMPLETED topic
    auto buildPayload = [this, &source, autoRebootPending](JsonDocument& doc) {
        doc["success"] = true;
        doc["source"] = source.c_str();
        doc["autoReboot"] = autoRebootPending;
        doc["bytes"] = downloadedBytes;
        doc["total"] = totalBytes;
        doc["progress"] = 100.0f;
        doc["message"] = (autoRebootPending ? "Update complete, rebooting" : "Update complete, reboot manually");
    };
    publishStatusEvent(DomoticsCore::OTAEvents::EVENT_COMPLETED, buildPayload, true);

    return true;
}

void OTAComponent::publishStatusEvent(const char* topic, std::function<void(JsonDocument&)> fn, bool sticky) {
    JsonDocument doc;
    fn(doc);
    doc["state"] = stateToString(state);
    doc["progress"] = progress;
    doc["lastResult"] = lastResult.c_str();
    // Publish the bytes, not a String: the queue deep-copies them, NUL included.
    // A short status is serialized on the stack, a longer one into one reserved buffer.
    char buf[192];
    const size_t len = measureJson(doc);
    if (len < sizeof(buf)) {
        serializeJson(doc, buf, sizeof(buf));
        emit(topic, buf, len + 1, sticky);
        return;
    }
    String payload;
    payload.reserve(len + 1);
    serializeJson(doc, payload);
    emit(topic, payload.c_str(), payload.length() + 1, sticky);
}

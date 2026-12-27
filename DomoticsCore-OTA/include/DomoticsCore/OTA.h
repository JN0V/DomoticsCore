#pragma once

/**
 * @file OTA.h
 * @brief Declares the DomoticsCore OTA component providing secure firmware updates.
 */

#include <functional>

#include "DomoticsCore/IComponent.h"
#include "DomoticsCore/Logger.h"
#include "DomoticsCore/Platform_HAL.h"  // For HAL::SHA256
#include <ArduinoJson.h>

namespace DomoticsCore {
namespace Components {

/**
 * @brief Configuration options for the OTA component.
 */
struct OTAConfig {
    String updateUrl = "";              //!< Direct firmware URL
    String manifestUrl = "";            //!< Optional manifest endpoint providing metadata
    String firmwareVersion = "";        //!< Version of the running firmware, compared with a manifest's "version" (empty: a manifest's version refuses the check)
    uint32_t checkIntervalMs = 3600000; //!< Automatic periodic check interval (0 = disabled)
    bool allowDowngrades = false;       //!< Permit installing lower semantic versions
    bool autoReboot = true;             //!< Reboot immediately after a successful update
    size_t maxDownloadSize = 0;         //!< Reject binaries larger than this (0 = unlimited)
    bool enableWebUIUpload = true;      //!< Allow manual firmware upload via WebUI helpers
    bool requireUploadHash = false;     //!< Reject uploads that carry no expected SHA-256 (SEC-7)
    bool requireDownloadHash = false;   //!< Refuse a URL install, triggered or from a manifest, that carries no expected SHA-256
    uint16_t uploadIdleTimeoutSec = 30; //!< Drop an upload whose client has been silent this long, in seconds (BUG-37); 0 = never
};

/**
 * @brief OTA component handling secure firmware downloads and manual upload helpers.
 */
class OTAComponent : public IComponent {
public:
    // Transport/provider concepts to keep OTA network-agnostic
    using ManifestFetcher = std::function<bool(const String& manifestUrl, String& outJson)>;
    using DownloadCallback = std::function<bool(const uint8_t* data, size_t len)>;
    using Downloader = std::function<bool(const String& url, size_t& totalSize, DownloadCallback onChunk)>;
    enum class State {
        Idle,
        Checking,
        Downloading,
        Applying,
        RebootPending,
        Error
    };

    OTAComponent(const OTAConfig& cfg = OTAConfig());

    // IComponent implementation
    ComponentStatus begin() override;
    void loop() override;
    ComponentStatus shutdown() override;
    const char* getTypeKey() const override { return "ota"; }

    // Control API
    bool triggerImmediateCheck(bool force = false);
    bool triggerUpdateFromUrl(const String& url, bool force = false);
    /**
     * @brief Install from `url`, verified against `expectedSha256` (hex) before
     * the image is committed. An empty digest installs unverified unless
     * `OTAConfig::requireDownloadHash` is set, which refuses it here.
     */
    bool triggerUpdateFromUrl(const String& url, const String& expectedSha256, bool force = false);
    // A string literal would otherwise convert to the bool overload's `force`.
    bool triggerUpdateFromUrl(const String& url, const char* expectedSha256, bool force = false) {
        return triggerUpdateFromUrl(url, String(expectedSha256 ? expectedSha256 : ""), force);
    }

    // Manual upload helpers (used by WebUI provider or OTA tooling)
    /**
     * @brief Open an upload session.
     *
     * @param expectedSize    Announced firmware size, 0 when unknown.
     * @param expectedSha256  Hex SHA-256 the image must match. Empty means the
     *                        upload is committed unverified — which is what the
     *                        endpoint did for every caller before SEC-7. Set
     *                        `OTAConfig::requireUploadHash` to refuse that.
     * @return false when the session could not be opened. Nothing is written to
     *         flash in that case; callers must not ignore it.
     */
    bool beginUpload(size_t expectedSize = 0, const String& expectedSha256 = "");
    bool acceptUploadChunk(const uint8_t* data, size_t length);
    bool finalizeUpload();
    void abortUpload(const String& reason);

    // State accessors
    bool isIdle() const;
    bool isBusy() const;
    State getState() const { return state; }
    float getProgress() const { return progress; }
    size_t getDownloadedBytes() const { return downloadedBytes; }
    size_t getTotalBytes() const { return totalBytes; }
    const String& getLastResult() const { return lastResult; }
    const String& getLastError() const { return lastError; }
    const String& getLastVersion() const { return lastVersionSeen; }
    
    // Standard config accessors (matching other components)
    const OTAConfig& getConfig() const { return config; }
    void setConfig(const OTAConfig& cfg) {
        // A changed interval counts from now, as it did from begin().
        const bool intervalChanged = (cfg.checkIntervalMs != config.checkIntervalMs);
        config = cfg;
        if (intervalChanged) scheduleNextCheck();
        DLOG_I(LOG_OTA, "OTA config updated: updateUrl='%s', autoReboot=%d, enableWebUIUpload=%d",
               config.updateUrl.c_str(), config.autoReboot, config.enableWebUIUpload);
    }

    // Set providers. If not set, network-based features are disabled and will error gracefully.
    void setManifestFetcher(ManifestFetcher fetcher) { manifestFetcher = std::move(fetcher); }
    void setDownloader(Downloader dl) { downloader = std::move(dl); }

private:
    struct ManifestInfo {
        String version;
        String url;
        String sha256;
        String signature;
        bool valid = false;
    };

    struct UploadSession {
        bool active = false;
        bool success = false;
        String error;
        size_t received = 0;
        size_t expected = 0;
        String expectedSha256;  //!< Empty when the caller supplied none (SEC-7)
    };

    OTAConfig config;
    State state = State::Idle;
    unsigned long stateChangeMillis = 0;
    unsigned long lastProgressPublishMillis = 0;
    unsigned long checkScheduledMillis = 0;  //!< When the next check was scheduled
    unsigned long checkDelayMillis = 0;      //!< Its delay from then (wrap-safe, unlike a due time)
    float progress = 0.0f;
    size_t downloadedBytes = 0;
    size_t totalBytes = 0;
    String lastVersionSeen;
    String lastResult;
    String lastError;
    UploadSession uploadSession;
    // Hashed as chunks are written, exactly as installFromUrl hashes what it
    // downloads. Held as a member rather than allocated per session: it is about
    // 110 bytes, needs no heap, and so has no failure path mid-upload.
    HAL::SHA256 uploadSha;
    float lastLoggedProgress = -1.0f;
    size_t lastLoggedBytes = 0;

    bool pendingCheck = false;
    bool pendingForce = false;
    bool pendingUrlUpdate = false;
    bool pendingUrlForce = false;
    String pendingUrl;
    String pendingUrlSha256;
    // A firmware was installed with automatic reboot off, or from the update
    // address with its record not kept (#472), and waits a person's restart:
    // a check from the update address (no manifest) installs nothing more
    // until then (#436). Not kept across a restart.
    bool installAwaitingReboot = false;
    // #472: the fingerprint of the firmware installed from the update address
    // whose record was not kept, while it waits a person's restart. A check
    // then compares instead of skipping: the same firmware is not written
    // again, another one is installed. Empty otherwise.
    String awaitingUnkeptFingerprint;
    // #483: the status that asked for the restart while installAwaitingReboot
    // holds (null: "Update applied. Reboot to finish."), given back after a
    // failed check. Points at a string of static storage.
    const char* awaitingRebootStatus = nullptr;
    // #454: the firmware this boot runs, as the last install recorded it in
    // non-volatile storage: the address it came from (empty for an upload)
    // and a fingerprint of its bytes. Read once per boot, at the first need;
    // an install during this boot writes the storage only, so the record
    // describes the running firmware, never one still waiting its restart.
    bool runningRecordLoaded = false;
    String runningFromUrl;
    String runningFingerprint;

    // Pluggable providers (unset by default)
    ManifestFetcher manifestFetcher = nullptr;
    Downloader downloader = nullptr;

    // Helpers
    void loadRunningRecord();
    bool recordInstall(const String& url, const String& fingerprint);
    void keepAskingForRestart();
    bool fingerprintFromUrl(const String& url, String& outFingerprint);
    void scheduleNextCheck(uint32_t delayMs = 0);
    void transition(State nextState, const String& reason = "");
    bool shouldCheckNow() const;
    bool performCheck(bool force);
    ManifestInfo fetchManifest();
    bool installFromUrl(const String& url, const String& expectedSha256, bool allowDowngrade);
    // TODO: installFromStream requires Stream type which is Arduino-specific
    // bool installFromStream(Stream& stream, size_t size, const String& expectedSha256);
    // awaitingRebootResult: the status when the restart is left to a person
    // (null: "Update applied. Reboot to finish.").
    bool finalizeUpdateOperation(const String& source, bool autoRebootPending,
                                 const char* awaitingRebootResult = nullptr);
    bool verifySha256(const uint8_t* digest, const String& expectedHex);
    bool isNewerVersion(const String& candidate) const;
    void publishStatusEvent(const char* topic, std::function<void(JsonDocument&)> fn, bool sticky);
};

} // namespace Components
} // namespace DomoticsCore

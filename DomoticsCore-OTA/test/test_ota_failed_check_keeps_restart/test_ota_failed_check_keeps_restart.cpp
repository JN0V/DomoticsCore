/**
 * @file test_ota_failed_check_keeps_restart.cpp
 * @brief Native tests: a firmware installed from the update address waits
 *        for a restart by hand because the device cannot keep its install
 *        record. A check that cannot reach the update server must not
 *        hide that the restart is still to do, the check after it must not
 *        install the same firmware again, and the log must not announce an
 *        install that does not come.
 *
 * As in test_ota_url_record_not_kept: the stub clock, a restart the code
 * asks for followed by a new boot with the same settings, writes counted by
 * HAL::OTAUpdate::s_stubBeginCalls, and HAL::InstallRecord::s_stubCannotKeep
 * for the install record that refuses to be written.
 */

#include <unity.h>
#include <memory>
#include <string>
#include <vector>
#include <algorithm>
#include <cctype>
#include <DomoticsCore/OTA.h>
#include <DomoticsCore/Update_HAL.h>
#include <DomoticsCore/InstallRecord_HAL.h>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

namespace {

const unsigned long HOUR = 3600000UL;
const unsigned long MINUTE = 60000UL;

const uint8_t FIRMWARE_A[8] = {0xE9, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48};

String updateUrl;
// The update server: down answers nothing, up serves FIRMWARE_A.
bool serverDown = false;
unsigned int downloadsWhileDown = 0;

void configure(OTAComponent& ota) {
    OTAConfig config;
    config.updateUrl = updateUrl;
    config.checkIntervalMs = HOUR;
    config.autoReboot = true;
    config.requireDownloadHash = false;
    config.requireUploadHash = false;
    ota.setConfig(config);
    ota.begin();
    ota.setDownloader([](const String&, size_t& totalSize, OTAComponent::DownloadCallback onChunk) {
        if (serverDown) {
            ++downloadsWhileDown;
            return false;
        }
        totalSize = sizeof(FIRMWARE_A);
        return onChunk(FIRMWARE_A, sizeof(FIRMWARE_A));
    });
}

struct Device {
    std::unique_ptr<OTAComponent> ota;
    unsigned int restartsSeen = 0;

    void boot() {
        ota.reset();
        ota.reset(new OTAComponent());
        configure(*ota);
    }

    void runFor(unsigned long duration) {
        for (unsigned long elapsed = 0; elapsed < duration; elapsed += MINUTE) {
            HAL::Platform::advanceMillisForTest(MINUTE);
            ota->loop();
            if (HAL::Platform::restartCountForTest > restartsSeen) {
                restartsSeen = HAL::Platform::restartCountForTest;
                boot();
            }
        }
    }
};

std::string lower(const char* text) {
    std::string out(text ? text : "");
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

bool contains(const std::string& text, const char* part) {
    return text.find(part) != std::string::npos;
}

bool containsAny(const std::string& text, std::initializer_list<const char*> parts) {
    for (const char* part : parts) {
        if (contains(text, part)) return true;
    }
    return false;
}

// The status asks for the restart when it tells the owner to reboot or
// restart the device, whatever else it says about the failed check.
bool asksForRestart(const String& status) {
    const std::string s = lower(status.c_str());
    return contains(s, "reboot") || contains(s, "restart");
}

// A log line announces an install to come when:
//  - it speaks of a check (or a poll) together with installing, writing,
//    downloading, flashing, applying, or doing it again / once more,
//    unless it says the check does nothing of it (a negation) or speaks
//    of what a restart by itself would do (a conditional on a restart);
//  - or it speaks of the install record and of the install happening
//    again, once more or anew, whatever the wording of the check.
bool announcesInstallToCome(const std::string& line) {
    const bool aboutCheck = containsAny(line, {"check", "poll"});
    const bool doesIt = containsAny(line, {"install", "write", "writes", "download", "flash", "appl",
                                           "again", "once more", "anew"});
    const bool negated = containsAny(line, {"nothing", "not install", "no install", "never", "does not",
                                            "doesn't", "won't", "will not"});
    const bool restartConditional = contains(line, "would") && contains(line, "restart");
    if (aboutCheck && doesIt && !negated && !restartConditional) return true;
    if (contains(line, "record") && containsAny(line, {"again", "once more", "anew"})) return true;
    return false;
}

// A device that cannot keep its record installs FIRMWARE_A from the update
// address at the first hourly check, and is left waiting a restart by hand.
void installWaitingRestart(Device& device) {
    updateUrl = "http://example.invalid/failed-check.bin";
    HAL::InstallRecord::s_stubCannotKeep = true;
    device.boot();
    device.runFor(HOUR + MINUTE);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubEndCalls, "precondition: the firmware was not installed");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(0, HAL::Platform::restartCountForTest, "precondition: the device restarted by itself");
    TEST_ASSERT_TRUE_MESSAGE(asksForRestart(device.ota->getLastResult()), "precondition: the status does not ask for the restart");
}

}  // namespace

void setUp() {
    HAL::Platform::setMillisForTest(1000);
    HAL::Platform::resetRestartCountForTest();
    HAL::OTAUpdate::s_stubBeginCalls = 0;
    HAL::OTAUpdate::s_stubEndCalls = 0;
    HAL::OTAUpdate::s_stubBytesWritten = 0;
    HAL::InstallRecord::s_stubUrl = "";
    HAL::InstallRecord::s_stubFingerprint = "";
    HAL::InstallRecord::s_stubCannotKeep = false;
    HAL::InstallRecord::s_stubCapacity = 0;
    updateUrl = "";
    serverDown = false;
    downloadsWhileDown = 0;
}

void tearDown() {
    HAL::InstallRecord::s_stubCannotKeep = false;
    HAL::Platform::resetMillisForTest();
    HAL::Platform::resetRestartCountForTest();
}

// The server is down.
// Given an installed firmware that waits for a restart by hand (installed
//   from the update address, its record refused),
// When the hourly check cannot reach the update server,
// Then the status still asks for the restart.
// Clauses:
//   - Given, an install waiting a restart by hand: installWaitingRestart
//     asserts one commit, no restart by itself, the status asking for it.
//   - When, a check that reached for the server and failed: the downloader
//     counts its calls while down, asserted at least one.
//   - Then, the status asks for the restart: getLastResult() names a
//     reboot or a restart (today it reads "Download failed").
// Cheapest wrong change: none short of keeping the restart in the status.
void test_a_failed_check_keeps_asking_for_the_restart() {
    Device device;
    installWaitingRestart(device);

    serverDown = true;
    device.runFor(HOUR);

    const String status = device.ota->getLastResult();
    TEST_ASSERT_TRUE_MESSAGE(asksForRestart(status), status.c_str());
    TEST_ASSERT_TRUE_MESSAGE(downloadsWhileDown >= 1, "no check reached for the update server while it was down");
}

// The server is back.
// Given the same device after that failed check,
// When the next check finds the same firmware at the address,
// Then the status still asks for the restart, and nothing is installed
//   again.
// Clauses:
//   - Given, after the failed check: the server down for an hour, one
//     download at least asserted.
//   - When, the same firmware served: the server back with FIRMWARE_A, an
//     hour run.
//   - Then, the status asks for the restart: getLastResult() checked.
//   - Then, nothing installed again: begin calls still 1, commits still 1,
//     no restart by itself.
// Cheapest wrong change: clearing the waiting install on a failed check
// would install again and fail the counts.
void test_the_server_back_still_asks_for_the_restart_and_installs_nothing() {
    Device device;
    installWaitingRestart(device);

    serverDown = true;
    device.runFor(HOUR);
    TEST_ASSERT_TRUE_MESSAGE(downloadsWhileDown >= 1, "precondition: no check failed while the server was down");

    serverDown = false;
    device.runFor(HOUR);

    const String status = device.ota->getLastResult();
    TEST_ASSERT_TRUE_MESSAGE(asksForRestart(status), status.c_str());
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubBeginCalls, "the same firmware was written again");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubEndCalls, "the same firmware was committed again");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(0, HAL::Platform::restartCountForTest, "the device restarted by itself");
}

// The log tells the truth.
// Given a device that cannot keep its install record,
// When it installs a firmware from the update address,
// Then no log line says that the next check installs again.
// Clauses:
//   - Given, the record refused: s_stubCannotKeep set.
//   - When, an install: one commit asserted after the run.
//   - Then, no line announces an install to come: each captured line is
//     refused when it speaks of a check (or poll) with installing,
//     writing, downloading, flashing, applying or doing it again, unless
//     it negates it or speaks of what a restart by itself would do; and
//     refused when it speaks of the record with the install happening
//     again, once more or anew. Any line that says nothing of a coming
//     install, or says the check installs nothing, passes.
//   - The capture works: lines of the install were seen.
// Cheapest wrong change: rewording to "the next check writes this
// firmware once more" is refused (a check with a write, not negated).
void test_no_log_line_announces_an_install_again() {
    std::vector<std::string> lines;
    const LoggerCallbacks::CallbackId id = LoggerCallbacks::addCallback(
        [&lines](LogLevel, const char*, const char* message) { lines.push_back(lower(message)); });

    updateUrl = "http://example.invalid/log-truth.bin";
    HAL::InstallRecord::s_stubCannotKeep = true;
    Device device;
    device.boot();
    device.runFor(HOUR + MINUTE);

    LoggerCallbacks::removeCallback(id);

    for (const std::string& line : lines) {
        TEST_ASSERT_FALSE_MESSAGE(announcesInstallToCome(line), line.c_str());
    }
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubEndCalls, "precondition: the firmware was not installed");
    TEST_ASSERT_TRUE_MESSAGE(!lines.empty(), "no log line was captured");
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_a_failed_check_keeps_asking_for_the_restart);
    RUN_TEST(test_the_server_back_still_asks_for_the_restart_and_installs_nothing);
    RUN_TEST(test_no_log_line_announces_an_install_again);
    return UNITY_END();
}

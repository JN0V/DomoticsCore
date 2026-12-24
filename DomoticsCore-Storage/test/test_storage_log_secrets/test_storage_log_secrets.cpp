// Tests that a text stored or read is never written whole to the logs:
// the debug lines of a stored and a read text name the key and the size,
// never the value, whatever the key is called.

#include <unity.h>
#include <DomoticsCore/Core.h>
#include <DomoticsCore/Storage.h>
#include <string>
#include <vector>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

struct CapturedLine {
    LogLevel level;
    std::string tag;
    std::string message;
};

static std::vector<CapturedLine> captured;
static LoggerCallbacks::CallbackId captureId = 0;
static bool capturing = false;

static void startCapture() {
    captured.clear();
    captureId = LoggerCallbacks::addCallback(
        [](LogLevel level, const char* tag, const char* message) {
            captured.push_back({level, tag ? tag : "", message ? message : ""});
        });
    capturing = true;
}

static void stopCapture() {
    if (capturing) {
        LoggerCallbacks::removeCallback(captureId);
        capturing = false;
    }
}

// True when one debug line of the storage tag names the key and the size.
static bool storageDebugLineNames(const char* key, const char* size) {
    for (const auto& l : captured) {
        if (l.level == LOG_LEVEL_DEBUG && l.tag == LOG_STORAGE &&
            l.message.find(key) != std::string::npos &&
            l.message.find(size) != std::string::npos) {
            return true;
        }
    }
    return false;
}

// The first captured line, of any level or tag, holding the text; empty when none.
static std::string lineHolding(const char* text) {
    for (const auto& l : captured) {
        if (l.message.find(text) != std::string::npos) return l.message;
    }
    return "";
}

void setUp(void) {
    HAL::RAMOnlyStorage::forgetPersistedForTest();
    HAL::RAMOnlyStorage::persistAcrossInstancesForTest = true;
}

void tearDown(void) {
    stopCapture();
    HAL::RAMOnlyStorage::persistAcrossInstancesForTest = false;
    HAL::RAMOnlyStorage::forgetPersistedForTest();
}

static StorageComponent* boot(Core& core, const char* ns) {
    StorageConfig config;
    config.namespace_name = ns;
    auto p = std::make_unique<StorageComponent>(config);
    StorageComponent* s = p.get();
    core.addComponent(std::move(p));
    core.begin();
    return s;
}

// Scenario: Stored
// Given the debug log level (every debug line the storage writes is captured,
// as a log listener such as the remote console receives it),
// When the text `cafe-pass` is stored as `wifi_pass`,
// Then the logs name `wifi_pass` and 9 bytes, and never hold `cafe-pass`.
// The rule holds for every text, not for a list of names: the same text is
// also stored under `site_note`, a key that does not look like a password.
// Clauses:
// - the value is never in any line: no captured line holds `cafe-pass`,
//   neither from `wifi_pass` nor from `site_note` (checked first);
// - the store is still logged, naming the key and its size: one STORAGE
//   debug line holds both `wifi_pass` and `9 bytes`;
// - the rule is not a list of names: one STORAGE debug line holds both
//   `site_note` and `9 bytes`;
// - the stores happened: putString returns true for each.
// Cheapest wrong change: hide the value only for keys holding "pass";
// the `site_note` line then holds `cafe-pass` and the first assertion fails.
void test_stored_text_kept_out_of_logs(void) {
    Core core;
    StorageComponent* s = boot(core, "logsec_put");
    startCapture();
    bool ok = s->putString("wifi_pass", "cafe-pass");
    bool okNote = s->putString("site_note", "cafe-pass");
    stopCapture();
    TEST_ASSERT_EQUAL_STRING_MESSAGE("", lineHolding("cafe-pass").c_str(),
                                     "a log line holds the stored text");
    TEST_ASSERT_TRUE_MESSAGE(storageDebugLineNames("wifi_pass", "9 bytes"),
                             "no debug line names wifi_pass and 9 bytes");
    TEST_ASSERT_TRUE_MESSAGE(storageDebugLineNames("site_note", "9 bytes"),
                             "no debug line names site_note and 9 bytes");
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_TRUE(okNote);
    core.shutdown();
}

// Scenario: Read
// Given `cafe-pass` stored as `wifi_pass` (stored, then the device restarted,
// so the read goes to the backend),
// When it is read,
// Then the logs name `wifi_pass` and 9 bytes, and never hold `cafe-pass`.
// The rule holds for every text, not for a list of names: the same text is
// also stored and read under `site_note`.
// Clauses:
// - only the reads' lines are captured, so the stores' lines cannot answer;
// - the value is never in any line: no captured line holds `cafe-pass`;
// - the read is logged, naming the key and its size: one STORAGE debug line
//   holds both `wifi_pass` and `9 bytes`;
// - the rule is not a list of names: one STORAGE debug line holds both
//   `site_note` and `9 bytes`.
// Cheapest wrong change: hide the value only for keys holding "pass";
// the `site_note` read line then holds `cafe-pass` and the first assertion fails.
void test_read_text_kept_out_of_logs(void) {
    {
        Core core;
        StorageComponent* s = boot(core, "logsec_get");
        TEST_ASSERT_TRUE(s->putString("wifi_pass", "cafe-pass"));
        TEST_ASSERT_TRUE(s->putString("site_note", "cafe-pass"));
        core.shutdown();
    }
    Core core;
    StorageComponent* s = boot(core, "logsec_get");
    startCapture();
    String value = s->getString("wifi_pass", "");
    String note = s->getString("site_note", "");
    stopCapture();
    TEST_ASSERT_EQUAL_STRING_MESSAGE("", lineHolding("cafe-pass").c_str(),
                                     "a log line holds the read text");
    TEST_ASSERT_TRUE_MESSAGE(storageDebugLineNames("wifi_pass", "9 bytes"),
                             "no debug line names wifi_pass and 9 bytes");
    TEST_ASSERT_TRUE_MESSAGE(storageDebugLineNames("site_note", "9 bytes"),
                             "no debug line names site_note and 9 bytes");
    (void)value;
    (void)note;
    core.shutdown();
}

// Scenario: Nothing else changes
// Given the same text, `cafe-pass` stored as `wifi_pass`,
// When it is read back (in the same session, and after a restart),
// Then it is `cafe-pass`, as today.
// Clauses:
// - the value read from the cache is exactly `cafe-pass`;
// - the value read from the backend after a restart is exactly `cafe-pass`.
void test_read_back_value_unchanged(void) {
    {
        Core core;
        StorageComponent* s = boot(core, "logsec_val");
        TEST_ASSERT_TRUE(s->putString("wifi_pass", "cafe-pass"));
        TEST_ASSERT_EQUAL_STRING("cafe-pass", s->getString("wifi_pass", "").c_str());
        core.shutdown();
    }
    Core core;
    StorageComponent* s = boot(core, "logsec_val");
    TEST_ASSERT_EQUAL_STRING("cafe-pass", s->getString("wifi_pass", "").c_str());
    core.shutdown();
}

int main(int argc, char **argv) {
    UNITY_BEGIN();
    RUN_TEST(test_stored_text_kept_out_of_logs);
    RUN_TEST(test_read_text_kept_out_of_logs);
    RUN_TEST(test_read_back_value_unchanged);
    return UNITY_END();
}

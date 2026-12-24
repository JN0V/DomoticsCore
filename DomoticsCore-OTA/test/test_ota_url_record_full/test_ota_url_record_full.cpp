/**
 * @file test_ota_url_record_full.cpp
 * @brief Native tests (#472, scenario "a note that cannot be kept"): a store
 *        with no room left for the whole record, as a mounted and full
 *        LittleFS on an ESP8266.
 *
 * Such a store kept the start of the record (the address) and lost the
 * fingerprint, and the write said kept: the device restarted, found no
 * fingerprint, and installed the same firmware at the next check. The record
 * is now read back whole or counted as not kept (InstallRecord_Text.h), as on
 * a device that cannot keep it at all.
 *
 * HAL::InstallRecord::s_stubCapacity gives the store room for that many bytes
 * of the record's text; the rest as in test_ota_url_record_not_kept.
 */

#include <unity.h>
#include <memory>
#include <DomoticsCore/OTA.h>
#include <DomoticsCore/Update_HAL.h>
#include <DomoticsCore/InstallRecord_HAL.h>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

namespace {

const unsigned long HOUR = 3600000UL;
const unsigned long MINUTE = 60000UL;

const uint8_t FIRMWARE_A[8] = {0xE9, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48};

// 56 characters, as on the owner's board.
const char* const URL_56 = "http://example.invalid/firmware/full-file-area-fw-01.bin";

void configure(OTAComponent& ota) {
    OTAConfig config;
    config.updateUrl = URL_56;
    config.checkIntervalMs = HOUR;
    config.autoReboot = true;
    config.requireDownloadHash = false;
    config.requireUploadHash = false;
    ota.setConfig(config);
    ota.begin();
    ota.setDownloader([](const String&, size_t& totalSize, OTAComponent::DownloadCallback onChunk) {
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
    // Room for the address and its newline, and a few bytes more.
    HAL::InstallRecord::s_stubCapacity = strlen(URL_56) + 1 + 4;
}

void tearDown() {
    HAL::InstallRecord::s_stubCapacity = 0;
    HAL::Platform::resetMillisForTest();
    HAL::Platform::resetRestartCountForTest();
}

// The record does not fit: the write says so, and no record cut short is
// read back as one.
void test_a_record_that_does_not_fit_is_not_kept() {
    TEST_ASSERT_FALSE(HAL::InstallRecord::write(URL_56, "8:0123456789ABCDEF0123456789ABCDEF"));
    String url, fingerprint;
    if (HAL::InstallRecord::read(url, fingerprint)) {
        TEST_ASSERT_TRUE_MESSAGE(fingerprint.isEmpty() && url.isEmpty(), "a record cut short was read as one");
    }
}

// Given a full store, when the same firmware is served for 24 hours, then it
// is written once, the device does not restart by itself, and says why.
void test_a_full_store_installs_once_and_says_why() {
    Device device;
    device.boot();

    device.runFor(25 * HOUR);

    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubBeginCalls, "the same firmware was installed again");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(0, HAL::Platform::restartCountForTest, "the device restarted by itself");
    const String result = device.ota->getLastResult();
    TEST_ASSERT_TRUE_MESSAGE(result.indexOf("Reboot to finish") >= 0, result.c_str());
    TEST_ASSERT_TRUE_MESSAGE(result.indexOf("cannot keep the record") >= 0, result.c_str());
}

// A store with room keeps the record whole, as before.
void test_a_store_with_room_keeps_the_record() {
    HAL::InstallRecord::s_stubCapacity = 200;
    TEST_ASSERT_TRUE(HAL::InstallRecord::write(URL_56, "8:0123456789ABCDEF"));
    String url, fingerprint;
    TEST_ASSERT_TRUE(HAL::InstallRecord::read(url, fingerprint));
    TEST_ASSERT_EQUAL_STRING(URL_56, url.c_str());
    TEST_ASSERT_EQUAL_STRING("8:0123456789ABCDEF", fingerprint.c_str());
}

// The text the ESP8266 file holds: only a whole record is read.
void test_only_a_whole_record_text_is_read() {
    String url, fingerprint;
    TEST_ASSERT_TRUE(HAL::InstallRecord::parseRecordText(HAL::InstallRecord::recordText(URL_56, "8:AB"), url, fingerprint));
    TEST_ASSERT_EQUAL_STRING(URL_56, url.c_str());
    TEST_ASSERT_EQUAL_STRING("8:AB", fingerprint.c_str());
    TEST_ASSERT_TRUE(HAL::InstallRecord::parseRecordText("\n\n", url, fingerprint));  // an upload's
    TEST_ASSERT_EQUAL_STRING("", url.c_str());
    TEST_ASSERT_FALSE(HAL::InstallRecord::parseRecordText(String(URL_56) + "\n", url, fingerprint));
    TEST_ASSERT_FALSE(HAL::InstallRecord::parseRecordText(String(URL_56) + "\n8:A", url, fingerprint));
    TEST_ASSERT_FALSE(HAL::InstallRecord::parseRecordText("", url, fingerprint));
    TEST_ASSERT_FALSE(HAL::InstallRecord::recordTextKept(String(URL_56) + "\n", URL_56, "8:AB"));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_a_record_that_does_not_fit_is_not_kept);
    RUN_TEST(test_a_full_store_installs_once_and_says_why);
    RUN_TEST(test_a_store_with_room_keeps_the_record);
    RUN_TEST(test_only_a_whole_record_text_is_read);
    return UNITY_END();
}

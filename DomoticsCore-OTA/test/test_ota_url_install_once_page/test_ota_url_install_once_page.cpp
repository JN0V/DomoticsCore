/**
 * @file test_ota_url_install_once_page.cpp
 * @brief Native tests (#436, review of PR 442): the check a person asks from
 *        the page, the "Check for Updates" action and POST /api/ota/check,
 *        asks it with force. Once a firmware installed from the update
 *        address (no manifest), automatic reboot off, waits a person's
 *        restart, that check downloads and writes nothing either, and the
 *        page still asks for the restart. A manifest that gives a version
 *        keeps the forced check as it was.
 *
 * The routes are driven through the mocked async server, as test_ota_http
 * does. Downloads are counted by a fake downloader, writes by
 * HAL::OTAUpdate::s_stubBeginCalls (each write opens an update first).
 */

#include <unity.h>

#include <DomoticsCore/OTA.h>
#include <DomoticsCore/OTAWebUI.h>
#include <DomoticsCore/Update_HAL.h>
#include <DomoticsCore/WebUI.h>

#include <map>
#include <memory>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

namespace {

const char* const APPLIED = "Update applied. Reboot to finish.";
const char* const UPDATE_URL = "http://example.invalid/fw.bin";
const unsigned long HOUR = 3600000UL;
const unsigned long MINUTE = 60000UL;

unsigned int downloadCalls = 0;
bool serverDown = false;  // the server does not answer: no byte, no update opened

struct Harness {
    WebUIConfig webConfig;
    std::unique_ptr<WebUIComponent> webui;
    std::unique_ptr<OTAComponent> ota;
    std::unique_ptr<WebUI::OTAWebUI> provider;

    // An update address (or a manifest), the hourly check, automatic reboot
    // off, and a fake downloader streaming 8 bytes of firmware.
    void build(bool withManifest = false) {
        webui.reset(new WebUIComponent(webConfig));
        webui->begin();
        OTAConfig config;
        if (withManifest) {
            config.manifestUrl = "http://example.invalid/manifest.json";
            config.firmwareVersion = "1.0.0";  // #524: a manifest is compared with it
        } else {
            config.updateUrl = UPDATE_URL;
        }
        config.checkIntervalMs = HOUR;
        config.autoReboot = false;
        config.requireDownloadHash = false;
        config.requireUploadHash = false;
        ota.reset(new OTAComponent(config));
        ota->begin();
        ota->setDownloader([](const String&, size_t& totalSize, OTAComponent::DownloadCallback onChunk) {
            ++downloadCalls;
            if (serverDown) return false;
            const uint8_t firmware[8] = {0xE9, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08};
            totalSize = sizeof(firmware);
            return onChunk(firmware, sizeof(firmware));
        });
        ota->setManifestFetcher([](const String&, String& out) {
            out = "{\"version\":\"99.0.0\",\"url\":\"http://example.invalid/fw.bin\"}";
            return true;
        });
        provider.reset(new WebUI::OTAWebUI(ota.get()));
        provider->init(webui.get());
    }

    String csrfToken() {
        AsyncWebServerRequest request;
        AsyncWebServer::findRouteAnywhere("/api/ui/token")->handler(&request);
        const String body = request.sentBody;
        const int start = body.indexOf("\":\"");
        const int end = body.lastIndexOf('"');
        if (start < 0 || end <= start + 3) return String("");
        return body.substring(start + 3, end);
    }

    // POST /api/ota/check, as the page's script sends it.
    void checkByRoute() {
        AsyncWebServerRequest request;
        request.addHeader("X-DC-Token", csrfToken());
        RecordedRoute* route = AsyncWebServer::findRouteAnywhere("/api/ota/check");
        TEST_ASSERT_NOT_NULL(route);
        route->handler(&request);
        TEST_ASSERT_TRUE_MESSAGE(request.sentBody.indexOf("\"success\":true") >= 0, request.sentBody.c_str());
    }

    // The OTA card's "Download & Install" button, on the update address.
    void installByButton() {
        std::map<String, String> params;
        params["field"] = String("start_update");
        params["value"] = String("clicked");
        const String answer = provider->handleWebUIRequest(String("ota_unified"), String("/"),
                                                           String("POST"), params);
        TEST_ASSERT_TRUE_MESSAGE(answer.indexOf("\"success\":true") >= 0, answer.c_str());
    }

    // The OTA card's "Check for Updates" button.
    void checkByButton() {
        std::map<String, String> params;
        params["field"] = String("check_now");
        params["value"] = String("clicked");
        const String answer = provider->handleWebUIRequest(String("ota_unified"), String("/"),
                                                           String("POST"), params);
        TEST_ASSERT_TRUE_MESSAGE(answer.indexOf("\"success\":true") >= 0, answer.c_str());
    }

    void loopFor(unsigned long duration) {
        for (unsigned long elapsed = 0; elapsed < duration; elapsed += MINUTE) {
            HAL::Platform::advanceMillisForTest(MINUTE);
            ota->loop();
        }
    }

    void installByFirstPeriodicCheck() {
        loopFor(HOUR);
        TEST_ASSERT_EQUAL_UINT_MESSAGE(1, downloadCalls, "precondition: the first check did not download");
        TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubBeginCalls, "precondition: the first check did not write");
        TEST_ASSERT_EQUAL_STRING_MESSAGE(APPLIED, ota->getLastResult().c_str(), "precondition: not installed");
    }
};

Harness* harness = nullptr;

}  // namespace

void setUp() {
    HAL::Platform::setMillisForTest(1000);
    HAL::OTAUpdate::s_stubBeginCalls = 0;
    downloadCalls = 0;
    serverDown = false;
    harness = new Harness();
}

void tearDown() {
    delete harness;
    harness = nullptr;
    HAL::Platform::resetMillisForTest();
}

// "Check now" from the page's button, twice in a row (step 2 of #436).
void test_page_button_check_installs_nothing_more() {
    harness->build();
    harness->installByFirstPeriodicCheck();

    for (int i = 0; i < 2; ++i) {
        HAL::Platform::advanceMillisForTest(MINUTE);
        harness->checkByButton();
        harness->ota->loop();
    }

    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, downloadCalls, "the page's check downloaded the firmware again");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubBeginCalls, "the page's check wrote the firmware again");
    TEST_ASSERT_EQUAL_STRING(APPLIED, harness->ota->getLastResult().c_str());
}

// "Check now" through POST /api/ota/check, twice in a row.
void test_check_route_installs_nothing_more() {
    harness->build();
    harness->installByFirstPeriodicCheck();

    for (int i = 0; i < 2; ++i) {
        HAL::Platform::advanceMillisForTest(MINUTE);
        harness->checkByRoute();
        harness->ota->loop();
    }

    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, downloadCalls, "the route's check downloaded the firmware again");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubBeginCalls, "the route's check wrote the firmware again");
    TEST_ASSERT_EQUAL_STRING(APPLIED, harness->ota->getLastResult().c_str());
}

// Before any install, the page's check still downloads and writes.
void test_page_button_check_installs_before_any_install() {
    harness->build();

    HAL::Platform::advanceMillisForTest(MINUTE);
    harness->checkByButton();
    harness->ota->loop();

    TEST_ASSERT_EQUAL_UINT(1, downloadCalls);
    TEST_ASSERT_EQUAL_UINT(1, HAL::OTAUpdate::s_stubBeginCalls);
    TEST_ASSERT_EQUAL_STRING(APPLIED, harness->ota->getLastResult().c_str());
}

// A manifest that gives a version: the page's forced check installs, as today.
void test_manifest_forced_check_still_installs() {
    harness->build(true);
    harness->installByFirstPeriodicCheck();

    HAL::Platform::advanceMillisForTest(MINUTE);
    harness->checkByButton();
    harness->ota->loop();

    TEST_ASSERT_EQUAL_UINT_MESSAGE(2, downloadCalls, "a forced check with a manifest no longer downloads");
    TEST_ASSERT_EQUAL_UINT(2, HAL::OTAUpdate::s_stubBeginCalls);
    TEST_ASSERT_EQUAL_STRING(APPLIED, harness->ota->getLastResult().c_str());
}

// Review of PR 442: a person's "Download & Install" that fails while an
// install waits its restart replaces the restart message; the checks then
// run as on main, until the next install waits its restart.
void test_failed_hand_install_lets_later_checks_install() {
    harness->build();
    harness->installByFirstPeriodicCheck();

    serverDown = true;
    HAL::Platform::advanceMillisForTest(MINUTE);
    harness->installByButton();
    harness->ota->loop();
    TEST_ASSERT_EQUAL_UINT_MESSAGE(2, downloadCalls, "precondition: the hand install did not try");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, HAL::OTAUpdate::s_stubBeginCalls, "precondition: the failed try opened an update");
    TEST_ASSERT_EQUAL_STRING("Download failed", harness->ota->getLastResult().c_str());

    // The server is back: the page's check downloads and installs.
    serverDown = false;
    HAL::Platform::advanceMillisForTest(MINUTE);
    harness->checkByButton();
    harness->ota->loop();
    TEST_ASSERT_EQUAL_UINT_MESSAGE(3, downloadCalls, "the check after a failed hand install downloaded nothing");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(2, HAL::OTAUpdate::s_stubBeginCalls, "the check after a failed hand install wrote nothing");
    TEST_ASSERT_EQUAL_STRING(APPLIED, harness->ota->getLastResult().c_str());

    // Then quiet until the restart: 48 h of periodic checks and a hand check.
    harness->loopFor(48 * HOUR);
    harness->checkByButton();
    harness->ota->loop();
    TEST_ASSERT_EQUAL_UINT(3, downloadCalls);
    TEST_ASSERT_EQUAL_UINT(2, HAL::OTAUpdate::s_stubBeginCalls);
    TEST_ASSERT_EQUAL_STRING(APPLIED, harness->ota->getLastResult().c_str());
}

// Same failure, then the periodic check alone (no hand check) installs.
void test_failed_hand_install_lets_periodic_check_install() {
    harness->build();
    harness->installByFirstPeriodicCheck();

    serverDown = true;
    HAL::Platform::advanceMillisForTest(MINUTE);
    harness->installByButton();
    harness->ota->loop();
    TEST_ASSERT_EQUAL_STRING("Download failed", harness->ota->getLastResult().c_str());

    serverDown = false;
    harness->loopFor(48 * HOUR);
    TEST_ASSERT_EQUAL_UINT_MESSAGE(3, downloadCalls, "the periodic check after a failed hand install downloaded nothing, or more than once");
    TEST_ASSERT_EQUAL_UINT(2, HAL::OTAUpdate::s_stubBeginCalls);
    TEST_ASSERT_EQUAL_STRING(APPLIED, harness->ota->getLastResult().c_str());
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_page_button_check_installs_nothing_more);
    RUN_TEST(test_check_route_installs_nothing_more);
    RUN_TEST(test_page_button_check_installs_before_any_install);
    RUN_TEST(test_manifest_forced_check_still_installs);
    RUN_TEST(test_failed_hand_install_lets_later_checks_install);
    RUN_TEST(test_failed_hand_install_lets_periodic_check_install);
    return UNITY_END();
}

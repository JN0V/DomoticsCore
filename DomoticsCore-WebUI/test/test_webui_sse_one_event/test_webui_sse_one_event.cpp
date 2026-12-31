/**
 * @file test_webui_sse_one_event.cpp
 * @brief issue #141: SSE events one at a time, the limits the acceptance
 * tests in test_webui_ap_event leave open: the WEBUI_MAX_WS_CLIENTS slots,
 * their reuse once a page leaves, and a notice raised with no page.
 */

#include <unity.h>

#include <DomoticsCore/WebUI.h>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

namespace {

struct Handler {
    AsyncWebServer server{80};
    WebUI::WebSocketHandler handler{WebUIConfig()};
    AsyncEventSource* sse = nullptr;

    Handler() {
        handler.begin(&server);
        for (auto* h : server.handlers) {
            if (auto* s = dynamic_cast<AsyncEventSource*>(h)) sse = s;
        }
        TEST_ASSERT_NOT_NULL_MESSAGE(sse, "no event source: the handler did not enable SSE");
        HAL::Platform::setMillisForTest(1000000UL);
    }
    ~Handler() { HAL::Platform::resetMillisForTest(); }

    AsyncEventSourceClient* holdingPage() {
        AsyncEventSourceClient* page = sse->connectClient();
        page->autoAcknowledge = false;
        return page;
    }

    void advance(unsigned long ms) {
        HAL::Platform::setMillisForTest(HAL::Platform::getMillis() + ms);
    }
};

}  // namespace

void setUp() {}
void tearDown() {}

// A page past WEBUI_MAX_WS_CLIENTS is served as before, outside the rule:
// its held event does not hold the others.
void test_a_page_past_the_slots_holds_nobody() {
    Handler h;
    for (int i = 0; i < WEBUI_MAX_WS_CLIENTS; ++i) h.sse->connectClient();
    AsyncEventSourceClient* extra = h.holdingPage();
    h.handler.broadcast(String("{\"a\":1}"));
    TEST_ASSERT_EQUAL_UINT32(1, (uint32_t)extra->packetsWaiting());
    TEST_ASSERT_FALSE(h.handler.anyClientHolding());
    h.advance(5000);
    TEST_ASSERT_TRUE(h.handler.shouldSendUpdates());
}

// A slot freed by a page that left is taken by the next page, which is watched.
void test_a_freed_slot_watches_the_next_page() {
    Handler h;
    // One slot short of full; the page that leaves frees one, a filler takes
    // a slot (and may reuse the page's memory), and the holding page needs
    // the last: it has one only if the leaver's slot was freed.
    AsyncEventSourceClient* first = h.sse->connectClient();
    for (int i = 2; i < WEBUI_MAX_WS_CLIENTS; ++i) h.sse->connectClient();
    h.sse->disconnectClient(first);
    h.sse->connectClient();
    AsyncEventSourceClient* next = h.holdingPage();
    h.handler.broadcast(String("{\"a\":1}"));
    TEST_ASSERT_EQUAL_UINT32(1, (uint32_t)next->packetsWaiting());
    TEST_ASSERT_TRUE_MESSAGE(h.handler.anyClientHolding(), "the page in the freed slot is not watched");
    h.advance(5000);
    TEST_ASSERT_FALSE(h.handler.shouldSendUpdates());
    next->acknowledge();
    TEST_ASSERT_TRUE(h.handler.shouldSendUpdates());
}

// The update stays due while a page holds: once free, it leaves at once,
// not one more interval later.
void test_the_due_update_is_kept_through_the_wait() {
    Handler h;
    AsyncEventSourceClient* page = h.holdingPage();
    TEST_ASSERT_TRUE(h.handler.shouldSendUpdates());
    h.handler.broadcast(String("{\"a\":1}"));
    h.advance(5000);
    TEST_ASSERT_FALSE(h.handler.shouldSendUpdates());
    h.advance(4000);
    page->acknowledge();
    TEST_ASSERT_TRUE(h.handler.shouldSendUpdates());
    TEST_ASSERT_FALSE(h.handler.shouldSendUpdates());
}

// A notice raised with no page goes to nobody, as before, and does not wait
// for the next page.
void test_a_notice_with_no_page_is_dropped() {
    Handler h;
    h.handler.notifyWiFiNetworkChanged();
    h.handler.loop();
    h.sse->connectClient();
    h.handler.loop();
    TEST_ASSERT_EQUAL_UINT32(0, (uint32_t)h.sse->events.size());
}

// A page that is closed with all the others leaves no slot behind.
void test_closing_all_pages_frees_every_slot() {
    Handler h;
    for (int i = 0; i < WEBUI_MAX_WS_CLIENTS; ++i) h.holdingPage();
    h.handler.broadcast(String("{\"a\":1}"));
    TEST_ASSERT_TRUE(h.handler.anyClientHolding());
    h.handler.closeAllConnections();
    TEST_ASSERT_FALSE(h.handler.anyClientHolding());
    AsyncEventSourceClient* page = h.holdingPage();
    h.handler.broadcast(String("{\"b\":1}"));
    TEST_ASSERT_EQUAL_UINT32(1, (uint32_t)page->packetsWaiting());
    TEST_ASSERT_TRUE_MESSAGE(h.handler.anyClientHolding(), "a page after close() is not watched");
}

// issue #591: closing all pages goes round the source's close(), which in the
// library reads a page it has just freed; a page connects again after.
void test_closing_all_pages_reads_no_freed_page() {
    Handler h;
    h.sse->connectClient();
    h.handler.closeAllConnections();
    TEST_ASSERT_EQUAL_UINT32(0, (uint32_t)h.sse->count());
    TEST_ASSERT_FALSE_MESSAGE(h.sse->closeReadFreedClient,
                              "closed through the source's close(): the library reads a freed page");
    AsyncEventSourceClient* page = h.holdingPage();
    h.handler.broadcast(String("{\"a\":1}"));
    TEST_ASSERT_EQUAL_UINT32(1, (uint32_t)page->packetsWaiting());
    TEST_ASSERT_TRUE(h.handler.anyClientHolding());
}

// On an ESP8266 a page's close() frees it later: closing all returns at once,
// each page closed once, and their slots free when the stack frees them.
void test_closing_all_pages_closed_later_frees_their_slots() {
    Handler h;
    for (int i = 0; i < WEBUI_MAX_WS_CLIENTS; ++i) h.holdingPage()->deferClose = true;
    h.handler.broadcast(String("{\"a\":1}"));
    h.handler.closeAllConnections();
    for (auto& c : h.sse->clients) TEST_ASSERT_TRUE(c.closing);
    TEST_ASSERT_FALSE(h.sse->closeReadFreedClient);
    h.sse->finishClosing();
    TEST_ASSERT_EQUAL_UINT32(0, (uint32_t)h.sse->count());
    TEST_ASSERT_FALSE(h.handler.anyClientHolding());
    AsyncEventSourceClient* page = h.holdingPage();
    h.handler.broadcast(String("{\"b\":1}"));
    TEST_ASSERT_TRUE_MESSAGE(h.handler.anyClientHolding(), "a page after the close is not watched");
    (void)page;
}

// issue #591, review: each page is closed with the slots' lock still held
// from its check, so a page whose browser leaves meanwhile waits in
// forgetClient(), on the library's task, until the close is done: the page
// closed is never one the library has freed.
void test_closing_all_pages_closes_each_under_the_lock() {
    Handler h;
    size_t depthAtClose[2] = {0, 0};
    for (int i = 0; i < 2; ++i) {
        AsyncEventSourceClient* page = h.sse->connectClient();
        size_t* seen = &depthAtClose[i];
        page->onClose = [seen]() { *seen = HAL::Platform::s_stubLockDepth; };
    }
    h.handler.closeAllConnections();
    TEST_ASSERT_EQUAL_UINT32(0, (uint32_t)h.sse->count());
    for (size_t d : depthAtClose) {
        TEST_ASSERT_TRUE_MESSAGE(d > 0, "a page closed with the lock let go since its check");
    }
    TEST_ASSERT_EQUAL_UINT32(0, (uint32_t)HAL::Platform::s_stubLockDepth);
}

// issue #591, review: a page past WEBUI_MAX_WS_CLIENTS holds no slot, and is
// closed all the same, as the source's close() closed every page.
void test_closing_all_pages_closes_the_pages_past_the_slots() {
    Handler h;
    for (int i = 0; i < WEBUI_MAX_WS_CLIENTS + 2; ++i) h.sse->connectClient();
    h.handler.closeAllConnections();
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, (uint32_t)h.sse->count(), "a page past the slots is left open");
    TEST_ASSERT_FALSE(h.sse->closeReadFreedClient);
    AsyncEventSourceClient* page = h.holdingPage();
    h.handler.broadcast(String("{\"a\":1}"));
    TEST_ASSERT_EQUAL_UINT32(1, (uint32_t)page->packetsWaiting());
    TEST_ASSERT_TRUE_MESSAGE(h.handler.anyClientHolding(), "a page after the close is not watched");
}

// The same with closes the stack finishes later: each page closed once.
void test_closing_all_pages_closed_later_closes_the_pages_past_the_slots() {
    Handler h;
    for (int i = 0; i < WEBUI_MAX_WS_CLIENTS + 2; ++i) h.sse->connectClient()->deferClose = true;
    h.handler.closeAllConnections();
    for (auto& c : h.sse->clients) TEST_ASSERT_TRUE_MESSAGE(c.closing, "a page past the slots is not closed");
    h.sse->finishClosing();
    TEST_ASSERT_EQUAL_UINT32(0, (uint32_t)h.sse->count());
    h.handler.closeAllConnections();  // nothing left to close: reads no page
    TEST_ASSERT_FALSE(h.sse->closeReadFreedClient);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_a_page_past_the_slots_holds_nobody);
    RUN_TEST(test_a_freed_slot_watches_the_next_page);
    RUN_TEST(test_the_due_update_is_kept_through_the_wait);
    RUN_TEST(test_a_notice_with_no_page_is_dropped);
    RUN_TEST(test_closing_all_pages_frees_every_slot);
    RUN_TEST(test_closing_all_pages_reads_no_freed_page);
    RUN_TEST(test_closing_all_pages_closed_later_frees_their_slots);
    RUN_TEST(test_closing_all_pages_closes_each_under_the_lock);
    RUN_TEST(test_closing_all_pages_closes_the_pages_past_the_slots);
    RUN_TEST(test_closing_all_pages_closed_later_closes_the_pages_past_the_slots);
    return UNITY_END();
}

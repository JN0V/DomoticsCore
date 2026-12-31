#pragma once

#include <DomoticsCore/Platform_HAL.h>
#include "DomoticsCore/WebUI/AsyncWebServerMinimum.h"  // <ESPAsyncWebServer.h>, 3.11.2 or later
#include <AsyncEventSource.h>
#include <functional>
#include <vector>
#include "DomoticsCore/Logger.h"
#include "WebUIConfig.h"
#include "DomoticsCore/WebUI_HAL.h"  // WEBUI_MAX_WS_CLIENTS

namespace DomoticsCore {
namespace Components {
namespace WebUI {

/**
 * @class WebSocketHandler
 * @brief Manages real-time server→client communication via SSE or polling.
 *
 * Dual-mode, decided at runtime based on available heap (no #ifdef):
 * - High heap (≥20KB, typical ESP32): SSE via AsyncEventSource for instant push.
 * - Low heap (<20KB, typical ESP8266): Client polls GET /api/ui/updates every 2s.
 *
 * Client→server actions always use HTTP POST /api/ui/action (both modes),
 * carrying the per-boot CSRF token (SEC-10).
 *
 * SSE events go one at a time (#141): an event is handed to the source only
 * once every page has acknowledged the one before (packetsWaiting() 0 for
 * each). Two events in a page's queue can reach an ESP32's browser cut and
 * mixed, the library writing the head of the second before the rest of the
 * first when lwIP frees its buffer mid-pass. Meanwhile shouldSendUpdates()
 * answers no and leaves the update due, and the notices wait as flags: every
 * event leaves from loop()'s task. The slowest page paces all of them; a page
 * past WEBUI_MAX_WS_CLIENTS is not watched, and served as before.
 */
class WebSocketHandler {
public:
    using UIActionCallback = std::function<void(const String&, const String&, const String&)>;

    static constexpr uint32_t SSE_HEAP_THRESHOLD = 20000;

private:
    WebUIConfig config;
    
    // SSE source — only created when heap is sufficient. The server owns it once
    // added, and outlives this handler (WebUIComponent declares it first).
    AsyncEventSource* sseSource = nullptr;
    AsyncWebServer* server_ = nullptr;
    bool sseEnabled = false;
    unsigned long lastSseBroadcast = 0;

    // The connected SSE pages, kept from the source's connect and disconnect
    // callbacks (the library's task) and read from loop()'s, under sseLock_.
    AsyncEventSourceClient* sseClients_[WEBUI_MAX_WS_CLIENTS] = {};
    // Every open SSE page, watched or not, for closeAllConnections() alone:
    // a page past WEBUI_MAX_WS_CLIENTS is closed too, as the source's close()
    // did. Kept with the slots, under sseLock_.
    std::vector<AsyncEventSourceClient*> openPages_;
    HAL::Platform::RecursiveLock sseLock_;

    // Notices raised by any task, sent by loop() once every page is free.
    volatile bool wifiNoticeDue_ = false;
    volatile bool schemaNoticeDue_ = false;

    // Callbacks to WebUIComponent
    UIActionCallback onUIAction;
    std::function<void()> onForceUpdate;
    std::function<bool(AsyncWebServerRequest*)> authGate;   // SEC-13: WebUIComponent::authorize, live
    
    // Polling fallback state
    volatile int pollingClients = 0;
    unsigned long lastPollTime = 0;

public:
    WebSocketHandler(const WebUIConfig& cfg) : config(cfg) {}
    
    ~WebSocketHandler() {
        if (sseSource) {
            sseSource->onConnect(nullptr);
            sseSource->onDisconnect(nullptr);
            sseSource->close();
            server_->removeHandler(sseSource);  // the server deletes it
            sseSource = nullptr;
        }
    }

    void setUIActionCallback(UIActionCallback cb) { onUIAction = cb; }
    void setForceUpdateCallback(std::function<void()> cb) { onForceUpdate = cb; }
    void setAuthGate(std::function<bool(AsyncWebServerRequest*)> gate) { authGate = gate; }

    void begin(AsyncWebServer* server) {
        if (!config.enableWebSocket || !server) return;

        uint32_t heap = HAL::Platform::getFreeHeap();
        if (heap >= SSE_HEAP_THRESHOLD) {
            sseSource = new AsyncEventSource("/api/ui/events");
            sseSource->onConnect([this](AsyncEventSourceClient* client) {
                DLOG_I(LOG_WEB, "SSE client connected (id=%u, clients=%u)",
                       (unsigned)client->lastId(), (unsigned)sseSource->count());
                watchClient(client);
                if (onForceUpdate) onForceUpdate();
            });
            sseSource->onDisconnect([this](AsyncEventSourceClient* client) { forgetClient(client); });
            // SEC-13: a refused request gets the same challenge as the API
            // routes, so the browser's one prompt covers the stream too.
            if (authGate) {
                auto gate = authGate;
                sseSource->addMiddleware([gate](AsyncWebServerRequest* request, ArMiddlewareNext next) {
                    if (!gate(request)) return request->requestAuthentication();
                    next();
                });
            }
            server->addHandler(sseSource);
            server_ = server;
            sseEnabled = true;
            DLOG_I(LOG_WEB, "SSE mode enabled on /api/ui/events (heap=%u)", (unsigned)heap);
        } else {
            DLOG_I(LOG_WEB, "Polling mode (heap=%u < %u)", (unsigned)heap, (unsigned)SSE_HEAP_THRESHOLD);
        }
    }

    void loop() {
        // Mark polling clients as gone if no poll received for 10s
        if (pollingClients > 0 &&
            HAL::Platform::getMillis() - lastPollTime > 10000) {
            pollingClients = 0;
        }
        sendDueNotice();
    }

    // Called from /api/ui/updates handler to track active polling clients
    void onPollRequest() {
        pollingClients = 1;
        lastPollTime = HAL::Platform::getMillis();
        if (onForceUpdate) onForceUpdate();
    }

    bool isSSEEnabled() const { return sseEnabled; }

    int getClientCount() const {
        int count = pollingClients;
        if (sseSource) count += (int)sseSource->count();
        return count;
    }

    int getSSEClientCount() const {
        return sseSource ? (int)sseSource->count() : 0;
    }

    // Raises the notice; loop() sends it once every page has acknowledged.
    void notifyWiFiNetworkChanged() {
        if (sseSource) wifiNoticeDue_ = true;
    }

    // Closes each open page, one at a time (#591), a page past
    // WEBUI_MAX_WS_CLIENTS too, as the source's close() did. Never through
    // that close(): in ESPAsyncWebServer 3.12.1 it walks its page list while
    // each page's close frees that page from it, and reads the freed one.
    //
    // sseLock_ is held from the check to each close: a page whose browser
    // leaves meanwhile waits in forgetClient() on the library's task, before
    // the library frees it, so the page closed here is never a freed one. The
    // lock is recursive: the close's own forgetClient(), on this task, takes it
    // again.
    void closeAllConnections() {
        pollingClients = 0;
        if (!sseSource) return;
        HAL::Platform::LockGuard guard(sseLock_);
        std::vector<AsyncEventSourceClient*> pages(openPages_);
        for (auto* page : pages) {
            if (stillOpen(page)) page->close();  // forgetClient() forgets it
        }
    }

    // Raises the notice; loop() sends it once every page has acknowledged.
    void broadcastSchemaChange(const String& componentName) {
        (void)componentName;
        if (sseSource && sseSource->count() > 0) schemaNoticeDue_ = true;
    }
    
    void broadcast(const String& message) {
        if (sseSource && sseSource->count() > 0) {
            sseSource->send(message.c_str(), "message", 0, 0);
        }
    }

    void broadcast(const char* buffer, size_t len) {
        if (sseSource && sseSource->count() > 0) {
            sseSource->send(buffer, "message", 0, 0);
        }
    }

    // Check if it's time to send periodic SSE updates
    bool shouldSendUpdates() {
        if (!sseSource || sseSource->count() == 0) return false;
        unsigned long now = HAL::Platform::getMillis();
        if (now - lastSseBroadcast < (unsigned long)config.wsUpdateInterval) return false;
        if (anyClientHolding()) return false;  // still due: sent once every page is free
        lastSseBroadcast = now;
        return true;
    }

    // True while a watched page still holds an event it has not acknowledged.
    bool anyClientHolding() {
        HAL::Platform::LockGuard guard(sseLock_);
        for (auto* c : sseClients_) {
            if (c && c->packetsWaiting() > 0) return true;
        }
        return false;
    }

    // Expose UIActionCallback for POST handler setup in WebUI.h
    void handleUIAction(const String& contextId, const String& field, const String& value) {
        if (onUIAction) {
            onUIAction(contextId, field, value);
        }
    }

private:
    void watchClient(AsyncEventSourceClient* client) {
        HAL::Platform::LockGuard guard(sseLock_);
        openPages_.push_back(client);
        for (auto*& slot : sseClients_) {
            if (!slot) { slot = client; return; }
        }
        // Past WEBUI_MAX_WS_CLIENTS: served, but not watched.
    }

    void forgetClient(AsyncEventSourceClient* client) {
        HAL::Platform::LockGuard guard(sseLock_);
        for (auto*& slot : sseClients_) {
            if (slot == client) slot = nullptr;
        }
        for (auto it = openPages_.begin(); it != openPages_.end(); ++it) {
            if (*it == client) { openPages_.erase(it); break; }
        }
    }

    // True while the page is still open: it has not left since it was read.
    bool stillOpen(AsyncEventSourceClient* client) {
        HAL::Platform::LockGuard guard(sseLock_);
        for (auto* page : openPages_) {
            if (page == client) return true;
        }
        return false;
    }

    // Sends one due notice, if every page is free: one event a pass.
    void sendDueNotice() {
        if (!wifiNoticeDue_ && !schemaNoticeDue_) return;
        if (!sseSource || sseSource->count() == 0) {  // nobody to tell, as before
            wifiNoticeDue_ = false;
            schemaNoticeDue_ = false;
            return;
        }
        if (anyClientHolding()) return;
        if (wifiNoticeDue_) {
            wifiNoticeDue_ = false;
            sseSource->send("{\"type\":\"wifi_network_changed\"}", "message", 0, 0);
        } else {
            schemaNoticeDue_ = false;
            sseSource->send("{\"type\":\"schema_changed\"}", "message", 0, 0);
        }
    }
};

} // namespace WebUI
} // namespace Components
} // namespace DomoticsCore

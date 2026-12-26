#pragma once

#include <DomoticsCore/Platform_HAL.h>
#include "DomoticsCore/WebUI/AsyncWebServerMinimum.h"  // <ESPAsyncWebServer.h>, 3.11.2 or later
#include "DomoticsCore/Filesystem_HAL.h"
#include "WebUIConfig.h"
#include "DomoticsCore/Generated/WebUIAssets.h"
#include "DomoticsCore/Logger.h"
#include "DomoticsCore/MemoryManager.h"
#include "WebResponse_HAL.h"

namespace DomoticsCore {
namespace Components {
namespace WebUI {

/**
 * @class WebServerManager
 * @brief Manages HTTP server and static file serving.
 */
class WebServerManager {
private:
    WebUIConfig config;
    AsyncWebServer* server = nullptr;
    bool wanted_ = false;   // start() wants the server open, stop() does not: poll() reads this
    bool running_ = false;
    
    // Helper for authentication
    std::function<bool(AsyncWebServerRequest*)> authHandler;

    // Path hash and method mask of every registered route, so a declared path
    // never shadows a real one: 8 bytes a route instead of its string.
    struct RouteKey { uint32_t path; uint32_t methods; };
    std::vector<RouteKey> routeKeys_;

    static uint32_t pathKey(const char* uri) {
        uint32_t h = 2166136261u;                          // FNV-1a
        for (const char* p = uri; *p; ++p) h = (h ^ static_cast<uint8_t>(*p)) * 16777619u;
        return h;
    }
    void recordRoute(const String& uri, uint32_t methods) {
        routeKeys_.push_back(RouteKey{pathKey(uri.c_str()), methods});
    }

    // On ESP32, lwIP does not exist before the first network interface, and
    // listening before then aborts the firmware.
    void open() {
        if (!server || running_ || !HAL::canOpenServer()) return;
        server->begin();
        running_ = true;
        DLOG_I(LOG_WEB, "Web server listening on port %d", config.port);
    }

public:
    WebServerManager(const WebUIConfig& cfg) : config(cfg) {}

    ~WebServerManager() {
        if (server) {
            delete server;
            server = nullptr;
        }
    }

    void begin() {
        server = new AsyncWebServer(config.port);
        routeKeys_.clear();
        setupStaticRoutes();
    }

    /** @brief Open the server now, or from poll() once a socket can be opened. */
    void start() {
        wanted_ = true;
        open();
        if (!running_) DLOG_I(LOG_WEB, "No network interface yet; web server deferred");
    }

    /** @brief Open a deferred server; called from the component's loop(). */
    void poll() {
        if (wanted_ && !running_) open();
    }

    void stop() {
        wanted_ = false;
        if (running_) server->end();
        running_ = false;
    }

    AsyncWebServer* getServer() {
        return server;
    }

    void setAuthHandler(std::function<bool(AsyncWebServerRequest*)> handler) {
        authHandler = handler;
    }
    
    // Expose route registration
    void registerRoute(const String& uri, WebRequestMethod method, ArRequestHandlerFunction handler) {
        if (!server) return;
        server->on(uri.c_str(), method, handler);
        recordRoute(uri, method);
    }

    void registerChunkedRoute(const String& uri, WebRequestMethod method, std::function<void(AsyncWebServerRequest*)> handler) {
        if (!server) return;
        server->on(uri.c_str(), method, handler);
        recordRoute(uri, method);
    }
    
    void registerUploadRoute(const String& uri, ArRequestHandlerFunction handler, ArUploadHandlerFunction uploadHandler) {
        if (!server) return;
        server->on(uri.c_str(), HTTP_POST, handler, uploadHandler);
        recordRoute(uri, HTTP_POST);
    }

    bool hasRoute(const String& uri, uint32_t method) const {
        const uint32_t key = pathKey(uri.c_str());
        for (const auto& r : routeKeys_) if (r.path == key && (r.methods & method)) return true;
        return false;
    }

    // Default static file serving
    void setupStaticRoutes() {
        if (!server) return;

        // Root handler: runtime heap check decides combined vs multi-file mode.
        // Combined mode (inline CSS+JS) avoids concurrent connections that
        // exhaust heap on memory-constrained devices (e.g. AP+STA ~3KB free).
        // Uses chunked response to stream the PROGMEM payload safely.
        server->on("/", HTTP_GET, [this](AsyncWebServerRequest* request) {
            // SEC-13: the handler reads enableAuth live; this copy of the config
            // does not, and a runtime flip left "/" on the old value.
            if (authHandler && !authHandler(request)) {
                return request->requestAuthentication();
            }

            if (HAL::getFreeHeap() < 1200) {
                request->send(503, "text/plain", "Low memory");
                return;
            }

            if (!config.useFileSystem && MemoryManager::instance().isLowMemory()) {
                DLOG_I("WEB", "GET / combined %u bytes (heap: %u)",
                       (unsigned)WEBUI_COMBINED_GZ_LEN, (unsigned)HAL::getFreeHeap());

                auto* response = request->beginChunkedResponse(
                    "text/html",
                    [offset = (size_t)0](uint8_t* buffer, size_t maxLen, size_t) mutable -> size_t {
                        if (offset >= WEBUI_COMBINED_GZ_LEN) return 0; // done
                        size_t remaining = WEBUI_COMBINED_GZ_LEN - offset;
                        size_t toSend = (remaining < maxLen) ? remaining : maxLen;
                        memcpy_P(buffer, WEBUI_COMBINED_GZ + offset, toSend);
                        offset += toSend;
                        return toSend;
                    });
                response->addHeader("Content-Encoding", "gzip");
                response->addHeader("Cache-Control", "public, max-age=3600");
                response->addHeader("Connection", "close");
                request->send(response);
                return;
            }

            if (config.useFileSystem) {
                serveFromFileSystem(request, "/webui/index.html", "text/html");
            } else {
                HAL::WebResponse::sendGzipResponse(request, "text/html", WEBUI_HTML_GZ, WEBUI_HTML_GZ_LEN);
            }
        });
        
        // Serve CSS (multi-file mode — skipped when combined mode is active)
        server->on("/style.css", HTTP_GET, [this](AsyncWebServerRequest* request) {
            if (config.useFileSystem) {
                serveFromFileSystem(request, "/webui/style.css", "text/css");
            } else {
                HAL::WebResponse::sendGzipResponse(request, "text/css", WEBUI_CSS_GZ, WEBUI_CSS_GZ_LEN);
            }
        });
        
        // Serve JavaScript (multi-file mode — skipped when combined mode is active)
        server->on("/app.js", HTTP_GET, [this](AsyncWebServerRequest* request) {
            if (config.useFileSystem) {
                serveFromFileSystem(request, "/webui/app.js", "application/javascript");
            } else {
                HAL::WebResponse::sendGzipResponse(request, "application/javascript", WEBUI_JS_GZ, WEBUI_JS_GZ_LEN);
            }
        });
    }

private:
    void serveFromFileSystem(AsyncWebServerRequest* request, const String& path, const String& contentType) {
        if (HAL::Filesystem::exists(path)) {
            request->send(HAL::Filesystem::getFS(), path, contentType);
        } else {
            request->send(404, "text/plain", "File not found");
        }
    }
};

} // namespace WebUI
} // namespace Components
} // namespace DomoticsCore

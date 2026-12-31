#pragma once

/**
 * @file AsyncEventSource.h
 * @brief Mock for the SSE half of ESPAsyncWebServer, under its real name.
 *
 * Records connected clients and every message sent, so a test can assert what a
 * handler pushed without a socket.
 *
 * Each client counts the events it has not yet had acknowledged, as the
 * library's packetsWaiting() does. A client acknowledges each event at once
 * unless a test sets autoAcknowledge to false; it then holds each event until
 * acknowledge() frees the oldest. disconnectClient(), a client's close() and
 * the source's close() run the disconnect callback, as the library does when a
 * page goes.
 *
 * The source's close() models the library's fault (#591): ESPAsyncWebServer
 * 3.12.1 walks its page list while each page's close frees that page from it,
 * and reads the freed page. Here each page is freed safely, and
 * closeReadFreedClient says the library would have read a freed one.
 */

#include "ESPAsyncWebServer.h"

#include <functional>
#include <list>

class AsyncEventSource;

class AsyncEventSourceClient {
public:
    explicit AsyncEventSourceClient(uint32_t lastId = 0, AsyncEventSource* source = nullptr)
        : lastId_(lastId), source_(source) {}
    uint32_t lastId() const { return lastId_; }

    /// Closes the page's connection. At once, as AsyncTCP on an ESP32 does:
    /// the disconnect callback runs and the source frees the page. With
    /// deferClose, as ESPAsyncTCP on an ESP8266 does: the page stays until
    /// the source's finishClosing().
    inline void close();

    /// False: close() frees the page at once.
    bool deferClose = false;
    /// True once close() was called and the page not yet freed.
    bool closing = false;
    /// Run first in close(), before the page is freed: a test sees there
    /// what the caller holds while it closes the page.
    std::function<void()> onClose;

    /// The events sent to this client that it has not yet acknowledged.
    size_t packetsWaiting() const { return waiting_; }

    /// Acknowledges the oldest event the client holds.
    void acknowledge() {
        if (waiting_ > 0) --waiting_;
    }

    /// The source hands the client an event.
    void receive() {
        if (!autoAcknowledge) ++waiting_;
    }

    /// False: the client holds each event until acknowledge().
    bool autoAcknowledge = true;

private:
    uint32_t lastId_;
    AsyncEventSource* source_;
    size_t waiting_ = 0;
};

/// A sent event, kept in order for assertions.
struct RecordedEvent {
    String message;
    String eventName;
    uint32_t id = 0;
    uint32_t reconnect = 0;
};

class AsyncEventSource : public AsyncWebHandler {
public:
    explicit AsyncEventSource(const String& uri) : uri_(uri) {}

    void onConnect(std::function<void(AsyncEventSourceClient*)> callback) {
        connectCallback = std::move(callback);
    }

    void onDisconnect(std::function<void(AsyncEventSourceClient*)> callback) {
        disconnectCallback = std::move(callback);
    }

    void addMiddleware(std::function<void(AsyncWebServerRequest*, ArMiddlewareNext)> middleware) {
        middlewares.push_back(std::move(middleware));
    }

    void send(const char* message, const char* eventName = nullptr, uint32_t id = 0,
              uint32_t reconnect = 0) {
        events.push_back(RecordedEvent{String(message), String(eventName ? eventName : ""), id,
                                       reconnect});
        for (auto& c : clients) c.receive();
    }

    size_t count() const { return clients.size(); }

    /// Closes every client, each through the disconnect callback. With a
    /// client open, the library would have read it once freed: marked.
    void close() {
        if (!clients.empty()) closeReadFreedClient = true;
        while (!clients.empty()) disconnectClient(&clients.front());
    }

    /// Frees the pages whose deferred close() is due, as ESPAsyncTCP's poll.
    void finishClosing() {
        for (auto it = clients.begin(); it != clients.end();) {
            auto next = std::next(it);
            if (it->closing) disconnectClient(&*it);
            it = next;
        }
    }

    /// True once close() ran with a client open: the library's use after free.
    bool closeReadFreedClient = false;

    const String& uri() const { return uri_; }

    /// Runs the connect callback, as an arriving client would, and returns the
    /// client the source keeps until it disconnects.
    AsyncEventSourceClient* connectClient(uint32_t lastId = 0) {
        clients.emplace_back(lastId, this);
        AsyncEventSourceClient* client = &clients.back();
        if (connectCallback) connectCallback(client);
        return client;
    }

    /// Runs the disconnect callback, then forgets the client, as the library does.
    void disconnectClient(AsyncEventSourceClient* client) {
        for (auto it = clients.begin(); it != clients.end(); ++it) {
            if (&*it != client) continue;
            if (disconnectCallback) disconnectCallback(client);
            clients.erase(it);
            return;
        }
    }

    std::vector<RecordedEvent> events;
    std::vector<std::function<void(AsyncWebServerRequest*, ArMiddlewareNext)>> middlewares;
    std::function<void(AsyncEventSourceClient*)> connectCallback;
    std::function<void(AsyncEventSourceClient*)> disconnectCallback;
    std::list<AsyncEventSourceClient> clients;

private:
    String uri_;
};

inline void AsyncEventSourceClient::close() {
    if (onClose) onClose();
    if (!source_ || closing) return;
    closing = true;
    if (!deferClose) source_->disconnectClient(this);
}

/**
 * @file test_webui_declared_api.cpp
 * @brief A path a context declares with withAPI() answers a GET with its data.
 *
 * Requests go through the mock server's dispatch(): an exact route for the uri
 * and method first, then the handlers. The library walks one list in insertion
 * order instead, which is why the handler also declines a path a route serves.
 *
 * Also the routes that act (issue #181): a switch pressed on the page and a
 * component turned off both ask for the login, and a live update reaches the
 * event stream whole.
 */

#include <unity.h>

#include <DomoticsCore/WebUI.h>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;
using namespace DomoticsCore::Components::WebUI;

namespace {

class DeclaringProvider : public CachingWebUIProvider {
public:
    // What a pressed switch handed the provider.
    int actions = 0;
    String lastContext;
    String lastField;
    String lastValue;

    String getWebUIName() const override { return "Declaring"; }
    String getWebUIVersion() const override { return "1.0.0"; }
    String handleWebUIRequest(const String& contextId, const String&, const String&,
                              const std::map<String, String>& params) override {
        ++actions;
        lastContext = contextId;
        auto field = params.find("field");
        auto value = params.find("value");
        lastField = field != params.end() ? field->second : String("");
        lastValue = value != params.end() ? value->second : String("");
        return "{\"success\":true}";
    }
    String getWebUIData(const String& contextId) override {
        if (contextId == "alpha") return "{\"a\":1}";
        if (contextId == "beta") return "{\"b\":2}";
        if (contextId == "gamma") return "{\"g\":3}";
        return "";
    }

protected:
    void buildContexts(std::vector<WebUIContext>& contexts) override {
        contexts.push_back(WebUIContext::dashboard("alpha", "Alpha").withAPI("/api/test/one"));
        contexts.push_back(WebUIContext::dashboard("beta", "Beta").withAPI("/api/test/shared"));
        contexts.push_back(WebUIContext::dashboard("gamma", "Gamma").withAPI("/api/test/shared"));
        contexts.push_back(WebUIContext::dashboard("quiet", "Quiet").withAPI("/api/test/empty"));
    }
};

struct Fixture {
    WebUIComponent webui;
    DeclaringProvider provider;

    explicit Fixture(bool auth = false) {
        if (auth) {
            WebUIConfig cfg = webui.getConfig();
            cfg.enableAuth = true;
            cfg.setUsername("admin");
            cfg.setPassword("secret");
            webui.setConfig(cfg);
        }
        webui.begin();
        webui.registerProvider(&provider);
    }

    bool get(AsyncWebServerRequest& request, const char* url, WebRequestMethod method = HTTP_GET) {
        request.setUrl(url);
        request.setMethod(method);
        return AsyncWebServer::last()->dispatch(request);
    }
};

// This boot's page token, read as the page does; with login on, the page sends it too.
String pageToken(bool withLogin) {
    AsyncWebServerRequest request;
    if (withLogin) request.setCredentials("admin", "secret");
    RecordedRoute* route = AsyncWebServer::last()->findRoute("/api/ui/token");
    TEST_ASSERT_NOT_NULL(route);
    route->handler(&request);
    TEST_ASSERT_EQUAL_INT(200, request.sentCode);
    JsonDocument doc;
    TEST_ASSERT_FALSE(deserializeJson(doc, request.sentBody));
    const String token = doc["token"] | "";
    TEST_ASSERT_EQUAL_INT(16, (int)token.length());
    return token;
}

// A switch pressed on the page: the right token, the alpha context's "power" set to "on".
void pressSwitch(Fixture& f, AsyncWebServerRequest& request, const String& token) {
    request.addHeader("X-DC-Token", token);
    request.addParam("contextId", "alpha");
    request.addParam("field", "power");
    request.addParam("value", "on");
    TEST_ASSERT_TRUE(f.get(request, "/api/ui/action", HTTP_POST));
}

class CountedComponent : public IComponent {
public:
    int shutdowns = 0;
    ComponentStatus begin() override { return ComponentStatus::Success; }
    void loop() override {}
    ComponentStatus shutdown() override { ++shutdowns; return ComponentStatus::Success; }
};

// The Declaring entry's "enabled" in GET /api/components, read with the login.
bool listedEnabled(Fixture& f) {
    AsyncWebServerRequest request;
    request.setCredentials("admin", "secret");
    TEST_ASSERT_TRUE(f.get(request, "/api/components"));
    TEST_ASSERT_EQUAL_INT(200, request.sentCode);
    JsonDocument doc;
    deserializeJson(doc, request.sentBody);
    for (JsonObject c : doc["components"].as<JsonArray>()) {
        if (strcmp(c["name"] | "", "Declaring") == 0) return c["enabled"] | false;
    }
    TEST_FAIL_MESSAGE("Declaring is not listed");
    return false;
}

// A provider whose live text holds quotes, an accent and a line break.
const char* const kAwkwardText = "He said \"hi\" \xC3\xA0 caf\xC3\xA9\nsecond line";

class TextProvider : public CachingWebUIProvider {
public:
    String getWebUIName() const override { return "Text"; }
    String getWebUIVersion() const override { return "1.0.0"; }
    String handleWebUIRequest(const String&, const String&, const String&,
                              const std::map<String, String>&) override {
        return "{\"success\":true}";
    }
    String getWebUIData(const String& contextId) override {
        if (contextId != "text_ctx") return "{}";
        JsonDocument doc;
        doc["text"] = kAwkwardText;
        String json;
        serializeJson(doc, json);
        return json;
    }

protected:
    void buildContexts(std::vector<WebUIContext>& contexts) override {
        contexts.push_back(WebUIContext::dashboard("text_ctx", "Text").withRealTime(1000));
    }
};

AsyncEventSource* eventStream() {
    AsyncEventSource* sse = nullptr;
    for (auto* h : AsyncWebServer::last()->handlers) {
        if (auto* s = dynamic_cast<AsyncEventSource*>(h)) sse = s;
    }
    return sse;
}

}  // namespace

void setUp() { HAL::setCanOpenServerForTest(true); }
void tearDown() { HAL::Platform::resetMillisForTest(); }

void test_a_declared_path_answers_with_its_context_data() {
    Fixture f;
    AsyncWebServerRequest request;
    TEST_ASSERT_TRUE(f.get(request, "/api/test/one"));
    TEST_ASSERT_EQUAL_INT(200, request.sentCode);
    TEST_ASSERT_EQUAL_STRING("{\"alpha\":{\"a\":1}}", request.sentBody.c_str());
}

void test_a_path_declared_twice_answers_with_both_contexts() {
    Fixture f;
    AsyncWebServerRequest request;
    TEST_ASSERT_TRUE(f.get(request, "/api/test/shared"));
    TEST_ASSERT_EQUAL_STRING("{\"beta\":{\"b\":2},\"gamma\":{\"g\":3}}", request.sentBody.c_str());
}

void test_a_context_without_data_answers_null() {
    Fixture f;
    AsyncWebServerRequest request;
    TEST_ASSERT_TRUE(f.get(request, "/api/test/empty"));
    TEST_ASSERT_EQUAL_STRING("{\"quiet\":null}", request.sentBody.c_str());
}

void test_a_post_on_a_declared_path_is_not_handled() {
    Fixture f;
    AsyncWebServerRequest request;
    TEST_ASSERT_FALSE(f.get(request, "/api/test/one", HTTP_POST));
    TEST_ASSERT_EQUAL_INT(0, request.sendCount);
}

void test_an_undeclared_path_is_not_handled() {
    Fixture f;
    AsyncWebServerRequest request;
    TEST_ASSERT_FALSE(f.get(request, "/api/test/none"));
}

// The handler declines a path a real route serves, whichever was added first.
void test_an_explicit_route_on_a_declared_path_wins() {
    Fixture f;
    f.webui.registerApiRoute("/api/test/one", HTTP_GET, [](AsyncWebServerRequest* r) {
        r->send(200, "application/json", "{\"explicit\":true}");
    });
    AsyncWebServer::last()->routes.clear();   // the handler alone must decline it
    AsyncWebServerRequest request;
    TEST_ASSERT_FALSE(f.get(request, "/api/test/one"));
}

void test_auth_applies_to_a_declared_path() {
    Fixture f(true);
    AsyncWebServerRequest refused;
    TEST_ASSERT_TRUE(f.get(refused, "/api/test/one"));
    TEST_ASSERT_TRUE(refused.authenticationRequested);
    TEST_ASSERT_EQUAL_INT(401, refused.sentCode);

    AsyncWebServerRequest allowed;
    allowed.setCredentials("admin", "secret");
    TEST_ASSERT_TRUE(f.get(allowed, "/api/test/one"));
    TEST_ASSERT_EQUAL_INT(200, allowed.sentCode);
}

void test_low_memory_answers_503() {
    Fixture f;
    HAL::Platform::setFreeHeapForTest(4095);
    AsyncWebServerRequest request;
    TEST_ASSERT_TRUE(f.get(request, "/api/test/one"));
    HAL::Platform::resetFreeHeapForTest();
    TEST_ASSERT_EQUAL_INT(503, request.sentCode);
}

// canHandle() and handleRequest() are two calls; the provider can go in between.
void test_a_provider_gone_since_can_handle_answers_404() {
    Fixture f;
    AsyncWebServerRequest request;
    request.setUrl("/api/test/one");
    AsyncWebHandler* declared = nullptr;
    for (auto* h : AsyncWebServer::last()->handlers) {
        if (h->canHandle(&request)) declared = h;
    }
    TEST_ASSERT_NOT_NULL(declared);
    f.webui.unregisterProvider(&f.provider);
    declared->handleRequest(&request);
    TEST_ASSERT_EQUAL_INT(404, request.sentCode);
}

// The context endpoint streams the body (chunked): the test drains it as the server would.
void test_the_context_endpoint_sends_no_presentation() {
    Fixture f;
    AsyncWebServerRequest request;
    request.addParam("id", "alpha");
    TEST_ASSERT_TRUE(f.get(request, "/api/ui/context"));
    TEST_ASSERT_EQUAL_INT(200, request.sentCode);
    const String body = request.drainChunked();
    TEST_ASSERT_TRUE_MESSAGE(body.indexOf("\"location\"") >= 0, body.c_str());
    TEST_ASSERT_TRUE_MESSAGE(body.indexOf("presentation") < 0, body.c_str());
}

// The streamed body is the serializer's output, whole, at any chunk size the server may ask.
void test_the_context_stream_equals_the_serializer_output_at_any_chunk_size() {
    Fixture f;
    WebUIContext expectedCtx;
    f.provider.forEachContext([&expectedCtx](const WebUIContext& c) {
        if (strcmp(c.getContextIdCStr(), "alpha") == 0) {
            expectedCtx = c;
            return false;
        }
        return true;
    });
    String expected;
    TEST_ASSERT_TRUE(StreamingContextSerializer::serializeTo(
        expectedCtx, [&expected](const uint8_t* d, size_t n) {
            for (size_t i = 0; i < n; ++i) expected += static_cast<char>(d[i]);
            return true;
        }));
    TEST_ASSERT_TRUE(expected.length() > 0);

    const size_t sizes[] = {7, 16, 61, 256};
    for (size_t size : sizes) {
        AsyncWebServerRequest request;
        request.addParam("id", "alpha");
        TEST_ASSERT_TRUE(f.get(request, "/api/ui/context"));
        TEST_ASSERT_EQUAL_INT(200, request.sentCode);
        const String body = request.drainChunked(size);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(expected.c_str(), body.c_str(), "chunked body differs");
    }
}

// Login on, the right page token, no login: refused, and the provider hears nothing.
void test_pressing_a_switch_without_login_is_refused() {
    Fixture f(true);
    const String token = pageToken(true);
    AsyncWebServerRequest request;
    pressSwitch(f, request, token);
    TEST_ASSERT_EQUAL_INT(401, request.sentCode);
    TEST_ASSERT_TRUE(request.authenticationRequested);
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, f.provider.actions, "the provider received the action");
}

// The same request with the right login: 200, and the provider gets the value once.
void test_pressing_a_switch_with_login_reaches_the_provider_once() {
    Fixture f(true);
    const String token = pageToken(true);
    AsyncWebServerRequest request;
    request.setCredentials("admin", "secret");
    pressSwitch(f, request, token);
    TEST_ASSERT_EQUAL_INT(200, request.sentCode);
    TEST_ASSERT_EQUAL_INT(1, f.provider.actions);
    TEST_ASSERT_EQUAL_STRING("alpha", f.provider.lastContext.c_str());
    TEST_ASSERT_EQUAL_STRING("power", f.provider.lastField.c_str());
    TEST_ASSERT_EQUAL_STRING("on", f.provider.lastValue.c_str());
}

// Login on, the right page token, no login: refused, and the component stays on past the loop.
void test_turning_a_component_off_without_login_is_refused() {
    Fixture f(true);
    CountedComponent component;
    f.webui.unregisterProvider(&f.provider);
    f.webui.registerProviderWithComponent(&f.provider, &component);
    const String token = pageToken(true);

    AsyncWebServerRequest request;
    request.addHeader("X-DC-Token", token);
    request.addParam("name", "Declaring", true);
    request.addParam("enabled", "false", true);
    TEST_ASSERT_TRUE(f.get(request, "/api/components/enable", HTTP_POST));
    TEST_ASSERT_EQUAL_INT(401, request.sentCode);
    TEST_ASSERT_TRUE(request.authenticationRequested);

    f.webui.loop();
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, component.shutdowns, "the component was shut down");
    TEST_ASSERT_TRUE_MESSAGE(listedEnabled(f), "the component is listed off");
}

// A browser on the event stream gets one event, valid JSON, the provider's text unchanged.
void test_a_live_update_arrives_whole() {
    HAL::Platform::setMillisForTest(100000);   // past the first broadcast interval
    WebUIComponent webui;
    webui.begin();
    TextProvider provider;
    webui.registerProvider(&provider);
    AsyncEventSource* sse = eventStream();
    TEST_ASSERT_NOT_NULL_MESSAGE(sse, "no event stream: the WebUI did not enable SSE");
    TEST_ASSERT_EQUAL_STRING("/api/ui/events", sse->uri().c_str());

    sse->connectClient();
    webui.loop();

    TEST_ASSERT_EQUAL_INT(1, (int)sse->events.size());
    const RecordedEvent& event = sse->events[0];
    TEST_ASSERT_EQUAL_STRING("message", event.eventName.c_str());
    JsonDocument doc;
    const DeserializationError err = deserializeJson(doc, event.message);
    TEST_ASSERT_FALSE_MESSAGE(err, event.message.c_str());
    TEST_ASSERT_TRUE_MESSAGE(doc["contexts"]["text_ctx"]["text"].is<const char*>(), event.message.c_str());
    TEST_ASSERT_EQUAL_STRING(kAwkwardText, doc["contexts"]["text_ctx"]["text"].as<const char*>());
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_a_declared_path_answers_with_its_context_data);
    RUN_TEST(test_a_path_declared_twice_answers_with_both_contexts);
    RUN_TEST(test_a_context_without_data_answers_null);
    RUN_TEST(test_a_post_on_a_declared_path_is_not_handled);
    RUN_TEST(test_an_undeclared_path_is_not_handled);
    RUN_TEST(test_an_explicit_route_on_a_declared_path_wins);
    RUN_TEST(test_auth_applies_to_a_declared_path);
    RUN_TEST(test_low_memory_answers_503);
    RUN_TEST(test_a_provider_gone_since_can_handle_answers_404);
    RUN_TEST(test_the_context_endpoint_sends_no_presentation);
    RUN_TEST(test_the_context_stream_equals_the_serializer_output_at_any_chunk_size);
    RUN_TEST(test_pressing_a_switch_without_login_is_refused);
    RUN_TEST(test_pressing_a_switch_with_login_reaches_the_provider_once);
    RUN_TEST(test_turning_a_component_off_without_login_is_refused);
    RUN_TEST(test_a_live_update_arrives_whole);
    return UNITY_END();
}

/**
 * @file test_mqtt_readme_quick_start.cpp
 * @brief The README's quick start, held here as code: this suite builds it
 *        on the native stubs, and stops building when the API moves.
 *
 * Scenario "the quick start builds":
 *   Given the quick start of the MQTT README,
 *   When it is compiled on the native stubs,
 *   Then it builds.
 *
 * Clauses, and what holds each:
 *   - "it builds": the quick start between the two marker lines below is
 *     compiled into this suite's program; a call the component lacks
 *     (onConnect, onMessage) breaks this suite's build.
 *   - "the quick start of the MQTT README": a compiled copy proves
 *     nothing about the README unless it is the README's own code. The
 *     test reads the first cpp block under "## Quick Start" in
 *     DomoticsCore-MQTT/README.md and requires it to be the code between
 *     the markers, comments and whitespace aside (so the README may word
 *     its comments and lay out its lines as it likes).
 * Cheapest wrong change: fix the code here, leave the README teaching
 * onConnect. The comparison fails on it.
 */

#include <unity.h>
#include <cctype>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

// --- quick start begin ---
#include <DomoticsCore/Core.h>
#include <DomoticsCore/MQTT.h>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

Core core;

void setup() {
    // Configure MQTT
    MQTTConfig mqttConfig;
    mqttConfig.broker = "mqtt.example.com";
    mqttConfig.port = 1883;
    mqttConfig.username = "user";
    mqttConfig.password = "pass";
    mqttConfig.clientId = "esp32-device-01";

    // Create component
    core.addComponent(std::make_unique<MQTTComponent>(mqttConfig));

    // React to MQTT events (register them before core.begin())
    core.on<bool>(MQTTEvents::EVENT_CONNECTED, [](const bool&) {
        auto* mqtt = core.getComponent<MQTTComponent>("MQTT");
        mqtt->publish("home/status", "online", 1, true);
        mqtt->subscribe("home/commands/#", 1);
    });

    core.on<MQTTMessageEvent>(MQTTEvents::EVENT_MESSAGE, [](const MQTTMessageEvent& ev) {
        if (String(ev.topic) == "home/commands/led" && String(ev.payload) == "on") {
            // Turn LED on
        }
    });

    // Initialize
    core.begin();
}

void loop() {
    core.loop();
}
// --- quick start end ---

namespace {

// Reads a repository file, given from the repository's root; empty when none
// of the places it may be found holds it. The program runs from the
// component's directory; the test file's own path gives a second way in.
std::string readRepoFile(const std::string& fromRoot) {
    std::vector<std::string> candidates;
    candidates.push_back("../" + fromRoot);
    candidates.push_back(fromRoot);
    std::string here = __FILE__;
    size_t slash = here.find_last_of('/');
    if (slash != std::string::npos) {
        // <component>/test/<suite>/<file>.cpp: three levels up is the root.
        candidates.push_back(here.substr(0, slash) + "/../../../" + fromRoot);
    }
    for (const auto& path : candidates) {
        std::ifstream in(path.c_str());
        if (in) {
            std::stringstream ss;
            ss << in.rdbuf();
            return ss.str();
        }
    }
    return "";
}

std::string readThisFile() {
    std::vector<std::string> candidates;
    candidates.push_back(__FILE__);
    candidates.push_back("test/test_mqtt_readme_quick_start/test_mqtt_readme_quick_start.cpp");
    candidates.push_back("../DomoticsCore-MQTT/test/test_mqtt_readme_quick_start/test_mqtt_readme_quick_start.cpp");
    for (const auto& path : candidates) {
        std::ifstream in(path.c_str());
        if (in) {
            std::stringstream ss;
            ss << in.rdbuf();
            return ss.str();
        }
    }
    return "";
}

// The code alone: comments dropped (string literals kept as they are),
// then every whitespace character, so only the tokens are compared.
std::string tokensOnly(const std::string& src) {
    std::string out;
    bool inString = false;
    for (size_t i = 0; i < src.size(); i++) {
        char c = src[i];
        if (inString) {
            out += c;
            if (c == '\\' && i + 1 < src.size()) { out += src[++i]; continue; }
            if (c == '"') inString = false;
            continue;
        }
        if (c == '"') { inString = true; out += c; continue; }
        if (c == '/' && i + 1 < src.size() && src[i + 1] == '/') {
            while (i < src.size() && src[i] != '\n') i++;
            continue;
        }
        if (c == '/' && i + 1 < src.size() && src[i + 1] == '*') {
            size_t end = src.find("*/", i + 2);
            i = (end == std::string::npos) ? src.size() : end + 1;
            continue;
        }
        out += c;
    }
    std::string compact;
    for (char c : out) {
        if (!std::isspace((unsigned char)c)) compact += c;
    }
    return compact;
}

}  // namespace

void setUp() {}
void tearDown() {}

// Given the quick start of the MQTT README,
// When it is compiled on the native stubs (the code between the markers
// above, built into this program),
// Then it builds: and what builds is the README's quick start itself.
void test_the_readme_quick_start_is_the_code_this_suite_builds() {
    std::string readme = readRepoFile("DomoticsCore-MQTT/README.md");
    TEST_ASSERT_FALSE_MESSAGE(readme.empty(), "DomoticsCore-MQTT/README.md not found");
    size_t section = readme.find("\n## Quick Start");
    TEST_ASSERT_TRUE_MESSAGE(section != std::string::npos, "the README has no Quick Start section");
    size_t open = readme.find("```cpp", section);
    TEST_ASSERT_TRUE_MESSAGE(open != std::string::npos, "the Quick Start section holds no cpp block");
    size_t bodyStart = readme.find('\n', open);
    size_t close = readme.find("\n```", bodyStart);
    TEST_ASSERT_TRUE_MESSAGE(bodyStart != std::string::npos && close != std::string::npos,
                             "the Quick Start's cpp block is not closed");
    std::string readmeCode = readme.substr(bodyStart, close - bodyStart);

    std::string self = readThisFile();
    TEST_ASSERT_FALSE_MESSAGE(self.empty(), "this test cannot read its own source");
    const std::string beginMark = std::string("// --- quick start ") + "begin ---";
    const std::string endMark = std::string("// --- quick start ") + "end ---";
    size_t b = self.find(beginMark);
    TEST_ASSERT_TRUE_MESSAGE(b != std::string::npos, "no begin marker in this test");
    b += beginMark.size();
    size_t e = self.find(endMark, b);
    TEST_ASSERT_TRUE_MESSAGE(e != std::string::npos, "no end marker in this test");
    std::string builtCode = self.substr(b, e - b);

    TEST_ASSERT_EQUAL_STRING_MESSAGE(
        tokensOnly(builtCode).c_str(), tokensOnly(readmeCode).c_str(),
        "the README's quick start is not the code this suite builds");
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_the_readme_quick_start_is_the_code_this_suite_builds);
    return UNITY_END();
}

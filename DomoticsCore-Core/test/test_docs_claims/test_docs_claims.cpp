#include <unity.h>
#include <sys/stat.h>
#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

void setUp(void) {}
void tearDown(void) {}

static bool isRegularFile(const std::string& path) {
    struct stat st;
    return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

// A page of the repository's docs/ folder, found from the project directory
// (pio test runs there) or from this file's own location.
static std::string readDoc(const std::string& relative) {
    std::string here = __FILE__;
    const size_t slash = here.find_last_of('/');
    std::string fromFile = here.substr(0, slash == std::string::npos ? 0 : slash);
    const std::vector<std::string> candidates = {
        "../docs/" + relative,
        fromFile + "/../../../docs/" + relative,
    };
    for (const std::string& c : candidates) {
        if (!isRegularFile(c)) continue;
        std::ifstream in(c);
        std::stringstream ss;
        ss << in.rdbuf();
        return ss.str();
    }
    TEST_FAIL_MESSAGE("a docs page was not found");
    return "";
}

static std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return (char)std::tolower(c); });
    return s;
}

static std::vector<std::string> linesOf(const std::string& text) {
    std::vector<std::string> out;
    std::stringstream ss(text);
    std::string line;
    while (std::getline(ss, line)) out.push_back(line);
    return out;
}

static bool has(const std::string& hay, const std::string& needle) {
    return hay.find(needle) != std::string::npos;
}

static bool hasAny(const std::string& hay, const std::vector<std::string>& needles) {
    for (const std::string& n : needles) {
        if (has(hay, n)) return true;
    }
    return false;
}

static bool isTableRow(const std::string& line) {
    const size_t i = line.find_first_not_of(" \t");
    return i != std::string::npos && line[i] == '|';
}

// The table row naming a file or constant, or "" when no row does.
static std::string tableRowNaming(const std::string& text, const std::string& name) {
    for (const std::string& line : linesOf(text)) {
        if (isTableRow(line) && has(line, name)) return line;
    }
    return "";
}

// The page cut into blocks of consecutive non-blank lines, each lower-cased.
static std::vector<std::string> blocksOf(const std::string& text) {
    std::vector<std::string> out;
    std::string cur;
    for (const std::string& line : linesOf(text)) {
        if (line.find_first_not_of(" \t\r") == std::string::npos) {
            if (!cur.empty()) out.push_back(lower(cur));
            cur.clear();
        } else {
            cur += line + "\n";
        }
    }
    if (!cur.empty()) out.push_back(lower(cur));
    return out;
}

// Given the component lifecycle page,
// When I read its events table,
// Then no row gives a publishing moment to an event the code never publishes:
// EVENT_COMPONENT_ERROR and EVENT_SYSTEM_REBOOT are named in Events.h and
// published nowhere, so every line of the page naming either says outright
// that it is not published, and gives it no moment.
void test_events_table_gives_no_moment_to_unpublished_events(void) {
    const std::string page = readDoc("architecture/component-lifecycle.md");
    const std::vector<std::string> names = {"EVENT_COMPONENT_ERROR", "component/error",
                                            "EVENT_SYSTEM_REBOOT", "system/reboot"};
    const std::vector<std::string> saysNotPublished = {
        "not published", "never published", "no code publishes", "nothing publishes", "unpublished"};
    const std::vector<std::string> givesMoment = {
        "initialization failure", "initialisation failure", "on failure", "on reboot",
        "before system reboot", "before the system reboot", "before reboot", "before a reboot",
        "before rebooting", "when a component fails", "when initialization fails"};
    for (const std::string& line : linesOf(page)) {
        bool names_it = false;
        for (const std::string& n : names) {
            if (has(line, n)) names_it = true;
        }
        if (!names_it) continue;
        const std::string l = lower(line);
        TEST_ASSERT_TRUE_MESSAGE(hasAny(l, saysNotPublished),
                                 (std::string("a line names an unpublished event without saying it is not published: ") +
                                  line).c_str());
        TEST_ASSERT_FALSE_MESSAGE(hasAny(l, givesMoment),
                                  (std::string("a line gives an unpublished event a publishing moment: ") +
                                   line).c_str());
    }
    // The events that are published keep their rows.
    TEST_ASSERT_FALSE_MESSAGE(tableRowNaming(page, "EVENT_SYSTEM_READY").empty(),
                              "the events table lost its EVENT_SYSTEM_READY row");
}

// Given a component with an optional dependency that is not registered,
// When I read the lifecycle page,
// Then it says that dependency can be absent in afterAllComponentsReady(): a
// block of the page names optional, afterAllComponentsReady() and absence
// together, and no line promises every dependency is available there unless
// it limits the promise to required ones and says the optional ones can be absent.
void test_lifecycle_page_says_optional_dependency_can_be_absent(void) {
    const std::string page = readDoc("architecture/component-lifecycle.md");

    const std::vector<std::string> promises = {
        "guaranteed available", "always available", "all dependencies", "available here",
    "every dependency"};
    for (const std::string& line : linesOf(page)) {
        const std::string l = lower(line);
        if (!hasAny(l, promises)) continue;
        const bool limited = has(l, "required") &&
            hasAny(l, {"absent", "not registered", "not guaranteed", "may be missing", "can be missing"});
        TEST_ASSERT_TRUE_MESSAGE(limited,
                                 (std::string("a line promises dependencies are available without limiting it to required ones: ") +
                                  line).c_str());
    }

    bool saysAbsent = false;
    for (const std::string& block : blocksOf(page)) {
        if (has(block, "optional") && has(block, "afterallcomponentsready") &&
        hasAny(block, {"absent", "not registered", "null"})) {
            saysAbsent = true;
        }
    }
    TEST_ASSERT_TRUE_MESSAGE(saysAbsent,
                             "no passage ties an optional dependency, afterAllComponentsReady() and its absence together");
}

// Given the HAL architecture page,
// When I compare it with the HAL headers,
// Then the namespace, the routing macros and the table of HAL files match them:
// the namespace is DomoticsCore::HAL::Platform; WebUI_HAL.h and MQTT_HAL.h route
// on ARDUINO_ARCH_ESP32, not on the DOMOTICS_PLATFORM macros; and the table
// lists CoreLog_HAL.h, Testing/HeapTracker_HAL.h and WebUI/WebResponse_HAL.h.
void test_hal_page_matches_the_hal_headers(void) {
    const std::string page = readDoc("architecture/hal-architecture.md");
    const std::vector<std::string> lines = linesOf(page);

    TEST_ASSERT_TRUE_MESSAGE(has(page, "DomoticsCore::HAL::Platform"),
                             "the page does not give the namespace DomoticsCore::HAL::Platform");
    TEST_ASSERT_FALSE_MESSAGE(has(page, "DomoticsCore::Platform"),
                              "the page still names the namespace DomoticsCore::Platform");
    for (const std::string& line : lines) {
        if (!has(line, "DomoticsCore::HAL::Platform")) continue;
        const std::string l = lower(line);
        TEST_ASSERT_FALSE_MESSAGE(has(l, "wrapper") || has(l, "backward-compatible"),
                                  (std::string("the namespace line still calls HAL a wrapper: ") + line).c_str());
    }

    const std::string whole = lower(page);
    for (const char* claim : {"same pattern", "all component hal", "every component", "all hal files"}) {
        TEST_ASSERT_FALSE_MESSAGE(has(whole, claim),
                                  (std::string("the page still says every HAL file routes the same way: ") +
                                   claim).c_str());
    }
    // WebUI_HAL.h and MQTT_HAL.h each route on ARDUINO_ARCH_ESP32: the page says
    // so within a few lines of naming each of them.
    for (const char* header : {"WebUI_HAL.h", "MQTT_HAL.h"}) {
        bool near = false;
        for (size_t i = 0; i < lines.size(); ++i) {
            if (!has(lines[i], header)) continue;
            const size_t from = i >= 10 ? i - 10 : 0;
            const size_t to = std::min(lines.size(), i + 11);
            for (size_t j = from; j < to; ++j) {
                if (has(lines[j], "ARDUINO_ARCH_ESP32")) near = true;
            }
        }
        TEST_ASSERT_TRUE_MESSAGE(near,
                                 (std::string("the page does not say, near ") + header +
                                  ", that it routes on ARDUINO_ARCH_ESP32").c_str());
    }

    TEST_ASSERT_FALSE_MESSAGE(tableRowNaming(page, "CoreLog_HAL.h").empty(),
                              "the table of HAL files has no row for CoreLog_HAL.h");
    const std::string heap = tableRowNaming(page, "HeapTracker_HAL.h");
    TEST_ASSERT_FALSE_MESSAGE(heap.empty(), "the table of HAL files has no row for HeapTracker_HAL.h");
    TEST_ASSERT_TRUE_MESSAGE(has(heap, "Testing/HeapTracker_HAL.h") || has(heap, "DomoticsCore/Testing/"),
                             "the HeapTracker_HAL.h row does not give its Testing/ location");
    const std::string web = tableRowNaming(page, "WebResponse_HAL.h");
    TEST_ASSERT_FALSE_MESSAGE(web.empty(), "the table of HAL files has no row for WebResponse_HAL.h");
    TEST_ASSERT_TRUE_MESSAGE(has(web, "WebUI/WebResponse_HAL.h") || has(web, "DomoticsCore/WebUI/"),
                             "the WebResponse_HAL.h row does not give its WebUI/ location");
}

// True when a negation ("no", "without") is followed within 40 characters by "mqtt".
static bool deniesMqtt(const std::string& l) {
    for (const std::string neg : {std::string("no"), std::string("without")}) {
        size_t p = 0;
        while ((p = l.find(neg, p)) != std::string::npos) {
            const bool startOk = p == 0 || !std::isalpha((unsigned char)l[p - 1]);
            const size_t end = p + neg.size();
            const bool endOk = end >= l.size() || !std::isalpha((unsigned char)l[end]);
            if (startOk && endOk && has(l.substr(end, 40), "mqtt")) return true;
            p = end;
        }
    }
    return false;
}

// Given the Home Assistant index,
// When I read its architecture line,
// Then it no longer says the component holds no direct MQTT client reference:
// the line denies no MQTT client or reference in any wording, since the
// component fetches MQTTComponent from the registry and calls it.
void test_ha_index_architecture_line_keeps_no_false_mqtt_claim(void) {
    const std::string page = readDoc("components/home-assistant/index.md");
    std::string architecture;
    for (const std::string& line : linesOf(page)) {
        if (has(line, "**Architecture:**")) architecture = line;
    }
    TEST_ASSERT_FALSE_MESSAGE(architecture.empty(), "the index has no architecture line");
    const std::string l = lower(architecture);
    TEST_ASSERT_FALSE_MESSAGE(deniesMqtt(l),
                              (std::string("the architecture line still denies an MQTT reference: ") + architecture).c_str());
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_events_table_gives_no_moment_to_unpublished_events);
    RUN_TEST(test_lifecycle_page_says_optional_dependency_can_be_absent);
    RUN_TEST(test_hal_page_matches_the_hal_headers);
    RUN_TEST(test_ha_index_architecture_line_keeps_no_false_mqtt_claim);
    return UNITY_END();
}

/**
 * @file test_mqtt_docs_removed_callbacks.cpp
 * @brief The pages that teach the MQTT component show its events, not the
 *        onConnect / onDisconnect / onMessage calls it no longer has.
 *
 * Scenario "no page teaches a removed call":
 *   Given the MQTT README, specification and state-machine pages, the Home
 *     Assistant specification and the two event reference pages,
 *   When their code blocks are read,
 *   Then none calls nor lists onConnect, onDisconnect or onMessage on the
 *     MQTT component,
 *   And each shows the event that replaces it,
 *   And the "before" examples of the two event reference pages, which show
 *     the old calls on purpose, are marked as removed.
 *
 * Clauses, and what holds each:
 *   - the six pages: each read from the repository; a missing page fails.
 *   - none calls nor lists the three (a call `mqtt->onConnect(`,
 *     `mqttPtr->onConnect(`, a declaration `bool onConnect(`, a diagram's
 *     `onConnect()`): any fenced block holding `onConnect(`,
 *     `onDisconnect(` or `onMessage(` fails, on the four component pages.
 *   - each shows the event that replaces it: for each call a page's code
 *     blocks hold today, one of the page's fenced code blocks must name
 *     its event, by its constant (EVENT_CONNECTED, EVENT_DISCONNECTED,
 *     EVENT_MESSAGE) or its topic (mqtt/connected, mqtt/disconnected,
 *     mqtt/message). A mention in prose or in an HTML comment outside the
 *     code blocks does not count.
 *   - the "before" examples are kept and marked as removed: each of the two
 *     reference pages still holds a block with an old call, and every such
 *     block says "removed", in the block or in the three lines that lead
 *     into it (its heading or its caption).
 * Cheapest wrong change: delete the old calls and name the event only in
 * prose; the event check, reading code blocks alone, fails. Delete the
 * reference pages' "before" blocks; the kept-block check fails. Leave a
 * block unmarked; the marking check fails.
 */

#include <unity.h>
#include <cctype>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace {

std::string lower(std::string s) {
    for (auto& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

// Reads a repository file, given from the repository's root; empty when none
// of the places it may be found holds it.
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

struct Block {
    std::string leadIn;   // up to three non-empty lines before the fence
    std::string content;  // the lines between the fences
    int line;             // the opening fence's line, from 1
};

std::string trimLeft(const std::string& s) {
    size_t i = s.find_first_not_of(" \t");
    return i == std::string::npos ? "" : s.substr(i);
}

std::vector<Block> fencedBlocks(const std::string& page) {
    std::vector<Block> blocks;
    std::istringstream in(page);
    std::string line;
    std::vector<std::string> recent;
    bool inside = false;
    Block current;
    int n = 0;
    while (std::getline(in, line)) {
        n++;
        bool fence = trimLeft(line).rfind("```", 0) == 0;
        if (inside) {
            if (fence) {
                blocks.push_back(current);
                inside = false;
                recent.clear();
            } else {
                current.content += line + "\n";
            }
            continue;
        }
        if (fence) {
            current = Block();
            current.line = n;
            for (const auto& r : recent) current.leadIn += r + "\n";
            inside = true;
            continue;
        }
        if (!trimLeft(line).empty()) {
            recent.push_back(line);
            if (recent.size() > 3) recent.erase(recent.begin());
        }
    }
    return blocks;
}

const char* const kRemovedCalls[] = {"onConnect(", "onDisconnect(", "onMessage("};

// The first removed call a text holds, or nullptr.
const char* removedCallIn(const std::string& text) {
    for (const char* call : kRemovedCalls) {
        if (text.find(call) != std::string::npos) return call;
    }
    return nullptr;
}

struct Page {
    const char* path;
    bool reference;      // an event reference page: its "before" examples stay, marked
    bool connected;      // the events that replace the calls its blocks held
    bool disconnected;
    bool message;
};

const Page kPages[] = {
    {"DomoticsCore-MQTT/README.md", false, true, true, true},
    {"DomoticsCore-MQTT/SPECIFICATIONS.md", false, true, true, true},
    {"DomoticsCore-MQTT/STATE_MACHINE.md", false, true, false, false},
    {"DomoticsCore-HomeAssistant/SPECIFICATIONS.md", false, true, false, true},
    {"docs/reference/eventbus-decoupling.md", true, true, false, true},
    {"docs/reference/eventbus-troubleshooting.md", true, true, false, true},
};

std::string readPage(const char* path) {
    std::string page = readRepoFile(path);
    std::string why = std::string(path) + " not found";
    TEST_ASSERT_FALSE_MESSAGE(page.empty(), why.c_str());
    return page;
}

}  // namespace

void setUp() {}
void tearDown() {}

// Then none calls nor lists onConnect, onDisconnect or onMessage: on the
// four component pages, no code block holds one at all.
void test_no_component_page_code_block_holds_a_removed_call() {
    for (const Page& p : kPages) {
        if (p.reference) continue;
        std::string page = readPage(p.path);
        for (const Block& b : fencedBlocks(page)) {
            const char* call = removedCallIn(b.content);
            if (call) {
                std::string why = std::string(p.path) + ": the code block at line " +
                                  std::to_string(b.line) + " holds " + call;
                TEST_FAIL_MESSAGE(why.c_str());
            }
        }
    }
}

// And the "before" examples of the two event reference pages are kept and
// marked as removed: every block holding an old call says "removed", in the
// block or the lines leading into it.
void test_reference_pages_mark_their_before_examples_as_removed() {
    for (const Page& p : kPages) {
        if (!p.reference) continue;
        std::string page = readPage(p.path);
        int before = 0;
        for (const Block& b : fencedBlocks(page)) {
            const char* call = removedCallIn(b.content);
            if (!call) continue;
            before++;
            bool marked = lower(b.leadIn + b.content).find("removed") != std::string::npos;
            std::string why = std::string(p.path) + ": the code block at line " +
                              std::to_string(b.line) + " holds " + call +
                              " and is not marked as removed";
            TEST_ASSERT_TRUE_MESSAGE(marked, why.c_str());
        }
        std::string gone = std::string(p.path) + ": its before example, showing the old calls, is gone";
        TEST_ASSERT_TRUE_MESSAGE(before > 0, gone.c_str());
    }
}

// And each shows the event that replaces it: by its constant or its topic,
// inside one of the page's fenced code blocks (the scenario reads code
// blocks; prose does not count).
void test_each_page_shows_the_event_that_replaces_each_removed_call() {
    struct Event { const char* constant; const char* topic; };
    const Event connected{"EVENT_CONNECTED", "mqtt/connected"};
    const Event disconnected{"EVENT_DISCONNECTED", "mqtt/disconnected"};
    const Event message{"EVENT_MESSAGE", "mqtt/message"};
    for (const Page& p : kPages) {
        std::string page = readPage(p.path);
        std::string code;
        for (const Block& b : fencedBlocks(page)) code += b.content;
        std::vector<Event> wanted;
        if (p.connected) wanted.push_back(connected);
        if (p.disconnected) wanted.push_back(disconnected);
        if (p.message) wanted.push_back(message);
        for (const Event& ev : wanted) {
            bool shown = code.find(ev.constant) != std::string::npos ||
                         code.find(ev.topic) != std::string::npos;
            std::string why = std::string(p.path) + ": no code block shows the event " + ev.topic +
                              " (" + ev.constant + ") that replaces its removed call";
            TEST_ASSERT_TRUE_MESSAGE(shown, why.c_str());
        }
    }
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_no_component_page_code_block_holds_a_removed_call);
    RUN_TEST(test_reference_pages_mark_their_before_examples_as_removed);
    RUN_TEST(test_each_page_shows_the_event_that_replaces_each_removed_call);
    return UNITY_END();
}

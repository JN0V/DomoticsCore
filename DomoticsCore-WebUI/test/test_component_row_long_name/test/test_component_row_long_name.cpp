/**
 * @file test_component_row_long_name.cpp
 * @brief A long component name keeps every badge and switch in the
 *        Components card on a tablet or a computer.
 *
 * Nothing here lays the page out: the suite reads webui_src/style.css and
 * works out the declarations a window of a given width gets, from the rules
 * outside @media and those of every block whose min-width and max-width
 * hold at that width, the last declaration of a property winning.
 */

#include <unity.h>
#include <cctype>
#include <fstream>
#include <map>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

void setUp(void) {}
void tearDown(void) {}

struct Rule {
    std::string media;  // empty outside @media
    std::vector<std::string> selectors;
    std::string body;
};

static std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

static std::string collapse(const std::string& s) {
    std::string out;
    bool space = false;
    for (char c : trim(s)) {
        if (std::isspace(static_cast<unsigned char>(c))) { space = true; continue; }
        if (space && !out.empty()) out += ' ';
        space = false;
        out += c;
    }
    return out;
}

// The stylesheet, read from where the suite runs (its project folder) or
// from beside this file, its comments taken out.
static std::string readCss() {
    std::string here = __FILE__;
    std::vector<std::string> paths = {
        "../../webui_src/style.css",
        "DomoticsCore-WebUI/webui_src/style.css",
        "webui_src/style.css",
    };
    const size_t slash = here.find_last_of("/\\");
    if (slash != std::string::npos) paths.push_back(here.substr(0, slash) + "/../../../webui_src/style.css");
    std::string text;
    for (const auto& p : paths) {
        std::ifstream in(p.c_str());
        if (!in) continue;
        std::stringstream ss;
        ss << in.rdbuf();
        text = ss.str();
        break;
    }
    TEST_ASSERT_FALSE_MESSAGE(text.empty(), "webui_src/style.css not found");
    std::string out;
    for (size_t i = 0; i < text.size();) {
        if (text.compare(i, 2, "/*") == 0) {
            const size_t end = text.find("*/", i + 2);
            i = end == std::string::npos ? text.size() : end + 2;
        } else {
            out += text[i++];
        }
    }
    return out;
}

static void parse(const std::string& css, const std::string& media, std::vector<Rule>& out) {
    size_t i = 0;
    while (i < css.size()) {
        const size_t open = css.find('{', i);
        if (open == std::string::npos) break;
        const std::string head = trim(css.substr(i, open - i));
        if (head.compare(0, 1, "@") == 0) {
            size_t j = open + 1;
            int depth = 1;
            for (; j < css.size() && depth; ++j) {
                if (css[j] == '{') ++depth;
                else if (css[j] == '}') --depth;
            }
            if (head.compare(0, 6, "@media") == 0) {
                parse(css.substr(open + 1, j - open - 2), trim(head.substr(6)), out);
            }
            i = j;
            continue;
        }
        const size_t close = css.find('}', open);
        if (close == std::string::npos) break;
        Rule r;
        r.media = media;
        std::stringstream sels(head);
        std::string s;
        while (std::getline(sels, s, ',')) r.selectors.push_back(collapse(s));
        r.body = css.substr(open + 1, close - open - 1);
        out.push_back(r);
        i = close + 1;
    }
}

// Whether a rule in @media `media` (empty outside one) applies to a
// window `w` px wide.
static bool appliesAt(const std::string& media, double w) {
    if (media.empty()) return true;
    std::stringstream qs(media);
    std::string q;
    static const std::regex bound("(min|max)-width:\\s*([0-9]+(?:\\.[0-9]+)?)(px|em|rem)");
    while (std::getline(qs, q, ',')) {
        if (q.find("print") != std::string::npos && q.find("not") == std::string::npos) continue;
        bool holds = true;
        for (std::sregex_iterator it(q.begin(), q.end(), bound), end; it != end; ++it) {
            double px = std::stod((*it)[2]);
            if ((*it)[3] != "px") px *= 16;
            if ((*it)[1] == "min" ? w < px : w > px) holds = false;
        }
        if (holds) return true;
    }
    return false;
}

// The declarations `sel` gets in a window `w` px wide, `property -> value`.
static std::map<std::string, std::string> declarationsAt(const std::string& sel, double w) {
    std::vector<Rule> rules;
    parse(readCss(), "", rules);
    std::map<std::string, std::string> out;
    for (const auto& r : rules) {
        if (!appliesAt(r.media, w)) continue;
        bool match = false;
        for (const auto& s : r.selectors) match = match || s == sel;
        if (!match) continue;
        std::stringstream ds(r.body);
        std::string d;
        while (std::getline(ds, d, ';')) {
            const size_t colon = d.find(':');
            if (colon == std::string::npos) continue;
            std::string prop = trim(d.substr(0, colon));
            for (auto& c : prop) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            std::string value = d.substr(colon + 1);
            const size_t imp = value.find("!important");
            if (imp != std::string::npos) value.erase(imp);
            if (!prop.empty()) out[prop] = collapse(value);
        }
    }
    return out;
}

static std::string get(const std::map<std::string, std::string>& m, const char* key) {
    auto it = m.find(key);
    return it == m.end() ? std::string() : it->second;
}

static bool matches(const std::string& s, const char* re) {
    return std::regex_search(s, std::regex(re));
}

static const char* ROW = ".components-card .comp-row";
static const char* NAME = ".components-card .comp-name";
static const char* STATUS = ".components-card .comp-status";
static const char* BADGE = ".components-card .comp-status .field-value";
static const char* TOGGLE = ".components-card .comp-toggle";

// Whether the name breaks a word with no space over several lines.
static bool nameWraps(const std::map<std::string, std::string>& name) {
    std::string wrap = get(name, "overflow-wrap");
    if (wrap.empty()) wrap = get(name, "word-wrap");
    const std::string breaks = get(name, "word-break");
    return wrap == "anywhere" || wrap == "break-word" || breaks == "break-all" || breaks == "break-word";
}

// A component's row in a window `w` px wide: the name's column can shrink
// under a name with no space, the name wraps there (never cut with an
// ellipsis), and the badge and the switch keep their own columns, the
// badge whole. Shrinking is allowed by the column (minmax(0, ...)), by the
// name (min-width: 0, an overflow other than visible) or by a wrap
// anywhere.
static void assertLongNameFits(double w) {
    const auto row = declarationsAt(ROW, w);
    const auto name = declarationsAt(NAME, w);
    const auto badge = declarationsAt(BADGE, w);
    const std::string cols = get(row, "grid-template-columns");
    std::smatch tracks;
    const bool threeTracks = std::regex_match(cols, tracks, std::regex("^(minmax\\([^)]*\\)|\\S+) auto auto$"));
    std::string wrap = get(name, "overflow-wrap");
    if (wrap.empty()) wrap = get(name, "word-wrap");
    const bool shrinks = (threeTracks && matches(tracks[1].str(), "^minmax\\(\\s*0(px)?\\s*,"))
        || matches(get(name, "min-width"), "^0(px)?$")
        || matches(get(name, "overflow").empty() ? get(name, "overflow-x") : get(name, "overflow"), "^(hidden|clip|auto|scroll)$")
        || wrap == "anywhere" || get(name, "word-break") == "break-all";
    const std::string at = "at " + std::to_string(static_cast<int>(w)) + " px ";
    TEST_ASSERT_TRUE_MESSAGE(shrinks, (at + "the name's column cannot shrink under a name with no space: it pushes every badge and switch out of the card (" + cols + ")").c_str());
    TEST_ASSERT_TRUE_MESSAGE(nameWraps(name), (at + "a name with no space cannot break over several lines").c_str());
    TEST_ASSERT_FALSE_MESSAGE(matches(get(name, "white-space"), "nowrap|^pre$"), (at + "the name is kept on one line").c_str());
    TEST_ASSERT_FALSE_MESSAGE(get(name, "text-overflow") == "ellipsis", (at + "the name is cut with an ellipsis, not wrapped").c_str());
    TEST_ASSERT_TRUE_MESSAGE(threeTracks, (at + "the row is not the name's column, then the badge's and the switch's: " + cols).c_str());
    TEST_ASSERT_EQUAL_STRING_MESSAGE("nowrap", get(badge, "white-space").c_str(), (at + "the Enabled badge is cut over several lines").c_str());
}

// Tablet.
// Given a component named with 35 letters and no space (a name no line
// break can cut but a wrap anywhere), When "Components" is opened at
// 768 px, Then every badge and switch is inside the card and the page does
// not scroll sideways.
// Clauses: at 768 px exactly (a rule in the phone block alone does not
// count); the name's column shrinks (the first assertion); the name wraps
// rather than overflows the card, so nothing scrolls sideways (the wrap,
// white-space and ellipsis assertions); the badge and the switch keep their
// columns and the badge stays whole.
// Cheapest wrong change: a min-width: 0 alone, the name then overflowing
// its column over the badge; the wrap assertion refuses it.
void test_tablet_long_name_keeps_badges_and_switches_in_card(void) {
    assertLongNameFits(768);
}

// Computer.
// Given the same device, When "Components" is opened at 1280 px, Then
// every badge and switch is inside the card and the page does not scroll
// sideways.
// Clauses: as at 768 px, read at 1280 px: a rule given only in a block up
// to 1279 px or under is refused.
void test_computer_long_name_keeps_badges_and_switches_in_card(void) {
    assertLongNameFits(1280);
}

// Longer still.
// Given a name of 50 letters with no space, When "Components" is opened at
// 768 px, Then the name is on several lines and the switch is in the card.
// Clauses: the name breaks over several lines (overflow-wrap or
// word-break, first), never on one line nor cut with an ellipsis; the
// switch keeps its own column, the name's column shrinking.
// Cheapest wrong change: a wrap rule with the column still at its
// min-content; the shrink assertion refuses it.
void test_longer_name_wraps_and_switch_stays_in_card(void) {
    TEST_ASSERT_TRUE_MESSAGE(nameWraps(declarationsAt(NAME, 768)),
        "at 768 px a name of 50 letters with no space stays on one line");
    assertLongNameFits(768);
}

// Usual names.
// Given components named WebUI, Wifi, MQTT and HomeAssistant only, When
// "Components" is opened at 768, 1024 and 1280 px, Then every row is where
// it was before.
// Clauses: at each of the three widths; the row is a grid of the name's
// column then two auto columns (a short name fills 1fr whether its minimum
// is auto or 0, so minmax(0, 1fr) lays it out the same); its alignment,
// padding and no gap as before; the badge right aligned with its 0.75rem,
// the switch right aligned; the name bold.
// Kept as today: passes on the base and must keep passing.
void test_usual_names_rows_laid_out_as_before(void) {
    for (double w : {768.0, 1024.0, 1280.0}) {
        const std::string at = "at " + std::to_string(static_cast<int>(w)) + " px ";
        const auto row = declarationsAt(ROW, w);
        TEST_ASSERT_TRUE_MESSAGE(matches(get(row, "grid-template-columns"), "^(1fr|minmax\\(0(px)?, ?1fr\\)) auto auto$"),
            (at + "the columns of a component's row moved").c_str());
        TEST_ASSERT_EQUAL_STRING_MESSAGE("grid", get(row, "display").c_str(), (at + "the row is no longer a grid").c_str());
        TEST_ASSERT_EQUAL_STRING_MESSAGE("center", get(row, "align-items").c_str(), (at + "the row is aligned otherwise").c_str());
        TEST_ASSERT_EQUAL_STRING_MESSAGE("0.5rem 0.25rem", get(row, "padding").c_str(), (at + "the row's padding changed").c_str());
        TEST_ASSERT_TRUE_MESSAGE(row.count("gap") == 0 && row.count("column-gap") == 0, (at + "a gap moves the row's columns").c_str());
        const auto status = declarationsAt(STATUS, w);
        TEST_ASSERT_EQUAL_STRING_MESSAGE("right", get(status, "text-align").c_str(), (at + "the badge is no longer right aligned").c_str());
        TEST_ASSERT_EQUAL_STRING_MESSAGE("0.75rem", get(status, "padding-right").c_str(), (at + "the space before the switch changed").c_str());
        TEST_ASSERT_EQUAL_STRING_MESSAGE("right", get(declarationsAt(TOGGLE, w), "text-align").c_str(), (at + "the switch is no longer right aligned").c_str());
        TEST_ASSERT_EQUAL_STRING_MESSAGE("600", get(declarationsAt(NAME, w), "font-weight").c_str(), (at + "the name is no longer bold").c_str());
    }
}

// Phone.
// Given a window under 768 px, When "Components" is opened, Then nothing
// has changed.
// Clauses: at 360 and 767 px, wherever the rules now sit; the row's
// columns minmax(0, 1fr) auto auto; the name's min-width 0 and its wrap
// anywhere; the badge whole; the badge's column as before.
// Kept as today: passes on the base and must keep passing.
void test_phone_component_row_as_today(void) {
    for (double w : {360.0, 767.0}) {
        const std::string at = "at " + std::to_string(static_cast<int>(w)) + " px ";
        const auto row = declarationsAt(ROW, w);
        TEST_ASSERT_EQUAL_STRING_MESSAGE("minmax(0, 1fr) auto auto", get(row, "grid-template-columns").c_str(), (at + "the row's columns changed").c_str());
        TEST_ASSERT_EQUAL_STRING_MESSAGE("0.5rem 0.25rem", get(row, "padding").c_str(), (at + "the row's padding changed").c_str());
        const auto name = declarationsAt(NAME, w);
        TEST_ASSERT_EQUAL_STRING_MESSAGE("0", get(name, "min-width").c_str(), (at + "the name no longer shrinks").c_str());
        TEST_ASSERT_EQUAL_STRING_MESSAGE("anywhere", get(name, "overflow-wrap").c_str(), (at + "the name no longer wraps anywhere").c_str());
        const auto badge = declarationsAt(BADGE, w);
        TEST_ASSERT_EQUAL_STRING_MESSAGE("nowrap", get(badge, "white-space").c_str(), (at + "the badge is cut over several lines").c_str());
        TEST_ASSERT_EQUAL_STRING_MESSAGE("normal", get(badge, "overflow-wrap").c_str(), (at + "the badge may break anywhere").c_str());
        TEST_ASSERT_EQUAL_STRING_MESSAGE("0.75rem", get(declarationsAt(STATUS, w), "padding-right").c_str(), (at + "the space before the switch changed").c_str());
    }
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_tablet_long_name_keeps_badges_and_switches_in_card);
    RUN_TEST(test_computer_long_name_keeps_badges_and_switches_in_card);
    RUN_TEST(test_longer_name_wraps_and_switch_stays_in_card);
    RUN_TEST(test_usual_names_rows_laid_out_as_before);
    RUN_TEST(test_phone_component_row_as_today);
    return UNITY_END();
}

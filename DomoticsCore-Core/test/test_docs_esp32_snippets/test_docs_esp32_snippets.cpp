#include <unity.h>
#include <sys/stat.h>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

void setUp(void) {}
void tearDown(void) {}

static bool isRegularFile(const std::string& path) {
    struct stat st;
    return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

// A file of the repository, given from its root, found from the project
// directory (pio test runs there) or from this file's own location.
static std::string readRepoFile(const std::string& relative) {
    std::string here = __FILE__;
    const size_t slash = here.find_last_of('/');
    std::string fromFile = here.substr(0, slash == std::string::npos ? 0 : slash);
    const std::vector<std::string> candidates = {
        "../" + relative,
        fromFile + "/../../../" + relative,
    };
    for (const std::string& c : candidates) {
        if (!isRegularFile(c)) continue;
        std::ifstream in(c);
        std::stringstream ss;
        ss << in.rdbuf();
        return ss.str();
    }
    TEST_FAIL_MESSAGE((std::string("a page of the repository was not found: ") + relative).c_str());
    return "";
}

static bool has(const std::string& hay, const std::string& needle) {
    return hay.find(needle) != std::string::npos;
}

static std::vector<std::string> linesOf(const std::string& text) {
    std::vector<std::string> out;
    std::stringstream ss(text);
    std::string line;
    while (std::getline(ss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        out.push_back(line);
    }
    return out;
}

static std::string trim(const std::string& s) {
    const size_t b = s.find_first_not_of(" \t");
    if (b == std::string::npos) return "";
    const size_t e = s.find_last_not_of(" \t");
    return s.substr(b, e - b + 1);
}

static std::vector<std::string> tokens(const std::string& s) {
    std::vector<std::string> out;
    std::stringstream ss(s);
    std::string t;
    while (ss >> t) out.push_back(t);
    return out;
}

// An ini snippet of a page: its first line in the page, and its text.
struct Snippet {
    int line;
    std::string text;
};

// The page's ```ini blocks that build for ESP32 (platform espressif32).
static std::vector<Snippet> esp32Snippets(const std::string& page) {
    std::vector<Snippet> out;
    const std::vector<std::string> lines = linesOf(page);
    bool in = false;
    Snippet cur{0, ""};
    for (size_t i = 0; i < lines.size(); ++i) {
        const std::string t = trim(lines[i]);
        if (!in && t.rfind("```ini", 0) == 0) {
            in = true;
            cur = Snippet{(int)i + 2, ""};
        } else if (in && t.rfind("```", 0) == 0) {
            in = false;
            for (const std::string& l : linesOf(cur.text)) {
                const std::string lt = trim(l);
                if (lt.rfind("platform", 0) == 0 && has(lt, "espressif32")) {
                    out.push_back(cur);
                    break;
                }
            }
        } else if (in) {
            cur.text += lines[i] + "\n";
        }
    }
    return out;
}

using Section = std::map<std::string, std::string>;

// The snippet's ini, section by section, as PlatformIO reads it: a line
// whose trimmed text starts with # or ; is a comment, indented or not,
// and is dropped; a value is cut at a ; or at an inline " #"; a key's
// continuation lines (indented) join its value.
static std::map<std::string, Section> parseIni(const std::string& text) {
    std::map<std::string, Section> out;
    std::string section = "";
    std::string key = "";
    for (const std::string& raw : linesOf(text)) {
        const std::string whole = trim(raw);
        if (whole.empty() || whole[0] == '#' || whole[0] == ';') continue;
        std::string line = raw;
        size_t cut = line.find(';');
        const size_t hashSpace = line.find(" #");
        const size_t hashTab = line.find("\t#");
        if (hashSpace != std::string::npos && (cut == std::string::npos || hashSpace < cut)) cut = hashSpace;
        if (hashTab != std::string::npos && (cut == std::string::npos || hashTab < cut)) cut = hashTab;
        if (cut != std::string::npos) line = line.substr(0, cut);
        if (trim(line).empty()) continue;
        const bool indented = line[0] == ' ' || line[0] == '\t';
        const std::string t = trim(line);
        if (!indented && t[0] == '[') {
            section = t.substr(1, t.find(']') == std::string::npos ? std::string::npos : t.find(']') - 1);
            key = "";
            continue;
        }
        if (indented && !key.empty()) {
            out[section][key] += " " + t;
            continue;
        }
        const size_t eq = t.find('=');
        if (eq == std::string::npos) continue;
        key = trim(t.substr(0, eq));
        out[section][key] = trim(t.substr(eq + 1));
    }
    return out;
}

// The environment of the snippet that builds for ESP32, with what it
// inherits from [env] and ${env.KEY} replaced.
static Section esp32Env(const std::string& text) {
    std::map<std::string, Section> ini = parseIni(text);
    const Section base = ini.count("env") ? ini["env"] : Section{};
    for (auto& kv : ini) {
        Section& s = kv.second;
        if (!s.count("platform") || !has(s["platform"], "espressif32")) continue;
        Section env = base;
        for (auto& e : s) env[e.first] = e.second;
        for (auto& e : env) {
            for (auto& b : base) {
                const std::string ref = "${env." + b.first + "}";
                size_t p;
                while ((p = e.second.find(ref)) != std::string::npos) e.second.replace(p, ref.size(), b.second);
            }
        }
        return env;
    }
    return Section{};
}

// Flags as tokens, "-D NAME" joined into "-DNAME".
static std::vector<std::string> flagTokens(const std::string& s) {
    std::vector<std::string> raw = tokens(s);
    std::vector<std::string> out;
    for (size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] == "-D" && i + 1 < raw.size()) {
            out.push_back("-D" + raw[i + 1]);
            ++i;
        } else {
            out.push_back(raw[i]);
        }
    }
    return out;
}

// The CORE_DEBUG_LEVEL the image is compiled with: the environment's
// build_flags, then espressif32 8.0.0's own -DCORE_DEBUG_LEVEL=0 added
// after them, less every flag build_unflags removes; the last definition
// wins, and none at all compiles every log line out (level 0).
static int effectiveDebugLevel(const Section& env) {
    std::vector<std::string> flags =
        flagTokens(env.count("build_flags") ? env.at("build_flags") : "");
    flags.push_back("-DCORE_DEBUG_LEVEL=0");
    const std::vector<std::string> unflags =
        flagTokens(env.count("build_unflags") ? env.at("build_unflags") : "");
    int level = 0;
    for (const std::string& f : flags) {
        bool removed = false;
        for (const std::string& u : unflags) {
            if (u == f) removed = true;
        }
        if (removed) continue;
        const std::string name = "-DCORE_DEBUG_LEVEL";
        if (f == name) {
            level = 1;
        } else if (f.rfind(name + "=", 0) == 0) {
            level = std::atoi(f.c_str() + name.size() + 1);
        }
    }
    return level;
}

// Given the ESP32 snippet of the README copied as it is,
// When a sketch is built with it,
// Then the image holds the information and warning lines.
//
// The runner builds no ESP32 image: the test computes the level the
// snippet's flags give the image, as espressif32 8.0.0 builds it (its own
// -DCORE_DEBUG_LEVEL=0 added after the project's flags, unless unflagged).
// Information lines need a level of 3 or more, warnings 2 or more.
// Clauses:
// - the README's ESP32 snippet, as copied: every ```ini block of README.md
//   with platform espressif32 is read; at least one must be there.
// - information and warning lines: effective level >= 3, asserted for
//   each snippet, with its line in the README.
// Cheapest wrong change: add build_flags = -DCORE_DEBUG_LEVEL=3 and drop
// the unflag, so the framework's 0 comes last: the level computes to 0
// and the test stays red. Setting the level only in a comment (a line
// starting with # or ;, indented or not, or after an inline " #"):
// comments are dropped as PlatformIO drops them, so the level stays 0.
void test_readme_esp32_snippets_keep_info_and_warning_lines(void) {
    const std::string page = readRepoFile("README.md");
    const std::vector<Snippet> snippets = esp32Snippets(page);
    TEST_ASSERT_FALSE_MESSAGE(snippets.empty(), "the README holds no ESP32 ini snippet");
    for (const Snippet& s : snippets) {
        const int level = effectiveDebugLevel(esp32Env(s.text));
        TEST_ASSERT_GREATER_OR_EQUAL_INT_MESSAGE(
            3, level,
            (std::string("the README's ESP32 snippet at line ") + std::to_string(s.line) +
             " compiles the information and warning lines out (CORE_DEBUG_LEVEL " +
             std::to_string(level) + ")").c_str());
    }
}

// Given each ESP32 snippet of the getting-started page copied as it is,
// When the page's own sketch is built with it,
// Then it builds, fits the board, and holds the same lines.
//
// The page's Step 2 sketch (SystemConfig::fullStack()) does not fit the
// default table's 1,310,720-byte slot: a snippet fits the board when it
// names a built-in table with an app slot that holds it (min_spiffs.csv,
// what the examples use; huge_app.csv or no_ota.csv also hold it).
// Clauses:
// - each snippet: every ```ini block with platform espressif32 (Step 1,
//   GitHub, ESP32-C3), at least two of them (Step 1 and the ESP32-C3).
// - holds the same lines: effective CORE_DEBUG_LEVEL >= 3, each snippet;
//   a level only in a # or ; comment does not count.
// - fits the board: board_build.partitions names one of the tables
//   above, each snippet; a table only in a comment does not count.
// - builds: outside the runner (pio run with the snippet and the sketch).
// Cheapest wrong change: fix one snippet only; each is asserted alone,
// with its line on the page.
void test_getting_started_esp32_snippets_keep_lines_and_fit(void) {
    const std::string page = readRepoFile("docs/getting-started.md");
    const std::vector<Snippet> snippets = esp32Snippets(page);
    TEST_ASSERT_GREATER_OR_EQUAL_INT_MESSAGE(
        2, (int)snippets.size(), "the getting-started page lost its Step 1 or ESP32-C3 snippet");
    const std::vector<std::string> fitting = {"min_spiffs.csv", "huge_app.csv", "no_ota.csv"};
    for (const Snippet& s : snippets) {
        const Section env = esp32Env(s.text);
        const std::string where = std::string("the getting-started ESP32 snippet at line ") +
                                  std::to_string(s.line);
        const int level = effectiveDebugLevel(env);
        TEST_ASSERT_GREATER_OR_EQUAL_INT_MESSAGE(
            3, level,
            (where + " compiles the information and warning lines out (CORE_DEBUG_LEVEL " +
             std::to_string(level) + ")").c_str());
        const std::string table =
            env.count("board_build.partitions") ? trim(env.at("board_build.partitions")) : "";
        bool fits = false;
        for (const std::string& f : fitting) {
            if (table == f) fits = true;
        }
        TEST_ASSERT_TRUE_MESSAGE(
            fits,
            (where + " names no partition table the page's sketch fits (board_build.partitions = '" +
             table + "')").c_str());
    }
}

// The page's blocks of consecutive non-blank lines.
static std::vector<std::string> blocksOf(const std::string& text) {
    std::vector<std::string> out;
    std::string cur;
    for (const std::string& line : linesOf(text)) {
        if (trim(line).empty()) {
            if (!cur.empty()) out.push_back(cur);
            cur.clear();
        } else {
            cur += line + "\n";
        }
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

// Given a reader who also installed another ESP32 platform,
// When they follow the advice to delete the framework's folder,
// Then the page tells them how to find the folder of 8.0.0: with two
// platforms installed, 8.0.0's framework sits in
// framework-arduinoespressif32@4.30312.x, and the advice names it.
// Clauses:
// - the advice: the paragraph of README.md and of
//   docs/readme/installation.md that says to delete
//   packages/framework-arduinoespressif32 (asserted present).
// - the folder of 8.0.0: that paragraph, or the one right after it,
//   names framework-arduinoespressif32@4.30312.
// Cheapest wrong change: name the folder elsewhere on the page, away
// from the advice; only the advice's paragraph and the next one count.
void test_framework_folder_advice_names_the_8_0_0_folder(void) {
    for (const char* path : {"README.md", "docs/readme/installation.md"}) {
        const std::vector<std::string> blocks = blocksOf(readRepoFile(path));
        bool advice = false;
        bool named = false;
        for (size_t i = 0; i < blocks.size(); ++i) {
            if (!has(blocks[i], "packages/framework-arduinoespressif32")) continue;
            advice = true;
            if (has(blocks[i], "framework-arduinoespressif32@4.30312")) named = true;
            if (i + 1 < blocks.size() && has(blocks[i + 1], "framework-arduinoespressif32@4.30312")) named = true;
        }
        TEST_ASSERT_TRUE_MESSAGE(advice, (std::string(path) +
                                          " no longer advises deleting packages/framework-arduinoespressif32").c_str());
        TEST_ASSERT_TRUE_MESSAGE(named, (std::string(path) +
                                         ": the advice to delete the framework's folder does not name 8.0.0's "
                                         "framework-arduinoespressif32@4.30312.x folder").c_str());
    }
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_readme_esp32_snippets_keep_info_and_warning_lines);
    RUN_TEST(test_getting_started_esp32_snippets_keep_lines_and_fit);
    RUN_TEST(test_framework_folder_advice_names_the_8_0_0_folder);
    return UNITY_END();
}

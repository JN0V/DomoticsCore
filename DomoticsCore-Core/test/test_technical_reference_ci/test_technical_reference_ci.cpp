// The technical reference's Build System & CI section describes only what
// runs: each workflow its CI/CD table names is a file of the repository, no
// step of its "Release process" list says that a workflow publishes the
// Arduino copy, and the page still names the script that builds that copy by
// hand. The page is found from the working directory or from this file's path.
#include <unity.h>
#include <algorithm>
#include <cctype>
#include <fstream>
#include <string>
#include <vector>

static const char* REFERENCE_PAGE = "docs/technical-reference.md";

void setUp(void) {}
void tearDown(void) {}

// The repository's root, as a prefix: the first directory, from the working
// directory up, then from this source file up, that holds the reference page.
static bool findRepoRoot(std::string& root) {
    std::vector<std::string> bases = {"", "../", "../../", "../../../", "../../../../"};
    std::string here = __FILE__;
    for (size_t cut = here.rfind('/'); cut != std::string::npos && cut > 0; cut = here.rfind('/', cut - 1)) {
        bases.push_back(here.substr(0, cut + 1));
    }
    for (const std::string& base : bases) {
        std::ifstream in(base + REFERENCE_PAGE);
        if (in.good()) { root = base; return true; }
    }
    return false;
}

static std::vector<std::string> readPage(const std::string& root) {
    std::vector<std::string> lines;
    std::ifstream in(root + REFERENCE_PAGE);
    std::string line;
    while (std::getline(in, line)) lines.push_back(line);
    return lines;
}

static std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    return s;
}

static bool has(const std::string& s, const char* word) { return s.find(word) != std::string::npos; }

// The lines of one markdown section: from its heading to the next heading or rule.
static std::vector<std::string> section(const std::vector<std::string>& lines, const char* heading) {
    std::vector<std::string> out;
    bool inside = false;
    for (const std::string& l : lines) {
        if (!inside) { if (l.rfind(heading, 0) == 0) inside = true; continue; }
        if (l.rfind("#", 0) == 0 || l.rfind("---", 0) == 0) break;
        out.push_back(l);
    }
    return out;
}

// The cells of one table row, trimmed, backticks removed.
static std::vector<std::string> cells(const std::string& row) {
    std::vector<std::string> out;
    std::string cur;
    for (size_t i = 1; i < row.size(); ++i) {
        if (row[i] == '|') {
            const size_t a = cur.find_first_not_of(" \t");
            const size_t b = cur.find_last_not_of(" \t");
            out.push_back(a == std::string::npos ? "" : cur.substr(a, b - a + 1));
            cur.clear();
        } else if (row[i] != '`') {
            cur += row[i];
        }
    }
    return out;
}

// Workflows named
// Given the CI/CD table of docs/technical-reference.md,
// When each workflow it names is looked for,
// Then it exists in the repository, under .github/workflows/.
// Clauses:
//  - the table read is the CI/CD one: its rows (lines starting with "|") are
//    taken from the "### CI/CD" section only, and at least one workflow name
//    must be found (else the check is vacuous);
//  - each workflow it names: every `*.yml` name in any cell of any row, with
//    or without backticks, the first cell or a Purpose cell alike;
//  - exists in the repository: the file .github/workflows/<name> opens.
// Cheapest wrong change: dropping the backticks of the row, or moving the
// name into another row's Purpose cell, still fails, since every `.yml`
// token of the table is looked for; deleting the row, or adding the
// workflow later, are both allowed and pass.
void test_each_workflow_the_ci_table_names_exists(void) {
    std::string root;
    TEST_ASSERT_TRUE_MESSAGE(findRepoRoot(root), "docs/technical-reference.md was not found");
    const std::vector<std::string> ci = section(readPage(root), "### CI/CD");
    std::vector<std::string> names;
    for (const std::string& l : ci) {
        if (l.rfind("|", 0) != 0) continue;
        for (size_t at = l.find(".yml"); at != std::string::npos; at = l.find(".yml", at + 4)) {
            size_t start = at;
            while (start > 0) {
                const unsigned char c = (unsigned char)l[start - 1];
                if (std::isalnum(c) || c == '-' || c == '_' || c == '.') --start; else break;
            }
            if (start < at) names.push_back(l.substr(start, at + 4 - start));
        }
    }
    TEST_ASSERT_TRUE_MESSAGE(!names.empty(), "the CI/CD table of the technical reference names no workflow");
    for (const std::string& name : names) {
        std::ifstream wf(root + ".github/workflows/" + name);
        const std::string msg = "the CI/CD table names `" + name + "`, but .github/workflows/" + name +
                                " does not exist";
        TEST_ASSERT_TRUE_MESSAGE(wf.good(), msg.c_str());
    }
}

// Release steps
// Given the "Release process" list of docs/technical-reference.md,
// When a maintainer follows it,
// Then no step says the Arduino copy is published by a workflow.
// Clauses:
//  - the list read is the "Release process" one: its numbered steps, from
//    "**Release process:**" to the end of the section, and at least one step;
//  - no step: every step is checked;
//  - says the Arduino copy is put out by a workflow: a step that speaks of the
//    Arduino copy and says "workflow", names a `.yml`, or uses a verb that puts
//    the copy out (publish, release, attach, commit, upload, push);
//  - allowed outcomes: removing the step, or a step saying the copy is not
//    (yet) published, or that its workflow is planned, both pass.
// Cheapest wrong change: removing only the file name of step 5, or saying
// "releases" or "commits ... and attaches" in place of "publishes", still fails.
void test_no_release_step_says_a_workflow_publishes_the_arduino_copy(void) {
    std::string root;
    TEST_ASSERT_TRUE_MESSAGE(findRepoRoot(root), "docs/technical-reference.md was not found");
    const std::vector<std::string> page = readPage(root);
    std::vector<std::string> steps;
    bool inside = false;
    for (const std::string& l : page) {
        if (!inside) { if (l.find("**Release process:**") != std::string::npos) inside = true; continue; }
        if (l.rfind("#", 0) == 0 || l.rfind("---", 0) == 0) break;
        if (!l.empty() && std::isdigit((unsigned char)l[0])) steps.push_back(l);
    }
    TEST_ASSERT_TRUE_MESSAGE(!steps.empty(), "the technical reference has no Release process list");
    for (const std::string& step : steps) {
        const std::string s = " " + lower(step) + " ";
        if (!has(s, "arduino")) continue;
        const bool negated = has(s, " not ") || has(s, "n't ") || has(s, " no ") || has(s, "planned") ||
                             has(s, " yet");
        if (negated) continue;
        const bool byWorkflow = has(s, "workflow") || has(s, ".yml") || has(s, "publish") ||
                                has(s, "release") || has(s, "attach") || has(s, "commit") ||
                                has(s, "upload") || has(s, "push");
        const std::string msg = "a Release process step says a workflow puts out the Arduino copy: " + step;
        TEST_ASSERT_FALSE_MESSAGE(byWorkflow, msg.c_str());
    }
}

// What exists stays
// Given tools/make_arduino_library.py,
// When a maintainer looks for how to build the Arduino copy,
// Then the page still says how to run it by hand: its Build Scripts table
//      keeps the row of `tools/make_arduino_library.py`, whose Purpose says
//      it builds the Arduino copy.
// Clauses:
//  - Given the script: tools/make_arduino_library.py opens in the repository;
//  - the page still says it: a body row of the "### Build Scripts" table has
//    `tools/make_arduino_library.py` as its script, not a mention elsewhere;
//  - how to build the Arduino copy: that same row's Purpose cell (its last)
//    says it builds ("build") the Arduino copy ("arduino").
// Kept as today: a guard, green on the base, red if the fix drops the row
// or strips what it builds from its Purpose.
void test_build_scripts_table_still_names_make_arduino_library(void) {
    std::string root;
    TEST_ASSERT_TRUE_MESSAGE(findRepoRoot(root), "docs/technical-reference.md was not found");
    std::ifstream script(root + "tools/make_arduino_library.py");
    TEST_ASSERT_TRUE_MESSAGE(script.good(), "tools/make_arduino_library.py was not found");
    std::string purpose;
    bool named = false;
    for (const std::string& l : section(readPage(root), "### Build Scripts")) {
        if (l.rfind("|", 0) != 0) continue;
        const std::vector<std::string> row = cells(l);
        if (row.size() >= 2 && row[0] == "tools/make_arduino_library.py") {
            named = true;
            purpose = lower(row.back());
        }
    }
    TEST_ASSERT_TRUE_MESSAGE(named,
        "the Build Scripts table of the technical reference no longer has the row of "
        "tools/make_arduino_library.py, the way to build the Arduino copy by hand");
    TEST_ASSERT_TRUE_MESSAGE(has(purpose, "build") && has(purpose, "arduino"),
        "the Build Scripts row of tools/make_arduino_library.py no longer says it builds the Arduino copy");
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_each_workflow_the_ci_table_names_exists);
    RUN_TEST(test_no_release_step_says_a_workflow_publishes_the_arduino_copy);
    RUN_TEST(test_build_scripts_table_still_names_make_arduino_library);
    return UNITY_END();
}

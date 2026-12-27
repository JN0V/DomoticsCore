#include <unity.h>

#include <sys/stat.h>

#include <cctype>
#include <fstream>
#include <set>
#include <sstream>
#include <string>

void setUp(void) {}
void tearDown(void) {}

namespace {

// The suite runs from its component's directory, one level under the repository root.
// Find the root by the CHANGELOG, whichever directory the runner starts the program in.
bool findRoot(std::string& prefix, std::string& text) {
    const char* candidates[] = {"", "../", "../../", "../../../"};
    for (const char* c : candidates) {
        std::ifstream in(std::string(c) + "CHANGELOG.md", std::ios::binary);
        if (!in) continue;
        std::ostringstream buf;
        buf << in.rdbuf();
        prefix = c;
        text = buf.str();
        return true;
    }
    return false;
}

bool isPathChar(char ch) {
    return std::isalnum(static_cast<unsigned char>(ch)) || ch == '_' || ch == '.' || ch == '/' || ch == '-';
}

// Every path the text names under docs/, as written (a trailing sentence dot dropped).
std::set<std::string> docsPaths(const std::string& text) {
    std::set<std::string> paths;
    const std::string needle = "docs/";
    size_t pos = 0;
    while ((pos = text.find(needle, pos)) != std::string::npos) {
        const bool startsPath = pos == 0 || !isPathChar(text[pos - 1]);
        size_t end = pos;
        while (end < text.size() && isPathChar(text[end])) ++end;
        if (startsPath) {
            std::string path = text.substr(pos, end - pos);
            while (!path.empty() && path.back() == '.') path.pop_back();
            paths.insert(path);
        }
        pos = end > pos ? end : pos + 1;
    }
    return paths;
}

bool exists(const std::string& path) {
    struct stat st;
    return stat(path.c_str(), &st) == 0;
}

}  // namespace

// Given the CHANGELOG, When I follow each path it names under docs/,
// Then every one exists.
void test_every_docs_path_the_changelog_names_exists(void) {
    std::string prefix, text;
    TEST_ASSERT_TRUE_MESSAGE(findRoot(prefix, text), "CHANGELOG.md was not found from the test's directory");

    const std::set<std::string> paths = docsPaths(text);
    TEST_ASSERT_TRUE_MESSAGE(!paths.empty(), "the CHANGELOG names no path under docs/");

    std::string missing;
    for (const std::string& p : paths) {
        if (!exists(prefix + p)) missing += " " + p;
    }
    const std::string message = "the CHANGELOG names paths under docs/ that do not exist:" + missing;
    TEST_ASSERT_TRUE_MESSAGE(missing.empty(), message.c_str());
}

// The missing paths of a sample text, computed exactly as the CHANGELOG test above does:
// docsPaths(text), then each one not found under the repository root.
static std::string missingNamed(const std::string& prefix, const std::string& text) {
    std::string missing;
    for (const std::string& p : docsPaths(text)) {
        if (!exists(prefix + p)) missing += " " + p;
    }
    return missing;
}

// A title is not a pointer.
// Given a CHANGELOG entry made from a merged change's title, as the release writes it,
//   ending with links to its request and commit,
// When it names a path under docs/ that does not exist (docs/no-such-legacy-folder/),
// Then the check reports no missing path: the test passes.
// Clauses:
//   - the entry is a merged title line (bullet, title, request link, commit link): the sample text.
//   - the path it names really does not exist: asserted before the check.
//   - the check reports nothing missing for it: the missing list is empty.
// The check is docsPaths, the one the CHANGELOG test above calls, followed by the same loop.
// Cheapest wrong changes: dropping every missing path, skipping `* ` lines, keeping only paths
//   in backticks, dropping folders, skipping lines that say "remove": the pointer test below
//   holds a `* ` line, without backticks, naming the same folder and saying "removed", and
//   differing from this one only by having no request and commit links.
void test_a_merged_change_title_naming_a_missing_docs_path_passes(void) {
    std::string prefix, changelog;
    TEST_ASSERT_TRUE_MESSAGE(findRoot(prefix, changelog), "CHANGELOG.md was not found from the test's directory");
    TEST_ASSERT_FALSE_MESSAGE(exists(prefix + "docs/no-such-legacy-folder"),
                              "the sample's gone folder exists in the repository");

    const std::string text =
        "## [2.9.0](https://github.com/JN0V/DomoticsCore/compare/v2.8.0...v2.9.0) (2026-12-01)\n"
        "\n"
        "### Documentation\n"
        "\n"
        "* remove docs/no-such-legacy-folder/ now that its pages moved "
        "([#412](https://github.com/JN0V/DomoticsCore/issues/412)) "
        "([1a2b3c4](https://github.com/JN0V/DomoticsCore/commit/1a2b3c4d5e6f708192a3b4c5d6e7f8091a2b3c4d))\n";

    const std::string named = missingNamed(prefix, text);
    const std::string message = "a merged change's title was read as a pointer to:" + named;
    TEST_ASSERT_TRUE_MESSAGE(named.empty(), message.c_str());
}

// A pointer is still checked.
// Given a sentence written by hand in the CHANGELOG that sends the reader to a page under docs/
//   that does not exist,
// When the check runs,
// Then it fails and names that path.
// Two hand-written samples, each checked alone:
//   - a `- ` prose line pointing in backticks to docs/guides/no-such-page.md;
//   - a `* ` line, no backticks, pointing to the folder docs/no-such-legacy-folder/ and saying
//     "removed": the title sample's bullet, path kind and word, without its request and commit
//     links, so only the closing links tell a title from a pointer.
// Clauses:
//   - the sentence is hand-written, not a merged title line: no request or commit links.
//   - the page really does not exist: asserted before the check.
//   - the check fails, naming that path exactly: the missing list is that one path.
void test_a_hand_written_pointer_to_a_missing_docs_page_fails_naming_it(void) {
    std::string prefix, changelog;
    TEST_ASSERT_TRUE_MESSAGE(findRoot(prefix, changelog), "CHANGELOG.md was not found from the test's directory");
    TEST_ASSERT_FALSE_MESSAGE(exists(prefix + "docs/guides/no-such-page.md"),
                              "the sample's missing page exists in the repository");
    TEST_ASSERT_FALSE_MESSAGE(exists(prefix + "docs/no-such-legacy-folder"),
                              "the sample's missing folder exists in the repository");

    const std::string prose =
        "### Changed\n"
        "\n"
        "- The pairing flow is described step by step in `docs/guides/no-such-page.md`; read it\n"
        "  before upgrading.\n";
    TEST_ASSERT_EQUAL_STRING_MESSAGE(" docs/guides/no-such-page.md", missingNamed(prefix, prose).c_str(),
                                     "the hand-written pointer in backticks was not reported by its path");

    const std::string starLine =
        "### Documentation\n"
        "\n"
        "* the removed setup notes now live in docs/no-such-legacy-folder/ read them before upgrading\n";
    TEST_ASSERT_EQUAL_STRING_MESSAGE(" docs/no-such-legacy-folder/", missingNamed(prefix, starLine).c_str(),
                                     "the hand-written `* ` pointer to a folder was not reported by its path");
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_every_docs_path_the_changelog_names_exists);
    RUN_TEST(test_a_merged_change_title_naming_a_missing_docs_path_passes);
    RUN_TEST(test_a_hand_written_pointer_to_a_missing_docs_page_fails_naming_it);
    return UNITY_END();
}

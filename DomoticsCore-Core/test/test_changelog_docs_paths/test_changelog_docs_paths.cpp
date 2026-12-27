#include <unity.h>

#include <sys/stat.h>

#include <fstream>
#include <sstream>
#include <string>

#include "../test_changelog_docs_links/changelog_docs_paths.h"

using changelog_docs::docsPaths;

void setUp(void) {}
void tearDown(void) {}

namespace {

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

bool exists(const std::string& path) {
    struct stat st;
    return stat(path.c_str(), &st) == 0;
}

std::string missingNamed(const std::string& prefix, const std::string& text) {
    std::string missing;
    for (const std::string& p : docsPaths(text)) {
        if (!exists(prefix + p)) missing += " " + p;
    }
    return missing;
}

}  // namespace

// The title of #309 as the release request #367 writes it: not a pointer.
void test_the_title_of_309_is_not_a_pointer(void) {
    std::string prefix, changelog;
    TEST_ASSERT_TRUE(findRoot(prefix, changelog));
    TEST_ASSERT_FALSE(exists(prefix + "docs/migration"));
    const std::string text =
        "### Bug Fixes\n"
        "\n"
        "* CHANGELOG references nonexistent docs/migration/ "
        "([#309](https://github.com/JN0V/DomoticsCore/issues/309)) "
        "([91e7d88](https://github.com/JN0V/DomoticsCore/commit/91e7d88f96b2f7aa098a8e77fe6f06a076886bdf))\n";
    TEST_ASSERT_EQUAL_STRING("", missingNamed(prefix, text).c_str());
}

// A title the release writes with its commit link alone is not a pointer either.
void test_a_title_with_its_commit_link_alone_is_not_a_pointer(void) {
    std::string prefix, changelog;
    TEST_ASSERT_TRUE(findRoot(prefix, changelog));
    const std::string text =
        "* **core:** drop docs/migration/ "
        "([5a2ea81](https://github.com/JN0V/DomoticsCore/commit/5a2ea815117522243c014c8fb2570cf624d37e76))\r\n";
    TEST_ASSERT_EQUAL_STRING("", missingNamed(prefix, text).c_str());
}

// A hand-written line with a request link but no commit link is still read.
void test_a_line_with_a_request_link_only_is_still_checked(void) {
    std::string prefix, changelog;
    TEST_ASSERT_TRUE(findRoot(prefix, changelog));
    const std::string text =
        "- read docs/migration/ first ([#309](https://github.com/JN0V/DomoticsCore/issues/309))\n";
    TEST_ASSERT_EQUAL_STRING(" docs/migration/", missingNamed(prefix, text).c_str());
}

// A pointer on the line before or after a title is still read.
void test_a_pointer_beside_a_title_is_still_checked(void) {
    std::string prefix, changelog;
    TEST_ASSERT_TRUE(findRoot(prefix, changelog));
    const std::string text =
        "- see `docs/guides/no-such-page.md`\n"
        "* remove docs/migration/ "
        "([#309](https://github.com/JN0V/DomoticsCore/issues/309)) "
        "([91e7d88](https://github.com/JN0V/DomoticsCore/commit/91e7d88f96b2f7aa098a8e77fe6f06a076886bdf))\n"
        "- and docs/no-such-folder/.";
    TEST_ASSERT_EQUAL_STRING(" docs/guides/no-such-page.md docs/no-such-folder/",
                             missingNamed(prefix, text).c_str());
}

// The CHANGELOG itself still names paths, and they all exist.
void test_the_changelog_paths_all_exist(void) {
    std::string prefix, changelog;
    TEST_ASSERT_TRUE(findRoot(prefix, changelog));
    TEST_ASSERT_FALSE(docsPaths(changelog).empty());
    const std::string missing = missingNamed(prefix, changelog);
    TEST_ASSERT_EQUAL_STRING("", missing.c_str());
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_the_title_of_309_is_not_a_pointer);
    RUN_TEST(test_a_title_with_its_commit_link_alone_is_not_a_pointer);
    RUN_TEST(test_a_line_with_a_request_link_only_is_still_checked);
    RUN_TEST(test_a_pointer_beside_a_title_is_still_checked);
    RUN_TEST(test_the_changelog_paths_all_exist);
    return UNITY_END();
}

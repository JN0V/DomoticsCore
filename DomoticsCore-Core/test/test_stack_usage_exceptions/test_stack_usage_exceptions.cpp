// tools/check_stack_usage.py reads the .su files an ESP8266 build writes
// with -fstack-usage and warns on any frame over its limit. A function
// known to run before the components start may stay over that limit: the
// script keeps a list of named exceptions, each with its reason, prints no
// warning for them and names each one with its reason in its result.
// The test runs the script on a sample .su file, as CI runs it on a build.
#include <unity.h>
#include <sys/stat.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

void setUp(void) {}
void tearDown(void) {}

static bool isDirectory(const std::string& path) {
    struct stat st;
    return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

static bool isRegularFile(const std::string& path) {
    struct stat st;
    return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

// The repository's root, found from the project directory (pio test runs
// there) or from this file's own location.
static std::string repoRoot() {
    std::string here = __FILE__;
    std::string fromFile = here.substr(0, here.find_last_of('/') == std::string::npos ? 0 : here.find_last_of('/'));
    const std::vector<std::string> candidates = {
        "..",
        fromFile + "/../../..",
    };
    for (const std::string& c : candidates) {
        if (isDirectory(c + "/DomoticsCore-Core") && isRegularFile(c + "/library.json")) return c;
    }
    return "";
}

static std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    return s;
}

// Scenario "Named exception":
// Given logPromotedRecord at 1168 B in a DomoticsCore source's .su file,
//   beside other DomoticsCore frames that are no exception: one of 2048 B
//   and one of 1025 B, just over the 1024 B limit,
// When tools/check_stack_usage.py reads that build folder with its default
//   1024 B limit,
// Then no warning line names logPromotedRecord, and the result names it as
//   an exception whose reason says it returns before components start.
//
// Clauses and the check that fails when a change gets one wrong:
//  - Given 1168 B, over the limit: the sample line holds 1168, the default
//    limit is used (no --limit given), so only the list can silence it.
//  - the default limit stays 1024 B: Near::frame at 1025 B, under 1168 B,
//    must get its own warning, so raising the limit past 1168 B to silence
//    logPromotedRecord fails.
//  - Given a DomoticsCore source: the path DomoticsCore-Core/src/x.cpp is on
//    the script's default boot path.
//  - no warning for the listed function: no line starting "warning:"
//    holds logPromotedRecord.
//  - the exception named: a line, not a warning, holds logPromotedRecord.
//  - with its reason: that same line says it returns before components
//    start (return, before, component, start, any case).
//  - only the listed one is spared: Big::frame at 2048 B still gets its
//    warning line, so silencing every warning does not pass.
//  - the script still only warns: exit status 0.
// Cheapest wrong changes: drop all warnings — fails on Big::frame; raise
// the limit to 1200 — fails on Near::frame; print the name alone — fails
// on the reason.
void test_listed_exception_gets_no_warning_and_is_named_with_its_reason(void) {
    const std::string root = repoRoot();
    TEST_ASSERT_FALSE_MESSAGE(root.empty(), "the repository root was not found");
    TEST_ASSERT_TRUE_MESSAGE(isRegularFile(root + "/tools/check_stack_usage.py"),
                             "tools/check_stack_usage.py does not exist");

    char tmpl[] = "/tmp/domotics_stack_usage_XXXXXX";
    char* made = mkdtemp(tmpl);
    TEST_ASSERT_NOT_NULL_MESSAGE(made, "no temporary folder for the sample build");
    const std::string tmp = made;
    const std::string build = tmp + "/build";
    const std::string mk = "mkdir -p '" + build + "'";
    std::system(mk.c_str());
    {
        std::ofstream su(build + "/x.su");
        su << "DomoticsCore-Core/src/x.cpp:1:1:logPromotedRecord\t1168\tstatic\n";
        su << "DomoticsCore-Core/src/y.cpp:2:3:Big::frame\t2048\tstatic\n";
        su << "DomoticsCore-Core/src/z.cpp:4:5:Near::frame\t1025\tstatic\n";
    }

    const std::string log = tmp + "/check.log";
    const std::string run = "cd '" + root + "' && python3 tools/check_stack_usage.py '" + build + "' > '" +
                            log + "' 2>&1";
    const int status = std::system(run.c_str());

    std::vector<std::string> lines;
    {
        std::ifstream in(log);
        std::string line;
        while (std::getline(in, line)) lines.push_back(line);
    }
    const std::string cleanup = "rm -rf '" + tmp + "'";
    std::system(cleanup.c_str());

    std::string warnedException;
    bool exceptionNamedWithReason = false;
    bool otherWarned = false;
    bool nearWarned = false;
    std::string all;
    for (const std::string& line : lines) {
        all += line + "\n";
        const bool warning = line.rfind("warning:", 0) == 0;
        const bool names = line.find("logPromotedRecord") != std::string::npos;
        if (warning && names) warnedException = line;
        if (warning && line.find("Big::frame") != std::string::npos) otherWarned = true;
        if (warning && line.find("Near::frame") != std::string::npos) nearWarned = true;
        if (!warning && names) {
            const std::string l = lower(line);
            if (l.find("return") != std::string::npos && l.find("before") != std::string::npos &&
                l.find("component") != std::string::npos && l.find("start") != std::string::npos) {
                exceptionNamedWithReason = true;
            }
        }
    }

    TEST_ASSERT_EQUAL_STRING_MESSAGE("", warnedException.c_str(),
                                     "the listed exception logPromotedRecord still gets a warning line");
    TEST_ASSERT_TRUE_MESSAGE(exceptionNamedWithReason,
                             ("the result does not name logPromotedRecord with its reason, that it returns "
                              "before components start; output was:\n" + all).c_str());
    TEST_ASSERT_TRUE_MESSAGE(otherWarned,
                             ("Big::frame at 2048 B, no exception, lost its warning; output was:\n" + all).c_str());
    TEST_ASSERT_TRUE_MESSAGE(nearWarned,
                             ("Near::frame at 1025 B, no exception and over the 1024 B default limit, lost its "
                              "warning; output was:\n" + all).c_str());
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, status, "tools/check_stack_usage.py exited non-zero");
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_listed_exception_gets_no_warning_and_is_named_with_its_reason);
    return UNITY_END();
}

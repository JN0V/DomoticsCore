// Build leftovers: the local CI script's isolated-test step and the native
// manifests' header search flags.
//
// Both tests work on the real tree. The first runs tools/local_ci.sh from
// the repository's root. Stand-in `pio` and `python3` commands go first on
// the PATH. They do nothing and succeed, so no step builds anything. The
// second lists every tracked platformio.ini with an [env:native] section,
// the way CI finds its native projects, and searches each one for the flag.
#include <unity.h>

#include <cstdio>
#include <string>

void setUp(void) {}
void tearDown(void) {}

// Runs a shell script, given the repository's root in "$d", and returns
// everything it printed.
static std::string runFromRoot(const char* body) {
    const std::string hint = std::string(__FILE__);
    const std::size_t slash = hint.find_last_of('/');
    const std::string hintDir = slash == std::string::npos ? std::string(".") : hint.substr(0, slash);
    std::string script =
        "d=\"$PWD\"\n"
        "while [ ! -f \"$d/tools/local_ci.sh\" ] && [ \"$d\" != \"/\" ] && [ \"$d\" != \".\" ]; do d=$(dirname \"$d\"); done\n"
        "if [ ! -f \"$d/tools/local_ci.sh\" ]; then\n"
        "  d=\"" + hintDir + "\"\n"
        "  while [ ! -f \"$d/tools/local_ci.sh\" ] && [ \"$d\" != \"/\" ] && [ \"$d\" != \".\" ]; do d=$(dirname \"$d\"); done\n"
        "fi\n"
        "export GIT_CONFIG_GLOBAL=/dev/null\n";
    script += body;

    std::string out;
    FILE* pipe = popen(script.c_str(), "r");
    if (!pipe) return out;
    char buf[512];
    while (fgets(buf, sizeof(buf), pipe)) out += buf;
    pclose(pipe);
    return out;
}

// Returns the lines step 2 printed: from the line starting "2. " up to,
// not including, the line holding "Checking file sizes" (step 3's
// header). When the step is gone, so that the "2. " line is the file-size
// header itself or no "2. " line comes before it, the block is empty.
static std::string stepTwoBlock(const std::string& out) {
    std::string block;
    bool inStep = false;
    std::size_t pos = 0;
    while (pos < out.size()) {
        std::size_t end = out.find('\n', pos);
        if (end == std::string::npos) end = out.size();
        const std::string line = out.substr(pos, end - pos);
        pos = end + 1;
        if (line.find("Checking file sizes") != std::string::npos) break;
        if (line.rfind("2. ", 0) == 0) inStep = true;
        if (inStep) block += line + "\n";
    }
    return block;
}

// Scenario "Dead glob gone":
// Given tools/local_ci.sh as the change leaves it,
// When I run it from the repository's root,
// Then step 2 either runs tests that exist or no longer prints
// "No isolated tests found".
//
// Clauses:
// - step 2 no longer warns that it found nothing: the block it printed,
//   cut between the line starting "2. " and step 3's "Checking file
//   sizes" header, holds no "⚠" line. A reworded warning fails here.
//   Both allowed outcomes pass: a step that is gone prints no block, and
//   a step that runs real tests prints ✓/✗ lines, not a ⚠.
// - the exact warning "No isolated tests found" is printed nowhere.
// - the script really ran past step 2: its banner and the step-3 header
//   are both checked. Without them, a missing warning would prove nothing.
// - Given: the real script runs in the real tree. Only `pio` and
//   `python3` are stand-ins, so whatever step 2 now finds is real.
// Cheapest wrong change: none found. Rewording the warning while the
// loop still matches nothing leaves a ⚠ line in the step-2 block.
void test_local_ci_step_two_no_longer_warns_that_no_isolated_tests_are_found(void) {
    const std::string out = runFromRoot(
        "t=$(mktemp -d)\n"
        "printf '#!/bin/sh\\nexit 0\\n' > \"$t/python3\"\n"
        "printf '#!/bin/sh\\nexit 0\\n' > \"$t/pio\"\n"
        "chmod +x \"$t/python3\" \"$t/pio\"\n"
        "( cd \"$d\" && PATH=\"$t:$PATH\" bash tools/local_ci.sh 2>&1 )\n"
        "echo \"EXIT:$?\"\n"
        "rm -rf \"$t\"\n");

    const std::string step2 = stepTwoBlock(out);
    TEST_ASSERT_TRUE_MESSAGE(step2.find("\xE2\x9A\xA0") == std::string::npos, out.c_str());
    TEST_ASSERT_TRUE_MESSAGE(out.find("No isolated tests found") == std::string::npos, out.c_str());
    TEST_ASSERT_TRUE_MESSAGE(out.find("=== DomoticsCore Local CI ===") != std::string::npos, out.c_str());
    TEST_ASSERT_TRUE_MESSAGE(out.find("Checking file sizes") != std::string::npos, out.c_str());
}

// Scenario "No stale flag left":
// Given the change is done,
// When I search the native manifests (every tracked platformio.ini that
// holds [env:native], as CI finds them) for "-I../DomoticsCore-",
// Then nothing is found.
//
// Clauses:
// - no manifest has a line containing "-I../DomoticsCore-": the first
//   assertion. Each match is printed with its file and line.
// - every native manifest is searched, and the twelve components are
//   among them: the scan count is at least 12, and
//   DomoticsCore-Core/platformio.ini and DomoticsCore-System/platformio.ini
//   were both scanned. This stops an empty scan from passing.
// Cheapest wrong change: moving the flags to another file that the build
// reads, such as an extra_configs file. That is outside what the scenario
// searches. The suite's builds check that the headers still resolve.
void test_no_native_manifest_carries_a_relative_component_include_flag(void) {
    const std::string out = runFromRoot(
        "cd \"$d\" || exit 1\n"
        "for ini in $(git ls-files '*platformio.ini'); do\n"
        "  grep -q '^\\[env:native\\]' \"$ini\" || continue\n"
        "  echo \"SCANNED:$ini\"\n"
        "  grep -n -F -e '-I../DomoticsCore-' \"$ini\" | sed \"s#^#MATCH:$ini:#\"\n"
        "done\n");

    TEST_ASSERT_TRUE_MESSAGE(out.find("MATCH:") == std::string::npos, out.c_str());

    int scanned = 0;
    for (std::size_t p = out.find("SCANNED:"); p != std::string::npos; p = out.find("SCANNED:", p + 1)) {
        ++scanned;
    }
    TEST_ASSERT_TRUE_MESSAGE(scanned >= 12, out.c_str());
    TEST_ASSERT_TRUE_MESSAGE(out.find("SCANNED:DomoticsCore-Core/platformio.ini\n") != std::string::npos, out.c_str());
    TEST_ASSERT_TRUE_MESSAGE(out.find("SCANNED:DomoticsCore-System/platformio.ini\n") != std::string::npos, out.c_str());
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_local_ci_step_two_no_longer_warns_that_no_isolated_tests_are_found);
    RUN_TEST(test_no_native_manifest_carries_a_relative_component_include_flag);
    return UNITY_END();
}

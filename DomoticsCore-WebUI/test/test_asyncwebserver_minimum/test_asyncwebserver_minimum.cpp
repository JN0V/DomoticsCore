/**
 * @file test_asyncwebserver_minimum.cpp
 * @brief A build against an ESPAsyncWebServer older than 3.11.2 stops.
 *
 * Two advisories (CVE-2026-54571, fixed in 3.11.1; CVE-2026-62966, fixed in
 * 3.11.2) leave a device that anyone on its network can reboot. The manifests
 * ask for 3.11.2 or later, but a project's own lib_deps pin wins in
 * PlatformIO, so DomoticsCore/WebUI/AsyncWebServerMinimum.h refuses the build.
 *
 * Each case compiles that header with the host compiler against a stand-in
 * <ESPAsyncWebServer.h> giving only the version macros the real library's
 * AsyncWebServerVersion.h gives, and checks whether the compile stops.
 */

#include <unity.h>

#include <DomoticsCore/WebUI/AsyncWebServerMinimum.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <unistd.h>

namespace {

std::string scratch;

/** The guard header, from the component's directory or the repository's root. */
std::string guardIncludeDir() {
    const char* dirs[] = {"include", "DomoticsCore-WebUI/include", "../DomoticsCore-WebUI/include"};
    for (const char* dir : dirs) {
        std::ifstream in(std::string(dir) + "/DomoticsCore/WebUI/AsyncWebServerMinimum.h");
        if (in) return dir;
    }
    return "";
}

/**
 * Compiles a file including the guard, against a stand-in library whose
 * version is the given text of #defines. Returns the compiler's exit status:
 * 0 when the build goes on.
 */
int compileAgainst(const std::string& versionDefines) {
    const std::string include = guardIncludeDir();
    TEST_ASSERT_FALSE_MESSAGE(include.empty(), "AsyncWebServerMinimum.h was not found");
    {
        std::ofstream lib(scratch + "/ESPAsyncWebServer.h");
        lib << "#pragma once\n" << versionDefines;
        std::ofstream src(scratch + "/use.cpp");
        src << "#include <DomoticsCore/WebUI/AsyncWebServerMinimum.h>\nint main() { return 0; }\n";
    }
    const std::string cmd = "c++ -fsyntax-only -I" + scratch + " -I" + include + " " + scratch +
                            "/use.cpp 2>" + scratch + "/err.txt";
    const int status = std::system(cmd.c_str());
    return status;
}

std::string version(int major, int minor, int patch) {
    return "#define ASYNCWEBSERVER_VERSION_MAJOR " + std::to_string(major) +
           "\n#define ASYNCWEBSERVER_VERSION_MINOR " + std::to_string(minor) +
           "\n#define ASYNCWEBSERVER_VERSION_PATCH " + std::to_string(patch) + "\n";
}

bool errorNamesTheMinimum() {
    std::ifstream in(scratch + "/err.txt");
    std::string all((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return all.find("ESPAsyncWebServer 3.11.2 or later") != std::string::npos;
}

}  // namespace

void setUp() {}
void tearDown() {}

// The minimum the header holds is 3.11.2, and the host mock claims it.
void test_minimum_is_3_11_2() {
    TEST_ASSERT_EQUAL_HEX32((3u << 16) | (11u << 8) | 2u, DOMOTICSCORE_ASYNCWEBSERVER_MIN_NUM);
    TEST_ASSERT_EQUAL_HEX32(DOMOTICSCORE_ASYNCWEBSERVER_MIN_NUM,
                            DOMOTICSCORE_ASYNCWEBSERVER_VAL(ASYNCWEBSERVER_VERSION_MAJOR,
                                                            ASYNCWEBSERVER_VERSION_MINOR,
                                                            ASYNCWEBSERVER_VERSION_PATCH));
}

// Given a project that pins ESPAsyncWebServer 3.11.1, When it builds, Then the
// build stops and names the minimum.
void test_3_11_1_is_refused() {
    TEST_ASSERT_NOT_EQUAL(0, compileAgainst(version(3, 11, 1)));
    TEST_ASSERT_TRUE_MESSAGE(errorNamesTheMinimum(), "the error does not name 3.11.2");
}

// 3.8.0, which the manifests accepted until now, is refused too.
void test_3_8_0_is_refused() {
    TEST_ASSERT_NOT_EQUAL(0, compileAgainst(version(3, 8, 0)));
    TEST_ASSERT_TRUE(errorNamesTheMinimum());
}

// A version older than the version macros gives none of them: refused.
void test_version_without_macros_is_refused() {
    TEST_ASSERT_NOT_EQUAL(0, compileAgainst(""));
    TEST_ASSERT_TRUE(errorNamesTheMinimum());
}

// 3.11.2 and every later version build.
void test_3_11_2_and_later_build() {
    TEST_ASSERT_EQUAL(0, compileAgainst(version(3, 11, 2)));
    TEST_ASSERT_EQUAL(0, compileAgainst(version(3, 12, 1)));
    TEST_ASSERT_EQUAL(0, compileAgainst(version(4, 0, 0)));
}

int main(int, char**) {
    char tmpl[] = "/tmp/asyncwebserver_minimum_XXXXXX";
    const char* tmpdir = std::getenv("TMPDIR");
    std::string pattern = std::string(tmpdir && *tmpdir ? tmpdir : "/tmp") + "/asyncwebserver_minimum_XXXXXX";
    std::string buf = pattern;
    char* made = mkdtemp(&buf[0]);
    scratch = made ? made : mkdtemp(tmpl);

    UNITY_BEGIN();
    RUN_TEST(test_minimum_is_3_11_2);
    RUN_TEST(test_3_11_1_is_refused);
    RUN_TEST(test_3_8_0_is_refused);
    RUN_TEST(test_version_without_macros_is_refused);
    RUN_TEST(test_3_11_2_and_later_build);
    const int failures = UNITY_END();

    std::system(("rm -rf " + scratch).c_str());
    return failures;
}

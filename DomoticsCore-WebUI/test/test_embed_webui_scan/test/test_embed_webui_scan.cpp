/**
 * @file test_embed_webui_scan.cpp
 * @brief embed_webui.py as PlatformIO's library scan runs it, on host projects.
 *
 * The script is a SCons extra script: it calls Import("env") and Return().
 * A small Python driver, written by this test, gives it an env holding
 * PROJECT_DIR, PROJECT_LIBDEPS_DIR and PIOENV, turns Return() into a clean
 * stop, and leaves __file__ undefined as SCons does. Any exception the
 * script raises ends python3 with a non-zero status and its message on the
 * output this test reads.
 */

#include <unity.h>

#include <unistd.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <system_error>

namespace fs = std::filesystem;

namespace {

const char* const SCRIPT = "DomoticsCore-WebUI/embed_webui.py";

const char* const DRIVER = R"PY(import sys

class _Return(Exception):
    pass

class Env(dict):
    def Append(self, **kw):
        for k, v in kw.items():
            self.setdefault(k, []).extend(v)

script, project_dir, libdeps_dir = sys.argv[1], sys.argv[2], sys.argv[3]
env = Env(PROJECT_DIR=project_dir, PROJECT_LIBDEPS_DIR=libdeps_dir, PIOENV="native")
g = {"__name__": "embed_webui"}

def Import(name):
    g[name] = env

def Return(*args):
    raise _Return()

g["Import"] = Import
g["Return"] = Return
with open(script) as f:
    code = compile(f.read(), "embed_webui.py", "exec")
try:
    exec(code, g)
except _Return:
    pass
)PY";

struct Run {
    int status;
    std::string output;
};

fs::path repoRoot() {
    std::error_code ec;
    fs::path dir = fs::current_path(ec);
    while (!dir.empty()) {
        if (fs::exists(dir / SCRIPT, ec)) return dir;
        if (dir == dir.parent_path()) break;
        dir = dir.parent_path();
    }
    return fs::path();
}

fs::path freshDir(const char* tag) {
    static int counter = 0;
    fs::path dir = fs::temp_directory_path() /
                   ("embed_webui_scan_" + std::to_string(::getpid()) + "_" + std::to_string(counter++) + "_" + tag);
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir);
    return dir;
}

void writeFile(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path);
    out << text;
}

std::string readFile(const fs::path& path) {
    std::ifstream in(path);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

std::string quoted(const fs::path& p) { return "'" + p.string() + "'"; }

/** Runs embed_webui.py on the given project and libdeps directory, as the library scan does. */
Run runScript(const fs::path& work, const fs::path& projectDir, const fs::path& libdepsDir) {
    const fs::path root = repoRoot();
    TEST_ASSERT_FALSE_MESSAGE(root.empty(), "the repository's root was not found from the test's working directory");
    const fs::path driver = work / "driver.py";
    const fs::path log = work / "output.log";
    writeFile(driver, DRIVER);
    const std::string cmd = "cd " + quoted(work) + " && python3 " + quoted(driver) + " " + quoted(root / SCRIPT) +
                            " " + quoted(projectDir) + " " + quoted(libdepsDir) + " > " + quoted(log) + " 2>&1";
    Run run;
    run.status = std::system(cmd.c_str());
    run.output = readFile(log);
    return run;
}

bool has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

}  // namespace

void setUp(void) {}
void tearDown(void) {}

// Unrelated project.
// Given DomoticsCore in a global library directory, where neither the
// project's libdeps nor any folder above the project holds webui_src/,
// and a project whose src folder never includes the WebUI,
// When the library scan runs embed_webui.py for it,
// Then it prints "Skipping WebUI asset embedding: example does not include
// WebUI" and raises no error.
// Clauses:
//  - Given: no webui_src reachable: an empty libdeps directory and a project
//    in a fresh temporary directory, __file__ undefined as under SCons.
//  - Given: src never includes the WebUI: main.cpp includes Arduino.h only.
//  - Then the skip line, whole: the output holds that exact sentence.
//  - Then no error: python3 exits 0, and no "Could not locate WebUI sources."
//    is printed.
// Cheapest wrong change: printing the line but still raising; the exit
// status and the absent error message catch it.
void test_unrelated_project_skips_embedding_without_error(void) {
    const fs::path work = freshDir("unrelated");
    const fs::path project = work / "project";
    const fs::path libdeps = work / "libdeps";
    fs::create_directories(libdeps);
    writeFile(project / "src" / "main.cpp", "#include <Arduino.h>\nvoid setup() {}\nvoid loop() {}\n");

    const Run run = runScript(work, project, libdeps);

    TEST_ASSERT_TRUE_MESSAGE(has(run.output, "Skipping WebUI asset embedding: example does not include WebUI"),
                             run.output.c_str());
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, run.status, run.output.c_str());
    TEST_ASSERT_FALSE_MESSAGE(has(run.output, "Could not locate WebUI sources."), run.output.c_str());
}

// WebUI project, sources missing.
// Given a project whose src includes DomoticsCore/WebUI.h and a package with
// no webui_src/ folder anywhere the script looks,
// When the library scan runs embed_webui.py for it,
// Then it still fails with "Could not locate WebUI sources."
// Clauses:
//  - Given: the project includes DomoticsCore/WebUI.h in src/main.cpp.
//  - Given: no webui_src: empty libdeps, fresh temporary project directory.
//  - Then it fails: python3 exits non-zero.
//  - Then with that message: the output holds "Could not locate WebUI sources."
//  - and it is not skipped: no skip line is printed.
// Cheapest wrong change: skipping every project when sources are missing;
// the non-zero status and the message catch it.
void test_webui_project_without_sources_still_fails(void) {
    const fs::path work = freshDir("missing");
    const fs::path project = work / "project";
    const fs::path libdeps = work / "libdeps";
    fs::create_directories(libdeps);
    writeFile(project / "src" / "main.cpp",
              "#include <DomoticsCore/WebUI.h>\nvoid setup() {}\nvoid loop() {}\n");

    const Run run = runScript(work, project, libdeps);

    TEST_ASSERT_TRUE_MESSAGE(has(run.output, "Could not locate WebUI sources."), run.output.c_str());
    TEST_ASSERT_NOT_EQUAL_MESSAGE(0, run.status, run.output.c_str());
    TEST_ASSERT_FALSE_MESSAGE(has(run.output, "Skipping WebUI asset embedding"), run.output.c_str());
}

// WebUI project, sources present.
// Given the DomoticsCore example WebUIOnly, which includes DomoticsCore/WebUI.h,
// and the WebUI package installed in the project's libdeps with the
// repository's webui_src/ (index.html, style.css, app.js),
// When the library scan runs embed_webui.py for it,
// Then it prints the [WebUI] lines for index.html, style.css and app.js and
// embeds the assets as before: WebUIAssets.h is written into the package
// with the three assets and the combined page.
// Clauses:
//  - Given: PROJECT_DIR is the real example; libdeps/native/DomoticsCore-WebUI
//    holds a copy of the repository's webui_src.
//  - Then the three [WebUI] lines: each "[WebUI] <file>: " is in the output.
//  - Then no error and no skip: exit 0, no skip line.
//  - Then embedded: the generated header defines WEBUI_HTML_GZ, WEBUI_CSS_GZ,
//    WEBUI_JS_GZ and WEBUI_COMBINED_GZ.
// Cheapest wrong change: returning early for every project; the missing
// lines and header catch it.
void test_webui_example_with_sources_embeds_assets(void) {
    const fs::path root = repoRoot();
    TEST_ASSERT_FALSE_MESSAGE(root.empty(), "the repository's root was not found from the test's working directory");
    const fs::path work = freshDir("present");
    const fs::path libdeps = work / "libdeps";
    const fs::path package = libdeps / "native" / "DomoticsCore-WebUI";
    fs::create_directories(package);
    fs::copy(root / "DomoticsCore-WebUI" / "webui_src", package / "webui_src", fs::copy_options::recursive);
    const fs::path project = root / "DomoticsCore-WebUI" / "examples" / "WebUIOnly";

    const Run run = runScript(work, project, libdeps);

    TEST_ASSERT_TRUE_MESSAGE(has(run.output, "[WebUI] index.html: "), run.output.c_str());
    TEST_ASSERT_TRUE_MESSAGE(has(run.output, "[WebUI] style.css: "), run.output.c_str());
    TEST_ASSERT_TRUE_MESSAGE(has(run.output, "[WebUI] app.js: "), run.output.c_str());
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, run.status, run.output.c_str());
    TEST_ASSERT_FALSE_MESSAGE(has(run.output, "Skipping WebUI asset embedding"), run.output.c_str());

    const fs::path header = package / "include" / "DomoticsCore" / "Generated" / "WebUIAssets.h";
    TEST_ASSERT_TRUE_MESSAGE(fs::exists(header), "WebUIAssets.h was not written into the installed package");
    const std::string text = readFile(header);
    TEST_ASSERT_TRUE(has(text, "const uint8_t WEBUI_HTML_GZ[] PROGMEM = {"));
    TEST_ASSERT_TRUE(has(text, "const uint8_t WEBUI_CSS_GZ[] PROGMEM = {"));
    TEST_ASSERT_TRUE(has(text, "const uint8_t WEBUI_JS_GZ[] PROGMEM = {"));
    TEST_ASSERT_TRUE(has(text, "const uint8_t WEBUI_COMBINED_GZ[] PROGMEM = {"));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_unrelated_project_skips_embedding_without_error);
    RUN_TEST(test_webui_project_without_sources_still_fails);
    RUN_TEST(test_webui_example_with_sources_embeds_assets);
    return UNITY_END();
}

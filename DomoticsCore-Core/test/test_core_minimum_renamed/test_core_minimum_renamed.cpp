/**
 * @file test_core_minimum_renamed.cpp
 * @brief The Core minimum of the modules that use Core's renamed names.
 *
 * The names dc_eventBus, dc_core, dc_registry and their setters first
 * appear in Core 1.15.0. A module whose code uses them must ask for at
 * least that Core in its library.json, and tools/check_versions.py must
 * catch a module that does not.
 *
 * Manifests and the checker are found from the working directory or from
 * this file's own path. The checker runs on a scratch repository written
 * by the test, through python3.
 */

#include <unity.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <unistd.h>

static std::string scratch;

void setUp(void) {}
void tearDown(void) {}

// The path of a file given from the repository's root, whichever directory
// the test program runs from; empty when it is not found.
static std::string repoPath(const std::string& rel) {
    std::vector<std::string> bases = {"", "../", "../../", "../../../", "../../../../"};
    std::string here = __FILE__;
    for (size_t cut = here.rfind('/'); cut != std::string::npos && cut > 0; cut = here.rfind('/', cut - 1)) {
        bases.push_back(here.substr(0, cut + 1));
    }
    for (const std::string& base : bases) {
        std::ifstream in(base + rel);
        if (in.good()) return base + rel;
    }
    return "";
}

static std::string readAll(const std::string& path) {
    std::ifstream in(path);
    std::stringstream buf;
    if (in.is_open()) buf << in.rdbuf();
    return buf.str();
}

// The constraint written for DomoticsCore-Core in a manifest's
// dependencies; empty when the manifest has no such dependency.
static std::string coreConstraint(const std::string& manifest) {
    size_t deps = manifest.find("\"dependencies\"");
    if (deps == std::string::npos) return "";
    size_t core = manifest.find("\"DomoticsCore-Core\"", deps);
    if (core == std::string::npos) return "";
    size_t end = manifest.find('}', core);
    size_t key = manifest.find("\"version\"", core);
    if (key == std::string::npos || (end != std::string::npos && key > end)) return "";
    size_t colon = manifest.find(':', key);
    if (colon == std::string::npos) return "";
    size_t open = manifest.find('"', colon);
    if (open == std::string::npos) return "";
    size_t close = manifest.find('"', open + 1);
    if (close == std::string::npos) return "";
    return manifest.substr(open + 1, close - open - 1);
}

// The Core constraint of one module's library.json, the test failing when
// the manifest cannot be read.
static std::string moduleCoreConstraint(const std::string& module) {
    const std::string rel = module + "/library.json";
    const std::string path = repoPath(rel);
    TEST_ASSERT_FALSE_MESSAGE(path.empty(), (rel + " was not found").c_str());
    const std::string manifest = readAll(path);
    TEST_ASSERT_FALSE_MESSAGE(manifest.empty(), (rel + " could not be read").c_str());
    return coreConstraint(manifest);
}

// Scenario: The four modules say it
// Given the library.json of MQTT, HomeAssistant, Storage and System,
// When their Core minimum is read,
// Then each says >=1.15.0.
//
// Clauses:
//  - each of the four modules, not one of them: one assertion per module,
//    its message naming it;
//  - the value >=1.15.0 exactly (not >=1.14.0, not ^1.15.0): compared
//    whole to the DomoticsCore-Core dependency's version string;
//  - the Core dependency, not another one (Wifi's, ArduinoJson's): the
//    constraint is read in the entry named DomoticsCore-Core.
// Cheapest wrong change: raise only MQTT, or write >=1.15.0 for Wifi in
// place of Core; each fails its module's assertion.
void test_four_modules_ask_core_1_15_0(void) {
    const char* modules[] = {
        "DomoticsCore-MQTT",
        "DomoticsCore-HomeAssistant",
        "DomoticsCore-Storage",
        "DomoticsCore-System",
    };
    for (const char* module : modules) {
        const std::string got = moduleCoreConstraint(module);
        const std::string msg = std::string(module) + ": Core minimum is '" + got + "'";
        TEST_ASSERT_EQUAL_STRING_MESSAGE(">=1.15.0", got.c_str(), msg.c_str());
    }
}

// Scenario: The others stay
// Given a module that uses none of the renamed names (LED, NTP, OTA,
// RemoteConsole, SystemInfo, WebUI, Wifi),
// When its library.json is read,
// Then its Core minimum has not changed.
//
// Clauses:
//  - each of the seven modules: one assertion per module, its message
//    naming it;
//  - not changed: compared to the exact value it holds today; WebUI and
//    Wifi have no Core dependency today, and must still have none.
// Cheapest wrong change: raise every module to >=1.15.0; each fails here.
// Kept as today.
void test_other_modules_keep_their_core_minimum(void) {
    struct Expected { const char* module; const char* constraint; };
    const Expected expected[] = {
        {"DomoticsCore-LED", ">=1.3.0"},
        {"DomoticsCore-NTP", ">=1.0.0"},
        {"DomoticsCore-OTA", ">=1.4.0"},
        {"DomoticsCore-RemoteConsole", ">=1.13.0"},
        {"DomoticsCore-SystemInfo", ">=1.4.0"},
        {"DomoticsCore-WebUI", ""},
        {"DomoticsCore-Wifi", ""},
    };
    for (const Expected& e : expected) {
        const std::string got = moduleCoreConstraint(e.module);
        const std::string msg = std::string(e.module) + ": Core minimum is '" + got + "'";
        TEST_ASSERT_EQUAL_STRING_MESSAGE(e.constraint, got.c_str(), msg.c_str());
    }
}

static void writeFile(const std::string& rel, const std::string& text) {
    const std::string path = scratch + "/" + rel;
    const std::string dir = path.substr(0, path.rfind('/'));
    std::system(("mkdir -p '" + dir + "'").c_str());
    std::ofstream out(path);
    out << text;
}

static std::string componentManifest(const std::string& name, const std::string& coreMin) {
    return "{\n"
           "  \"name\": \"" + name + "\",\n"
           "  \"version\": \"1.0.0\",\n"
           "  \"frameworks\": [\"arduino\"],\n"
           "  \"dependencies\": [\n"
           "    {\n"
           "      \"name\": \"DomoticsCore-Core\",\n"
           "      \"version\": \"" + coreMin + "\"\n"
           "    }\n"
           "  ]\n"
           "}\n";
}

// Scenario: A forgotten one is caught
// Given a module whose code uses dc_eventBus, dc_core, dc_registry or
// their setters,
// When its library.json accepts a Core older than 1.15.0,
// Then the versions check fails and names that module.
//
// Given: a scratch repository holding a root library.json, Core's
// manifest at 1.14.2 (as main carries until the release), six modules,
// each using one of the names (dc_eventBus, dc_core, dc_registry,
// dc_setEventBus, dc_setCore, dc_setRegistry) in a header under include/,
// and one module using none of them. All seven ask for Core >=1.14.5,
// above Core's present 1.14.2 and below 1.15.0, and carry a
// metadata.version matching their library.json, so every other version
// rule holds and the check passes on it today.
// When: python3 tools/check_versions.py --repo-root <scratch>, without
// --verbose, so the output names a module only in an error.
// Then:
//  - the check fails: its exit status is not 0;
//  - it names that module: each of the six modules is named in the lines
//    after "Version inconsistencies detected:", whichever name it uses;
//  - only a module whose code uses the names: the module using none of
//    them, at the same minimum, is not named there.
// Clauses and their assertions:
//  - a minimum compared to 1.15.0, not to Core's present version:
//    >=1.14.5 passes a check against 1.14.2, fails one against 1.15.0;
//  - each of the six names, setters included: one module per name, each
//    looked for in the error lines;
//  - whose code uses them: the plain module must not be named.
// Cheapest wrong change: catch dc_eventBus alone, or fail every module
// below 1.15.0; the first leaves five modules unnamed, the second names
// the plain module.
void test_check_versions_catches_a_forgotten_module(void) {
    const std::string script = repoPath("tools/check_versions.py");
    TEST_ASSERT_FALSE_MESSAGE(script.empty(), "tools/check_versions.py was not found");

    writeFile("library.json",
              "{\n  \"name\": \"DomoticsCore\",\n  \"version\": \"1.14.2\"\n}\n");
    writeFile("DomoticsCore-Core/library.json",
              "{\n  \"name\": \"DomoticsCore-Core\",\n  \"version\": \"1.14.2\"\n}\n");

    struct Module { const char* module; const char* use; };
    const Module forgotten[] = {
        {"DomoticsCore-ForgotBus", "auto* bus = dc_eventBus();"},
        {"DomoticsCore-ForgotCore", "auto* core = dc_core();"},
        {"DomoticsCore-ForgotRegistry", "auto* reg = dc_registry();"},
        {"DomoticsCore-ForgotSetBus", "dc_setEventBus(nullptr);"},
        {"DomoticsCore-ForgotSetCore", "dc_setCore(nullptr);"},
        {"DomoticsCore-ForgotSetRegistry", "dc_setRegistry(nullptr);"},
    };
    const Module plain = {"DomoticsCore-Plain", "int unused = 0; (void)unused;"};

    std::vector<Module> all(std::begin(forgotten), std::end(forgotten));
    all.push_back(plain);
    for (const Module& f : all) {
        const std::string m = f.module;
        writeFile(m + "/library.json", componentManifest(m, ">=1.14.5"));
        writeFile(m + "/include/DomoticsCore/Forgot.h",
                  "#pragma once\n"
                  "#include <DomoticsCore/IComponent.h>\n"
                  "class Forgot : public DomoticsCore::Components::IComponent {\n"
                  "public:\n"
                  "    Forgot() { metadata.version = \"1.0.0\"; }\n"
                  "    void use() {\n"
                  "        " + std::string(f.use) + "\n"
                  "    }\n"
                  "};\n");
    }

    const std::string out = scratch + "/check_output.txt";
    const std::string cmd = "python3 '" + script + "' --repo-root '" + scratch + "' > '" +
                            out + "' 2>&1";
    const int status = std::system(cmd.c_str());
    const std::string printed = readAll(out);

    TEST_ASSERT_NOT_EQUAL_MESSAGE(0, status,
                                  ("the versions check passed on modules asking for Core >=1.14.5:\n" +
                                   printed).c_str());

    const std::string header = "Version inconsistencies detected:";
    const size_t at = printed.find(header);
    const std::string errorLines = at == std::string::npos ? "" : printed.substr(at + header.size());

    for (const Module& f : forgotten) {
        const std::string msg = std::string("the check's errors do not name ") + f.module + ":\n" + printed;
        TEST_ASSERT_TRUE_MESSAGE(errorLines.find(f.module) != std::string::npos, msg.c_str());
    }
    const std::string msg = std::string("the check's errors name ") + plain.module +
                            ", whose code uses none of the renamed names:\n" + printed;
    TEST_ASSERT_TRUE_MESSAGE(errorLines.find(plain.module) == std::string::npos, msg.c_str());
}

int main(int, char**) {
    const char* tmpdir = std::getenv("TMPDIR");
    std::string pattern = std::string(tmpdir && *tmpdir ? tmpdir : "/tmp") + "/core_minimum_renamed_XXXXXX";
    char* made = mkdtemp(&pattern[0]);
    scratch = made ? made : "/tmp";

    UNITY_BEGIN();
    RUN_TEST(test_four_modules_ask_core_1_15_0);
    RUN_TEST(test_other_modules_keep_their_core_minimum);
    RUN_TEST(test_check_versions_catches_a_forgotten_module);
    const int failures = UNITY_END();

    if (made) std::system(("rm -rf '" + scratch + "'").c_str());
    return failures;
}

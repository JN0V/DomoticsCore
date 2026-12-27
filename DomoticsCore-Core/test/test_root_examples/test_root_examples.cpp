#include <unity.h>
#include <ctype.h>
#include <dirent.h>
#include <sys/stat.h>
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

// The repository's root examples/ folder, found from the project directory
// (pio test runs there) or from this file's own location.
static std::string rootExamplesDir() {
    std::string here = __FILE__;
    std::string fromFile = here.substr(0, here.find_last_of('/') == std::string::npos ? 0 : here.find_last_of('/'));
    const std::vector<std::string> candidates = {
        "../examples",
        fromFile + "/../../../examples",
    };
    for (const std::string& c : candidates) {
        if (isDirectory(c) && isRegularFile(c + "/README.md")) return c;
    }
    return "";
}

// Given the root examples/ folder,
// When the library is opened in the Arduino Library Manager,
// Then at least one example is listed: the Library Manager lists a folder of
// examples/ that holds a sketch of the same name, <name>/<name>.ino.
void test_root_examples_lists_at_least_one_example(void) {
    const std::string dir = rootExamplesDir();
    TEST_ASSERT_FALSE_MESSAGE(dir.empty(), "the root examples/ folder was not found");

    int listed = 0;
    DIR* d = opendir(dir.c_str());
    TEST_ASSERT_NOT_NULL_MESSAGE(d, "the root examples/ folder cannot be read");
    while (struct dirent* e = readdir(d)) {
        const std::string name = e->d_name;
        if (name == "." || name == "..") continue;
        const std::string folder = dir + "/" + name;
        if (isDirectory(folder) && isRegularFile(folder + "/" + name + ".ino")) ++listed;
    }
    closedir(d);

    TEST_ASSERT_GREATER_OR_EQUAL_INT_MESSAGE(
        1, listed, "examples/ holds no <name>/<name>.ino sketch for the Library Manager to list");
}

// WebUIOnly's main.cpp, found from the project directory or from this file.
static std::string readWebUIOnlyMain() {
    std::string here = __FILE__;
    std::string fromFile = here.substr(0, here.find_last_of('/') == std::string::npos ? 0 : here.find_last_of('/'));
    const std::vector<std::string> candidates = {
        "../DomoticsCore-WebUI/examples/WebUIOnly/src/main.cpp",
        fromFile + "/../../../DomoticsCore-WebUI/examples/WebUIOnly/src/main.cpp",
    };
    for (const std::string& c : candidates) {
        std::ifstream in(c);
        if (!in) continue;
        std::stringstream ss;
        ss << in.rdbuf();
        return ss.str();
    }
    return "";
}

// Given WebUIOnly built with a network in range, or with none,
// When start-up ends,
// Then the "WebUI available at:" line gives the address of the "IP:" line
// (getLocalIP) when the station is connected, else that of the "AP IP:" line
// (getAPIP), never the fixed access point address.
void test_webui_only_prints_the_address_it_answers_on(void) {
    const std::string src = readWebUIOnlyMain();
    TEST_ASSERT_FALSE_MESSAGE(src.empty(), "WebUIOnly's main.cpp was not found");

    const size_t at = src.find("WebUI available at:");
    TEST_ASSERT_TRUE_MESSAGE(at != std::string::npos, "no \"WebUI available at:\" log in WebUIOnly");
    const std::string line = src.substr(at, src.find('\n', at) - at);
    TEST_ASSERT_TRUE_MESSAGE(line.find("192.168.4.1") == std::string::npos,
                             "the WebUI line prints the access point's fixed address");

    // The log's argument: the name before ".c_str()" on that line.
    const size_t cstr = line.find(".c_str()");
    TEST_ASSERT_TRUE_MESSAGE(cstr != std::string::npos, "the WebUI line prints no address argument");
    size_t b = cstr;
    while (b > 0 && (isalnum((unsigned char)line[b - 1]) || line[b - 1] == '_')) --b;
    const std::string name = line.substr(b, cstr - b);
    TEST_ASSERT_FALSE_MESSAGE(name.empty(), "the WebUI line's address is not a named value");

    const std::string assigned =
        name + " = staConnected ? HAL::WiFiHAL::getLocalIP() : HAL::WiFiHAL::getAPIP();";
    const size_t def = src.find(assigned);
    TEST_ASSERT_TRUE_MESSAGE(def != std::string::npos && def < at,
                             "the WebUI address is not the station's IP when connected, else the AP's");
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_root_examples_lists_at_least_one_example);
    RUN_TEST(test_webui_only_prints_the_address_it_answers_on);
    return UNITY_END();
}

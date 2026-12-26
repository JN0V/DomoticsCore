// ESP32 log level: every ESP32 environment of the repository removes the
// CORE_DEBUG_LEVEL=0 that the espressif32 8.0.0 framework's build script
// appends, so the level the project sets (3) is the one compiled in.
//
// The test works on the real tree. It lists every tracked PlatformIO
// config (platformio.ini, the obs-probe's platformio-esp32*.ini, and
// platformio.ini.template). It reads each one's environments the way
// PlatformIO resolves an option: the environment's own value first, then
// the environments it extends, then [env]. ${section.option} references
// are expanded. An environment counts as ESP32 when its resolved
// `platform` names espressif32. Like PlatformIO, it drops inline comments
// that start with " #" or " ;" from a value.
#include <unity.h>

#include <cstdio>
#include <string>

void setUp(void) {}
void tearDown(void) {}

// Runs a shell script, given the repository's root in "$d", and returns
// everything it printed.
static std::string runFromRoot(const std::string& body) {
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

// Prints one line per ESP32 environment:
//   ENV:<file>:<section>:KEPT     its build_unflags holds -DCORE_DEBUG_LEVEL=0
//   ENV:<file>:<section>:MISSING  it does not
// and ERROR:<file>:<why> for a config that cannot be read.
static const char* kScan = R"SH(
cd "$d" || exit 1
python3 -I - <<'PY'
import configparser, os, re, subprocess

files = subprocess.run(
    ["git", "ls-files", "*platformio*.ini", "*platformio.ini.template"],
    capture_output=True, text=True).stdout.split()

REF = re.compile(r"\$\{([^.}]+)\.([^}]+)\}")

def raw(cp, sect, opt, seen=()):
    if cp.has_section(sect) and cp.has_option(sect, opt):
        return cp.get(sect, opt)
    if cp.has_section(sect) and cp.has_option(sect, "extends"):
        for parent in re.split(r"[,\s]+", cp.get(sect, "extends").strip()):
            if parent and parent not in seen and parent != sect:
                v = raw(cp, parent, opt, seen + (sect,))
                if v is not None:
                    return v
    if sect.startswith("env:") and cp.has_section("env") and cp.has_option("env", opt):
        return cp.get("env", opt)
    return None

def expand(cp, sect, val, depth=0):
    if val is None or depth > 10:
        return val or ""
    def rep(m):
        s, o = m.group(1), m.group(2)
        if s == "sysenv":
            return os.environ.get(o, "")
        if s == "this":
            s = sect
        v = raw(cp, s, o)
        return m.group(0) if v is None else expand(cp, s, v, depth + 1)
    return REF.sub(rep, val)

for f in files:
    cp = configparser.ConfigParser(interpolation=None, strict=False,
                                   comment_prefixes=(";", "#"),
                                   inline_comment_prefixes=("#", ";"))
    try:
        with open(f, encoding="utf-8") as fh:
            cp.read_file(fh, source=f)
    except Exception as e:
        print("ERROR:%s:%s" % (f, str(e).replace("\n", " ")))
        continue
    for sect in cp.sections():
        if not sect.startswith("env:"):
            continue
        platform = expand(cp, sect, raw(cp, sect, "platform"))
        if "espressif32" not in platform:
            continue
        unflags = expand(cp, sect, raw(cp, sect, "build_unflags")).split()
        state = "KEPT" if "-DCORE_DEBUG_LEVEL=0" in unflags else "MISSING"
        print("ENV:%s:%s:%s" % (f, sect, state))
PY
)SH";

static int countOf(const std::string& out, const std::string& needle) {
    int n = 0;
    for (std::size_t p = out.find(needle); p != std::string::npos; p = out.find(needle, p + 1)) ++n;
    return n;
}

static bool listed(const std::string& out, const std::string& fileAndSection) {
    return out.find("ENV:" + fileAndSection + ":") != std::string::npos;
}

// Scenario "Logs kept":
// Given every ESP32 environment of the repository,
// When a check reads its build settings,
// Then each one removes the level 0 that 8.0.0 adds
// (build_unflags holds -DCORE_DEBUG_LEVEL=0). Today none does.
//
// Clauses:
// - each ESP32 environment removes the level 0: no environment is listed
//   MISSING. This is the first assertion, and its message lists every
//   environment with its state. It reads the setting PlatformIO
//   would use. A line put only in [env] does not count where the
//   environment sets its own build_unflags (the scope's trap). The token
//   must be the exact flag, as one word of build_unflags. It is not
//   enough for it to appear anywhere in the file. Inline comments
//   (" # ..." and " ; ...") are cut from values as PlatformIO cuts them,
//   so a flag written after a comment sign does not count.
// - "every ESP32 environment of the repository": the scan covers each
//   tracked platformio.ini, the obs-probe's platformio-esp32.ini and
//   platformio-esp32cam.ini (which the platformio.ini glob misses), and
//   platformio.ini.template. At least 80 ESP32 environments are found
//   (the scope counts 87 in the platformio.ini files alone). FullStack's
//   esp32dev and esp32c3, the obs-probe's esp32dev and esp32cam, and the
//   template's esp32dev are among them, so an empty or partial scan
//   cannot pass.
// - each config file is readable as PlatformIO reads it: no ERROR line.
// Cheapest wrong change: adding the flag to [env] only. That is refused
// because environments with their own build_unflags = -std=gnu++11 do
// not inherit it. Writing the flag in a comment, a full line or an
// inline one after " #" or " ;", is also refused, because comments are
// dropped before the setting is read.
void test_every_esp32_environment_unflags_the_core_debug_level_zero(void) {
    const std::string out = runFromRoot(kScan);

    TEST_ASSERT_TRUE_MESSAGE(out.find(":MISSING\n") == std::string::npos, out.c_str());

    TEST_ASSERT_TRUE_MESSAGE(out.find("ERROR:") == std::string::npos, out.c_str());
    TEST_ASSERT_GREATER_OR_EQUAL_INT_MESSAGE(80, countOf(out, "ENV:"), out.c_str());
    TEST_ASSERT_TRUE_MESSAGE(listed(out, "DomoticsCore-System/examples/FullStack/platformio.ini:env:esp32dev"), out.c_str());
    TEST_ASSERT_TRUE_MESSAGE(listed(out, "DomoticsCore-System/examples/FullStack/platformio.ini:env:esp32c3"), out.c_str());
    TEST_ASSERT_TRUE_MESSAGE(listed(out, "tools/on-device/probes/obs-probe/platformio-esp32.ini:env:esp32dev"), out.c_str());
    TEST_ASSERT_TRUE_MESSAGE(listed(out, "tools/on-device/probes/obs-probe/platformio-esp32cam.ini:env:esp32cam"), out.c_str());
    TEST_ASSERT_TRUE_MESSAGE(listed(out, "platformio.ini.template:env:esp32dev"), out.c_str());
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_every_esp32_environment_unflags_the_core_debug_level_zero);
    return UNITY_END();
}

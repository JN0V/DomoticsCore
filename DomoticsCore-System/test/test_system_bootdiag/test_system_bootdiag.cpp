/**
 * @file test_system_bootdiag.cpp
 * @brief The `bootdiag` console command against its heap buffer (#302).
 *
 * getBootDiagnostics() builds its text in a 1 KB buffer taken from the heap
 * with new (std::nothrow), so that the frame stays small on the ESP8266's
 * 4 KB cont stack. This suite checks both outcomes of that allocation: the
 * usual report, and the one-line message when the heap refuses the buffer.
 *
 * The refusal is forced by replacing the nothrow array new of this test
 * program: armed, it refuses a request of exactly the buffer's size, once.
 * That lives in a suite of its own so no other test runs with it.
 */

#include <unity.h>
#include <cstdlib>
#include <new>
#include <string>
#include <DomoticsCore/System.h>
#include <DomoticsCore/FlightRecorder.h>

using namespace DomoticsCore;

static bool   g_refuseArmed = false;
static size_t g_refuseSize  = 0;
static int    g_refused     = 0;

void* operator new[](std::size_t n, const std::nothrow_t&) noexcept {
    if (g_refuseArmed && n == g_refuseSize) {
        g_refuseArmed = false;
        ++g_refused;
        return nullptr;
    }
    try { return ::operator new[](n); } catch (...) { return nullptr; }
}

void setUp(void) {
    HAL::Platform::resetDiagnosticsForTest();
    FlightRecorder::instance().resetForTest();
    HAL::Platform::clearRtcForTest();
    HAL::Platform::resetFailedAllocForTest();
    g_refuseArmed = false;
    g_refuseSize = 0;
    g_refused = 0;
}
void tearDown(void) {
    g_refuseArmed = false;
    HAL::Platform::resetDiagnosticsForTest();
}

static bool mentions(const std::string& haystack, const char* needle) {
    return haystack.find(needle) != std::string::npos;
}

struct Console {
    HAL::WiFiClient client;

    Console(System& sys) {
        client = sys.getConsole()->getServer()->simulateClient(true, 7);
        sys.loop();
        client.clearWriteBuffer();
    }

    std::string run(System& sys, const char* command) {
        std::string line = std::string(command) + "\n";
        client.simulateIncomingData(line.c_str());
        sys.loop();
        std::string out = client.getWriteBufferAsString();
        client.clearWriteBuffer();
        return out;
    }
};

static SystemConfig withBootDiagnostics() {
    SystemConfig cfg = SystemConfig::minimal();
    cfg.enableStorage = true;
    cfg.enableSystemInfo = true;
    return cfg;
}

void test_bootdiag_from_the_heap_buffer_gives_the_full_report(void) {
    System sys(withBootDiagnostics());
    sys.begin();
    Console con(sys);

    std::string out = con.run(sys, "bootdiag");
    TEST_ASSERT_TRUE(mentions(out, "Boot Diagnostics:"));
    TEST_ASSERT_TRUE(mentions(out, "Boot Count: 1"));
    TEST_ASSERT_TRUE(mentions(out, "Persisted Data:"));
    TEST_ASSERT_TRUE(mentions(out, "boot_count: 1"));
    TEST_ASSERT_FALSE(mentions(out, "out of memory"));
    TEST_ASSERT_FALSE(mentions(out, "...\n"));            // not cut
    TEST_ASSERT_TRUE(out.size() < 1024 + 64);
}

void test_bootdiag_says_out_of_memory_when_the_buffer_is_refused(void) {
    System sys(withBootDiagnostics());
    sys.begin();
    Console con(sys);

    g_refuseSize = 1024;
    g_refuseArmed = true;
    std::string out = con.run(sys, "bootdiag");
    TEST_ASSERT_EQUAL_INT(1, g_refused);                   // the buffer was asked for, and refused
    TEST_ASSERT_TRUE(mentions(out, "Boot Diagnostics: out of memory"));
    TEST_ASSERT_FALSE(mentions(out, "Boot Count:"));
    TEST_ASSERT_FALSE(mentions(out, "Persisted Data:"));

    // The refusal is one request's: the next command gets its report again.
    out = con.run(sys, "bootdiag");
    TEST_ASSERT_FALSE(mentions(out, "out of memory"));
    TEST_ASSERT_TRUE(mentions(out, "Boot Count: 1"));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_bootdiag_from_the_heap_buffer_gives_the_full_report);
    RUN_TEST(test_bootdiag_says_out_of_memory_when_the_buffer_is_refused);
    return UNITY_END();
}

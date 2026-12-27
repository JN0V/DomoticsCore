/**
 * @file test_console_failed_write.cpp
 * @brief #556: a client that takes no more lines is dropped at its first failed
 *        line, and the others go on receiving theirs.
 */

#include <unity.h>
#include <DomoticsCore/Core.h>
#include <DomoticsCore/RemoteConsole.h>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

static Core* testCore = nullptr;

void setUp(void) {
    HAL::Platform::setMillisForTest(1000);
    testCore = new Core();
}

void tearDown(void) {
    HAL::Platform::resetMillisForTest();
    if (testCore) {
        testCore->shutdown();
        delete testCore;
        testCore = nullptr;
    }
}

static RemoteConsoleComponent* startConsole() {
    RemoteConsoleConfig config;
    config.enabled = true;
    config.requireAuth = false;
    auto console = std::make_unique<RemoteConsoleComponent>(config);
    RemoteConsoleComponent* ptr = console.get();
    testCore->addComponent(std::move(console));
    testCore->begin();
    return ptr;
}

// Scenario: A console that no longer takes its lines.
void test_a_client_whose_line_fails_is_dropped_and_tried_no_more(void) {
    RemoteConsoleComponent* console = startConsole();
    HAL::WiFiClient stuck = console->getServer()->simulateClient(true, 41);
    testCore->loop();
    HAL::WiFiClient healthy = console->getServer()->simulateClient(true, 42);
    testCore->loop();
    TEST_ASSERT_EQUAL_UINT32(2, console->clientStateEntriesForTest());
    healthy.clearWriteBuffer();

    stuck.setWriteFailsForTest(true);
    console->log(LOG_LEVEL_INFO, "APP", "first line");
    const uint32_t failed = stuck.failedWritesForTest();
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(1, failed, "one failed write, not one per retry or per line");
    TEST_ASSERT_FALSE(stuck.connected());

    testCore->loop();   // the loop goes on and removes it
    TEST_ASSERT_EQUAL_UINT32(1, console->clientStateEntriesForTest());

    for (int i = 0; i < 5; ++i) {
        console->log(LOG_LEVEL_INFO, "APP", "a later line");
        testCore->loop();
    }
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(failed, stuck.failedWritesForTest(),
        "a dropped client was written to again");

    const std::string out = healthy.getWriteBufferAsString();
    TEST_ASSERT_NOT_EQUAL(std::string::npos, out.find("first line"));
    TEST_ASSERT_NOT_EQUAL(std::string::npos, out.find("a later line"));
}

// The history a new client is welcomed with goes out the same way.
void test_a_client_stuck_from_its_welcome_is_dropped(void) {
    RemoteConsoleComponent* console = startConsole();
    for (int i = 0; i < 3; ++i) console->log(LOG_LEVEL_INFO, "APP", "history");
    HAL::WiFiClient stuck = console->getServer()->simulateClient(true, 43);
    stuck.setWriteFailsForTest(true);
    testCore->loop();   // accepted, welcomed, its first history line fails
    testCore->loop();
    TEST_ASSERT_EQUAL_UINT32(0, console->clientStateEntriesForTest());
    const uint32_t failed = stuck.failedWritesForTest();
    console->log(LOG_LEVEL_INFO, "APP", "after");
    testCore->loop();
    TEST_ASSERT_EQUAL_UINT32(failed, stuck.failedWritesForTest());
}

int runAllTests() {
    UNITY_BEGIN();
    RUN_TEST(test_a_client_whose_line_fails_is_dropped_and_tried_no_more);
    RUN_TEST(test_a_client_stuck_from_its_welcome_is_dropped);
    return UNITY_END();
}

int main(int, char**) {
    return runAllTests();
}

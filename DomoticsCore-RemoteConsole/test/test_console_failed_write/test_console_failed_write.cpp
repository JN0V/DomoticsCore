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

// Review of #571: the answer to a typed command, and the prompt after it, go
// out through the same check as a log line.
void test_a_client_stuck_when_it_typed_a_command_gets_one_failed_write(void) {
    RemoteConsoleComponent* console = startConsole();
    HAL::WiFiClient stuck = console->getServer()->simulateClient(true, 44);
    testCore->loop();   // accepted and welcomed while its writes still go out
    TEST_ASSERT_EQUAL_UINT32(1, console->clientStateEntriesForTest());

    stuck.setWriteFailsForTest(true);
    stuck.simulateIncomingData("heap\n");
    testCore->loop();   // reads the command, its answer fails
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(1, stuck.failedWritesForTest(),
        "one failed write, not the answer then the prompt");
    TEST_ASSERT_FALSE(stuck.connected());

    testCore->loop();   // the next loop drops it
    TEST_ASSERT_EQUAL_UINT32(0, console->clientStateEntriesForTest());
    console->log(LOG_LEVEL_INFO, "APP", "after");
    testCore->loop();
    TEST_ASSERT_EQUAL_UINT32(1, stuck.failedWritesForTest());
}

// A command with no answer: its prompt is the one failed write.
void test_a_failed_prompt_is_the_only_failed_write(void) {
    RemoteConsoleComponent* console = startConsole();
    console->registerCommand("quiet", [](const String&) { return String(""); });
    HAL::WiFiClient stuck = console->getServer()->simulateClient(true, 45);
    testCore->loop();

    stuck.setWriteFailsForTest(true);
    stuck.simulateIncomingData("quiet\nquiet\n");   // the second is never answered
    testCore->loop();
    TEST_ASSERT_EQUAL_UINT32(1, stuck.failedWritesForTest());
    testCore->loop();
    TEST_ASSERT_EQUAL_UINT32(0, console->clientStateEntriesForTest());
}

// A command that logs while it runs: the log line fails first, then neither
// the answer nor the prompt is written.
void test_a_command_that_logs_to_a_stuck_client_writes_nothing_more(void) {
    RemoteConsoleComponent* console = startConsole();
    console->registerCommand("noisy", [console](const String&) {
        console->log(LOG_LEVEL_ERROR, "APP", "out of memory");
        return String("answer\n");
    });
    HAL::WiFiClient stuck = console->getServer()->simulateClient(true, 46);
    testCore->loop();

    stuck.setWriteFailsForTest(true);
    stuck.simulateIncomingData("noisy\n");
    testCore->loop();
    TEST_ASSERT_EQUAL_UINT32(1, stuck.failedWritesForTest());
    testCore->loop();
    TEST_ASSERT_EQUAL_UINT32(0, console->clientStateEntriesForTest());
}

// A healthy client still gets the answer and its prompt.
void test_a_healthy_client_gets_its_answer_and_prompt(void) {
    RemoteConsoleComponent* console = startConsole();
    HAL::WiFiClient healthy = console->getServer()->simulateClient(true, 47);
    testCore->loop();
    healthy.clearWriteBuffer();
    healthy.simulateIncomingData("bogus\nheap\n");
    testCore->loop();
    const std::string out = healthy.getWriteBufferAsString();
    TEST_ASSERT_NOT_EQUAL(std::string::npos, out.find("Unknown command: bogus (type 'help' for commands)\r\n> "));
    TEST_ASSERT_NOT_EQUAL(std::string::npos, out.find("Free Heap: "));
    TEST_ASSERT_EQUAL_STRING("> ", out.substr(out.size() - 2).c_str());
    TEST_ASSERT_EQUAL_UINT32(1, console->clientStateEntriesForTest());
}

int runAllTests() {
    UNITY_BEGIN();
    RUN_TEST(test_a_client_whose_line_fails_is_dropped_and_tried_no_more);
    RUN_TEST(test_a_client_stuck_from_its_welcome_is_dropped);
    RUN_TEST(test_a_client_stuck_when_it_typed_a_command_gets_one_failed_write);
    RUN_TEST(test_a_failed_prompt_is_the_only_failed_write);
    RUN_TEST(test_a_command_that_logs_to_a_stuck_client_writes_nothing_more);
    RUN_TEST(test_a_healthy_client_gets_its_answer_and_prompt);
    return UNITY_END();
}

int main(int, char**) {
    return runAllTests();
}

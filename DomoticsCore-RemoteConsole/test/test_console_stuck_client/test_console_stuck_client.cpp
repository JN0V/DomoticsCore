/**
 * @file test_console_stuck_client.cpp
 * @brief A console client whose writes fail must not be fed the platform's
 *        own report of that failure.
 *
 * On a board, a write to a client that takes nothing more is retried by the
 * core for about 10 s, then the core logs "write(): fail on fd N, errno: 11".
 * The capture hands that line to the console, which sent it to the same
 * client: another failing write, another line, and the device stays frozen.
 *
 * The host has no core and no blocking socket, so the stand-in client is set
 * to fail its writes and counts the writes it failed. The core's line is fed
 * through the capture's own test seam, as the core-log suite does.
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

// Scenario: A failed send makes no new send.
//
// Given a remote console client, connected and authenticated (no auth
//   required), whose writes now fail, and a line the console sends it
//   while so, and the core then logging the failure of that write
//   ("write(): fail on fd 50, errno: 11") into the capture;
// When the console drains the core's log (one loop of the core);
// Then that line is not sent to the same client: no write is tried on
//   it while the line is handed out.
//
// Clauses and what holds them:
// - the client is connected and would take a line (Given): it is accepted
//   by a loop with no auth required, so on the code today the drained
//   line is printed to it;
// - its writes fail (Given): setWriteFailsForTest(true) on the stand-in;
// - a send to that client fails (Given): after the console logs a line and
//   one loop runs (so a console that queues its lines has sent them too),
//   the stand-in's failed-write count, read through the test's own handle,
//   is above zero: the console's send was tried and counted on the state
//   the copies share;
// - the core logs the failure (Given): the core's own line, in the shape
//   the crash dump shows, fed into the capture;
// - the drain is the When: one testCore->loop(), which drains the capture
//   first, so the line is handed out in that call;
// - not sent to the same client (Then): the stand-in's failed-write count
//   does not move across the drain. Dropping the client, skipping it, or
//   never trying a client that cannot take a line all pass; sending the
//   line to it, even once, does not.
//
// Cheapest wrong change: drop the core's line only from the history, or
// only once the client is gone; the failed-write count still grows by the
// send to the stuck client, and the assertion fails. A counter that never
// moves fails the Given's check first.
void test_a_failed_send_is_not_followed_by_its_own_failure_line(void) {
    RemoteConsoleComponent* console = startConsole();
    HAL::WiFiClient client = console->getServer()->simulateClient(true, 42);
    testCore->loop();               // accepted and welcomed while its writes work
    client.clearWriteBuffer();

    client.setWriteFailsForTest(true);
    const uint32_t failedAtStart = client.failedWritesForTest();
    console->log(LOG_LEVEL_INFO, "APP", "a line the stuck client cannot take");
    testCore->loop();               // a console that queues its lines sends them here

    const uint32_t failedBefore = client.failedWritesForTest();
    TEST_ASSERT_GREATER_THAN_UINT32_MESSAGE(failedAtStart, failedBefore,
        "the console's send to the client whose writes fail was not tried and counted");

    HAL::CoreLog::feedLineForTest(
        "[ 41638][E][WiFiClient.cpp:517] write(): fail on fd 50, errno: 11, \"No more processes\"");

    testCore->loop();               // drains the core's line
    const uint32_t failedAfter = client.failedWritesForTest();

    TEST_ASSERT_EQUAL_UINT32_MESSAGE(failedBefore, failedAfter,
        "the core's line about a failed write was sent to the very client whose write failed");
}

int runAllTests() {
    UNITY_BEGIN();
    RUN_TEST(test_a_failed_send_is_not_followed_by_its_own_failure_line);
    return UNITY_END();
}

int main(int, char**) {
    return runAllTests();
}

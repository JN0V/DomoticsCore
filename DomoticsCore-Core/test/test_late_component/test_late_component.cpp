// A component added to a Core that has already begun: it starts on the
// Core's next loop, loops and shuts down like the components added before
// begin(), and is refused when a component it requires is absent.
#include <unity.h>
#include <string>
#include <vector>
#include <DomoticsCore/Core.h>
#include <DomoticsCore/IComponent.h>
#include <DomoticsCore/Logger.h>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

namespace {

// Every begin, loop and shutdown, in the order the Core ran them.
std::vector<std::string> g_trace;

// A component that counts its begin, loop and shutdown calls.
class Counted : public IComponent {
public:
    explicit Counted(const char* name, std::vector<Dependency> deps = {})
        : deps_(std::move(deps)) {
        metadata.name = name;
        metadata.version = "1.0.0";
    }
    ComponentStatus begin() override {
        ++begun;
        g_trace.push_back(std::string("begin:") + metadata.name);
        return ComponentStatus::Success;
    }
    void loop() override {
        ++looped;
        g_trace.push_back(std::string("loop:") + metadata.name);
    }
    ComponentStatus shutdown() override {
        ++shut;
        g_trace.push_back(std::string("shutdown:") + metadata.name);
        return ComponentStatus::Success;
    }
    std::vector<Dependency> getDependencies() const override { return deps_; }

    int begun = 0;
    int looped = 0;
    int shut = 0;

private:
    std::vector<Dependency> deps_;
};

// A component whose first loop adds a second component to its Core.
class Spawner : public Counted {
public:
    Spawner(Core* core, Counted** spawned) : Counted("Spawner"), core_(core), spawned_(spawned) {}
    void loop() override {
        Counted::loop();
        if (!added_) {
            added_ = true;
            auto late = std::make_unique<Counted>("Spawned");
            *spawned_ = late.get();
            addResult = core_->addComponent(std::move(late));
        }
    }
    bool addResult = false;

private:
    Core* core_;
    Counted** spawned_;
    bool added_ = false;
};

Core* core = nullptr;

}  // namespace

void setUp(void) {
    g_trace.clear();
    core = new Core();
}

void tearDown(void) {
    delete core;
    core = nullptr;
}

// A late component is never half-registered.
// Given a Core that has begun (with one component added before begin),
// When a component is added,
// Then its begin runs once, on the Core's next loop,
//  And its loop runs on each following loop, and its shutdown at shutdown.
//
// Clauses, each with what fails if a change gets it wrong:
// - the Core has begun: core->begin() asserted true, with an early component;
// - the add is accepted: addComponent returns true;
// - begin on the next loop, not before: begun is 0 right after the add,
//   and exactly 1 after one loop (the base leaves it at 0);
// - begin runs once: still 1 after three more loops and after shutdown;
// - loop on each following loop: three more loops add exactly 3 to its
//   loop count, whether or not it also looped in the pass it began in;
// - shutdown at shutdown: shut is 0 before core->shutdown() and 1 after.
// Cheapest wrong change: begin the component in addComponent and never put
// it in the loop order; the begun-0-after-add and the loop-count checks fail.
void test_a_late_component_begins_on_the_next_loop_then_loops_and_shuts_down(void) {
    core->addComponent(std::make_unique<Counted>("Early"));
    TEST_ASSERT_TRUE(core->begin());

    auto late = std::make_unique<Counted>("Late");
    Counted* latePtr = late.get();
    TEST_ASSERT_TRUE_MESSAGE(core->addComponent(std::move(late)), "the late component was refused");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, latePtr->begun, "begin ran before the Core's next loop");

    core->loop();
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, latePtr->begun, "begin did not run once on the Core's next loop");
    const int loopedInFirstPass = latePtr->looped;
    TEST_ASSERT_TRUE_MESSAGE(loopedInFirstPass == 0 || loopedInFirstPass == 1,
                             "the late component looped more than once in one pass");

    core->loop();
    core->loop();
    core->loop();
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, latePtr->begun, "begin ran more than once");
    TEST_ASSERT_EQUAL_INT_MESSAGE(loopedInFirstPass + 3, latePtr->looped,
                                  "the late component did not loop on each following loop");

    TEST_ASSERT_EQUAL_INT(0, latePtr->shut);
    core->shutdown();
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, latePtr->shut, "the late component was not shut down at shutdown");
    TEST_ASSERT_EQUAL_INT(1, latePtr->begun);
}

// A component added from inside another component's loop is safe.
// Given a Core that has begun, and a component whose loop adds a second one,
// When the Core loops 3 times,
// Then the second component began once and looped, and every earlier
//      component looped 3 times.
//
// Clauses, each with what fails if a change gets it wrong:
// - the Core has begun with an early component and the spawner: begin() true;
// - the spawner's loop adds a second one: its addComponent result is true;
// - the second began once: its begin count is 1 (the base leaves 0);
// - and looped: its loop count is at least 1;
// - every earlier component looped 3 times: Early and Spawner each 3.
// Cheapest wrong change: begin the added one but never loop it; the
// second's loop-count check fails.
void test_a_component_added_from_a_loop_begins_and_loops(void) {
    Counted* spawned = nullptr;
    auto early = std::make_unique<Counted>("Early");
    Counted* earlyPtr = early.get();
    auto spawner = std::make_unique<Spawner>(core, &spawned);
    Spawner* spawnerPtr = spawner.get();
    core->addComponent(std::move(early));
    core->addComponent(std::move(spawner));
    TEST_ASSERT_TRUE(core->begin());

    core->loop();
    core->loop();
    core->loop();

    TEST_ASSERT_NOT_NULL_MESSAGE(spawned, "the spawner's loop never added the second component");
    TEST_ASSERT_TRUE_MESSAGE(spawnerPtr->addResult, "adding from a loop was refused");
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, spawned->begun, "the component added from a loop did not begin once");
    TEST_ASSERT_GREATER_OR_EQUAL_INT_MESSAGE(1, spawned->looped, "the component added from a loop never looped");
    TEST_ASSERT_EQUAL_INT_MESSAGE(3, earlyPtr->looped, "an earlier component did not loop 3 times");
    TEST_ASSERT_EQUAL_INT_MESSAGE(3, spawnerPtr->looped, "the spawner did not loop 3 times");
}

// A late component with a missing required dependency is refused.
// Given a Core that has begun,
// When a component that requires an absent component is added,
// Then the call returns false, an error is logged, and the component is
//      not found by name.
//
// Clauses, each with what fails if a change gets it wrong:
// - the Core has begun: begin() true, with an early component;
// - it requires an absent component: Dependency{"AbsentDep", true}, no
//   component of that name added;
// - the call returns false: first assertion (the base returns true);
// - an error is logged: a message at ERROR level, captured through
//   LoggerCallbacks during the add, naming the absent dependency or the
//   refused component;
// - not found by name: getComponent("NeedsAbsent") is null.
// Cheapest wrong change: return false yet keep it registered; the by-name
// check fails.
void test_a_late_component_missing_a_required_dependency_is_refused(void) {
    core->addComponent(std::make_unique<Counted>("Early"));
    TEST_ASSERT_TRUE(core->begin());

    static std::vector<std::string> errors;
    errors.clear();
    LoggerCallbacks::CallbackId id = LoggerCallbacks::addCallback(
        [](LogLevel level, const char*, const char* message) {
            if (level == LOG_LEVEL_ERROR) errors.push_back(message ? message : "");
        });
    const bool accepted = core->addComponent(std::make_unique<Counted>(
        "NeedsAbsent", std::vector<Dependency>{Dependency{"AbsentDep", true}}));
    LoggerCallbacks::removeCallback(id);

    TEST_ASSERT_FALSE_MESSAGE(accepted, "a late component missing a required dependency was accepted");
    bool named = false;
    for (const std::string& e : errors) {
        if (e.find("AbsentDep") != std::string::npos || e.find("NeedsAbsent") != std::string::npos) named = true;
    }
    TEST_ASSERT_TRUE_MESSAGE(named, "no error naming the missing dependency or the refused component was logged");
    TEST_ASSERT_NULL_MESSAGE(core->getComponent("NeedsAbsent"), "the refused component is found by name");
}

// Components added before begin are unchanged (kept as today).
// Given a Core that has not begun,
// When two components are added and the Core begins,
// Then both begin, loop and shut down, in dependency order.
//
// Clauses, each with what fails if a change gets it wrong:
// - not begun when added: both added before core->begin();
// - dependency order: Second requires First and is added first, so the
//   order cannot come from the order of the adds;
// - both begin, then loop, in dependency order: the trace reads First
//   before Second for begin and for loop;
// - both shut down, in reverse dependency order: Second, then First;
// - each once: the whole trace is checked, entry by entry.
// Cheapest wrong change: run the added-before-begin components in the order
// they were added; the first trace entry fails.
void test_components_added_before_begin_run_in_dependency_order(void) {
    core->addComponent(std::make_unique<Counted>(
        "Second", std::vector<Dependency>{Dependency{"First", true}}));
    core->addComponent(std::make_unique<Counted>("First"));

    TEST_ASSERT_TRUE(core->begin());
    core->loop();
    core->shutdown();

    const std::vector<std::string> expected = {
        "begin:First", "begin:Second",
        "loop:First", "loop:Second",
        "shutdown:Second", "shutdown:First",
    };
    TEST_ASSERT_EQUAL_UINT_MESSAGE(expected.size(), g_trace.size(), "begin, loop and shutdown did not each run once");
    for (size_t i = 0; i < expected.size(); ++i) {
        TEST_ASSERT_EQUAL_STRING(expected[i].c_str(), g_trace[i].c_str());
    }
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_a_late_component_begins_on_the_next_loop_then_loops_and_shuts_down);
    RUN_TEST(test_a_component_added_from_a_loop_begins_and_loops);
    RUN_TEST(test_a_late_component_missing_a_required_dependency_is_refused);
    RUN_TEST(test_components_added_before_begin_run_in_dependency_order);
    return UNITY_END();
}

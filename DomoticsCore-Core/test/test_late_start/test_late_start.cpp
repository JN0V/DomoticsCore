// Components added after Core::begin() (#394), beyond the acceptance suite
// test_late_component: late dependencies begin first, an optional missing
// dependency is no refusal, a late component removed before the next loop
// never begins, and a late component sees its Core and gets the ready hooks.
#include <unity.h>
#include <string>
#include <vector>
#include <DomoticsCore/Core.h>
#include <DomoticsCore/IComponent.h>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;

namespace {

std::vector<std::string> g_trace;

class Probe : public IComponent {
public:
    explicit Probe(const char* name, std::vector<Dependency> deps = {}) : deps_(std::move(deps)) {
        metadata.name = name;
    }
    ComponentStatus begin() override {
        ++begun;
        sawCore = getCore() != nullptr;
        g_trace.push_back(std::string("begin:") + metadata.name);
        return ComponentStatus::Success;
    }
    void loop() override { ++looped; }
    ComponentStatus shutdown() override {
        ++shut;
        g_trace.push_back(std::string("shutdown:") + metadata.name);
        return ComponentStatus::Success;
    }
    void onComponentsReady(const ComponentRegistry&) override { ++ready; }
    void afterAllComponentsReady() override { ++afterReady; }
    std::vector<Dependency> getDependencies() const override { return deps_; }

    int begun = 0, looped = 0, shut = 0, ready = 0, afterReady = 0;
    bool sawCore = false;

private:
    std::vector<Dependency> deps_;
};

Core* core = nullptr;

}  // namespace

void setUp(void) {
    g_trace.clear();
    core = new Core();
    core->addComponent(std::make_unique<Probe>("Early"));
    TEST_ASSERT_TRUE(core->begin());
    g_trace.clear();
}

void tearDown(void) {
    delete core;
    core = nullptr;
}

// Two late components, the second requiring the first: the first begins
// first and shuts down last, as before begin().
void test_late_dependencies_begin_first_and_shut_down_last(void) {
    TEST_ASSERT_TRUE(core->addComponent(std::make_unique<Probe>("Broker")));
    TEST_ASSERT_TRUE(core->addComponent(std::make_unique<Probe>(
        "Client", std::vector<Dependency>{Dependency{"Broker", true}})));
    core->loop();
    core->shutdown();
    const std::vector<std::string> expected = {
        "begin:Broker", "begin:Client", "shutdown:Client", "shutdown:Broker", "shutdown:Early",
    };
    TEST_ASSERT_EQUAL_UINT(expected.size(), g_trace.size());
    for (size_t i = 0; i < expected.size(); ++i) {
        TEST_ASSERT_EQUAL_STRING(expected[i].c_str(), g_trace[i].c_str());
    }
}

// The refusal covers a required dependency only: an optional one missing is
// accepted and the component starts.
void test_a_late_component_missing_an_optional_dependency_starts(void) {
    auto p = std::make_unique<Probe>("Optional", std::vector<Dependency>{Dependency{"Nowhere", false}});
    Probe* ptr = p.get();
    TEST_ASSERT_TRUE(core->addComponent(std::move(p)));
    core->loop();
    TEST_ASSERT_EQUAL_INT(1, ptr->begun);
    TEST_ASSERT_TRUE(ptr->isActive());
}

// A late component removed before the next loop never begins.
void test_a_late_component_removed_before_the_next_loop_never_begins(void) {
    TEST_ASSERT_TRUE(core->addComponent(std::make_unique<Probe>("Gone")));
    TEST_ASSERT_TRUE(core->removeComponent("Gone"));
    core->loop();
    core->shutdown();
    TEST_ASSERT_EQUAL_UINT(1, g_trace.size());
    TEST_ASSERT_EQUAL_STRING("shutdown:Early", g_trace[0].c_str());
}

// A late component begins with its Core injected and active, and gets the
// ready hooks the components begun with begin() get.
void test_a_late_component_sees_its_core_and_gets_the_ready_hooks(void) {
    auto p = std::make_unique<Probe>("Late");
    Probe* ptr = p.get();
    TEST_ASSERT_TRUE(core->addComponent(std::move(p)));
    TEST_ASSERT_FALSE(ptr->isActive());
    core->loop();
    TEST_ASSERT_TRUE(ptr->sawCore);
    TEST_ASSERT_TRUE(ptr->isActive());
    TEST_ASSERT_EQUAL(ComponentStatus::Success, ptr->getLastStatus());
    TEST_ASSERT_EQUAL_INT(1, ptr->ready);
    TEST_ASSERT_EQUAL_INT(1, ptr->afterReady);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_late_dependencies_begin_first_and_shut_down_last);
    RUN_TEST(test_a_late_component_missing_an_optional_dependency_starts);
    RUN_TEST(test_a_late_component_removed_before_the_next_loop_never_begins);
    RUN_TEST(test_a_late_component_sees_its_core_and_gets_the_ready_hooks);
    return UNITY_END();
}

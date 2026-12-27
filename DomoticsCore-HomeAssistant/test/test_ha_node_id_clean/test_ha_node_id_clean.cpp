/**
 * @file test_ha_node_id_clean.cpp
 * @brief HA::cleanNodeId on its own (UTF-8 widths, case, a cut character),
 *        and a node id typed in the page that cleans to today's one: no
 *        rename, nothing retired.
 */

#include "../ha_test_support.h"
#include <DomoticsCore/HomeAssistantWebUI.h>
#include <map>

using DomoticsCore::Components::WebUI::HomeAssistantWebUI;

static void assertCleans(const char* given, const char* expected) {
    char buf[64];
    HA::setField(buf, given, sizeof(buf));
    HA::cleanNodeId(buf);
    TEST_ASSERT_EQUAL_STRING_MESSAGE(expected, buf, given);
}

void test_each_utf8_character_gives_one_underscore(void) {
    assertCleans("a\xC3\xA9" "b", "a_b");               // 2 bytes
    assertCleans("a\xE2\x82\xAC" "b", "a_b");           // 3 bytes: euro sign
    assertCleans("a\xF0\x9F\x8F\xA0" "b", "a_b");       // 4 bytes: an emoji
    assertCleans("\xC3\xA9\xC3\xA9", "__");
}

void test_kept_bytes_keep_their_case_and_others_become_underscores(void) {
    assertCleans("Living_Room-2", "Living_Room-2");
    assertCleans("a b.c/d#e+f'g", "a_b_c_d_e_f_g");
    assertCleans("", "");
}

void test_a_character_cut_by_the_field_size_gives_one_underscore(void) {
    // 31 ASCII bytes then "é": the field of 33 keeps 32 bytes, the lead
    // byte of é without its continuation; it still gives one `_`.
    char buf[HA::MAX_NODE_ID];
    HA::setField(buf, "abcdefghijklmnopqrstuvwxyz01234\xC3\xA9", sizeof(buf));
    HA::cleanNodeId(buf);
    TEST_ASSERT_EQUAL_STRING("abcdefghijklmnopqrstuvwxyz01234_", buf);
}

void test_a_page_value_cleaning_to_todays_node_id_changes_nothing(void) {
    Core core;
    HAConfig config;
    HA::setField(config.nodeId, "Entr_e_1", sizeof(config.nodeId));
    auto owned = std::make_unique<HomeAssistantComponent>(config);
    HomeAssistantComponent* ha = owned.get();
    owned->addSensor("temp", "Temperature", "C");
    core.addComponent(std::move(owned));
    core.begin();
    simulateMqttConnect(core);
    for (int i = 0; i < 30; i++) core.loop();

    HomeAssistantWebUI ui(ha);
    int saved = 0;
    ui.setConfigSaveCallback([&saved](const HAConfig&) { saved++; });
    std::map<String, String> params;
    params[String("field")] = String("node_id");
    params[String("value")] = String("Entr\xC3\xA9" "e/1");
    const String response = ui.handleWebUIRequest(String("ha_settings"), String("/api/ui/action"),
                                                  String("POST"), params);

    TEST_ASSERT_TRUE_MESSAGE(strstr(response.c_str(), "\"success\":true") != nullptr, response.c_str());
    TEST_ASSERT_FALSE(ha->isRetirePending());
    TEST_ASSERT_EQUAL_INT(0, saved);
    TEST_ASSERT_EQUAL_STRING("Entr_e_1", ha->getConfig().nodeId);
    TEST_ASSERT_EQUAL_STRING("homeassistant/Entr_e_1/availability", ha->getConfig().availabilityTopic);
    core.shutdown();
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_each_utf8_character_gives_one_underscore);
    RUN_TEST(test_kept_bytes_keep_their_case_and_others_become_underscores);
    RUN_TEST(test_a_character_cut_by_the_field_size_gives_one_underscore);
    RUN_TEST(test_a_page_value_cleaning_to_todays_node_id_changes_nothing);
    return UNITY_END();
}

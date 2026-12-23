/**
 * @file test_settings_round_trip.cpp
 * @brief What a settings card stores, and what the next boot makes of it.
 *
 * Each case writes through the real provider wiring (setupWebUIProviders) or
 * straight into Storage, then runs the loaders a boot runs, on a fresh set of
 * components sharing the same stored namespace.
 */

#include <unity.h>
#include <DomoticsCore/System.h>
#include <fstream>
#include <string>
#include <vector>

using namespace DomoticsCore;
using namespace DomoticsCore::Components;
using namespace DomoticsCore::SystemHelpers;

namespace {

std::map<String, String> fieldValue(const char* field, const char* value) {
    std::map<String, String> params;
    params[String("field")] = String(field);
    params[String("value")] = String(value);
    return params;
}

bool succeeded(const String& response) {
    return strstr(response.c_str(), "\"success\":true") != nullptr;
}

/// One boot: every component, the storage keys, the loaders, the providers.
struct Boot {
    Core core;
    SystemConfig config;
    WebUIProviders providers;
    WifiComponent* wifi = nullptr;
    StorageComponent* storage = nullptr;
    SystemInfoComponent* sysInfo = nullptr;
    WebUIComponent* webui = nullptr;
    MQTTComponent* mqtt = nullptr;
    NTPComponent* ntp = nullptr;
    OTAComponent* ota = nullptr;
    HomeAssistant::HomeAssistantComponent* ha = nullptr;

    explicit Boot(const MQTTConfig& mcfg = compiledMqtt()) {
        config.deviceName = "Compiled";
        config.enableStorage = config.enableWebUI = config.enableMQTT = true;
        config.enableNTP = config.enableOTA = config.enableHomeAssistant = true;

        auto w = std::make_unique<WifiComponent>(String(""), String(""));
        wifi = w.get(); core.addComponent(std::move(w));
        StorageConfig sc; sc.namespace_name = "roundtrip";
        auto s = std::make_unique<StorageComponent>(sc);
        storage = s.get(); core.addComponent(std::move(s));
        SystemInfoConfig si; si.deviceName = config.deviceName;
        auto i = std::make_unique<SystemInfoComponent>(si);
        sysInfo = i.get(); core.addComponent(std::move(i));
        auto u = std::make_unique<WebUIComponent>();
        webui = u.get(); core.addComponent(std::move(u));
        auto m = std::make_unique<MQTTComponent>(mcfg);
        mqtt = m.get(); core.addComponent(std::move(m));
        auto n = std::make_unique<NTPComponent>();
        ntp = n.get(); core.addComponent(std::move(n));
        auto o = std::make_unique<OTAComponent>();
        ota = o.get(); core.addComponent(std::move(o));
        HomeAssistant::HAConfig hcfg;
        HomeAssistant::HA::setField(hcfg.nodeId, "compiled_node", sizeof(hcfg.nodeId));
        auto h = std::make_unique<HomeAssistant::HomeAssistantComponent>(hcfg);
        ha = h.get(); core.addComponent(std::move(h));

        core.begin();
        loadAllConfigs(core, config, wifi);
        setupWebUIProviders(core, config, providers, wifi, nullptr);
    }

    static MQTTConfig compiledMqtt() {
        MQTTConfig m;
        m.broker = "compiled.broker";
        m.username = "compiled-user";
        m.password = "compiled-pass";
        m.clientId = "compiled-id";
        m.caCert = compiledCa();
        return m;
    }

    // The firmware's CA: the card can turn TLS on only when there is one.
    static const char* compiledCa() {
        static const char ca[] = "-----BEGIN CERTIFICATE-----\nTEST\n-----END CERTIFICATE-----\n";
        return ca;
    }

    String post(IWebUIProvider* provider, const char* context, const char* field, const char* value) {
        return provider->handleWebUIRequest(String(context), String("/api/ui/action"),
                                            String("POST"), fieldValue(field, value));
    }

    ~Boot() { core.shutdown(); }
};

// The firmware built with the Last Will off; the rest as compiledMqtt().
MQTTConfig willOffMqtt() {
    MQTTConfig m = Boot::compiledMqtt();
    m.enableLWT = false;
    return m;
}

/// The same boot as Boot, with an application whose code names the
/// HomeAssistant availability topic.
struct NamedTopicBoot {
    Core core;
    SystemConfig config;
    WebUIProviders providers;
    WifiComponent* wifi = nullptr;
    StorageComponent* storage = nullptr;
    MQTTComponent* mqtt = nullptr;
    HomeAssistant::HomeAssistantComponent* ha = nullptr;

    explicit NamedTopicBoot(const char* availabilityTopic) {
        config.deviceName = "Compiled";
        config.enableStorage = config.enableWebUI = config.enableMQTT = true;
        config.enableNTP = config.enableOTA = config.enableHomeAssistant = true;

        auto w = std::make_unique<WifiComponent>(String(""), String(""));
        wifi = w.get(); core.addComponent(std::move(w));
        StorageConfig sc; sc.namespace_name = "roundtrip";
        auto s = std::make_unique<StorageComponent>(sc);
        storage = s.get(); core.addComponent(std::move(s));
        SystemInfoConfig si; si.deviceName = config.deviceName;
        core.addComponent(std::make_unique<SystemInfoComponent>(si));
        core.addComponent(std::make_unique<WebUIComponent>());
        auto m = std::make_unique<MQTTComponent>(Boot::compiledMqtt());
        mqtt = m.get(); core.addComponent(std::move(m));
        core.addComponent(std::make_unique<NTPComponent>());
        core.addComponent(std::make_unique<OTAComponent>());
        HomeAssistant::HAConfig hcfg;
        HomeAssistant::HA::setField(hcfg.nodeId, "compiled_node", sizeof(hcfg.nodeId));
        HomeAssistant::HA::setField(hcfg.availabilityTopic, availabilityTopic,
                                    sizeof(hcfg.availabilityTopic));
        auto h = std::make_unique<HomeAssistant::HomeAssistantComponent>(hcfg);
        ha = h.get(); core.addComponent(std::move(h));

        core.begin();
        loadAllConfigs(core, config, wifi);
        setupWebUIProviders(core, config, providers, wifi, nullptr);
    }

    ~NamedTopicBoot() { core.shutdown(); }
};

// The newest discovery document published for the sensor "s1" after a
// connection event. The subscription captures nothing from this frame.
String g_lastDiscovery;

String discoveryAfterConnect(Core& core) {
    g_lastDiscovery = "";
    uint32_t sub = core.on<MQTTPublishEvent>(DomoticsCore::MQTTEvents::EVENT_PUBLISH,
        [](const MQTTPublishEvent& ev) {
            String topic(ev.topic);
            if (topic.indexOf("/s1/config") >= 0) g_lastDiscovery = ev.payload;
        });
    core.emit<bool>(DomoticsCore::MQTTEvents::EVENT_CONNECTED, true);
    for (int i = 0; i < 10; i++) core.loop();
    core.getEventBus().unsubscribe(sub);
    return g_lastDiscovery;
}

}  // namespace

// Flash outlives a reboot; the stub's contents outlive an instance only when asked.
void setUp() {
    HAL::RAMOnlyStorage::forgetPersistedForTest();
    HAL::RAMOnlyStorage::persistAcrossInstancesForTest = true;
}
void tearDown() {
    HAL::RAMOnlyStorage::persistAcrossInstancesForTest = false;
    HAL::RAMOnlyStorage::forgetPersistedForTest();
    HAL::WiFiImpl::resetWifiStateForTest();
}

// The fixture's own premise: what one boot stores, the next one reads.
void test_the_fixture_persists_across_boots() {
    { Boot b; b.storage->putString("mqtt_broker", "stored.broker"); }
    Boot next;
    TEST_ASSERT_EQUAL_STRING("stored.broker", next.mqtt->getConfig().broker.c_str());
}

// --- a stored empty value does not replace what the firmware was built with ----

void test_a_stored_empty_client_id_keeps_the_compiled_one() {
    { Boot b; b.storage->putString("mqtt_clientid", ""); }
    Boot next;
    TEST_ASSERT_EQUAL_STRING("compiled-id", next.mqtt->getConfig().clientId.c_str());
}

// An empty broker or username is a choice: MQTT off, an anonymous broker.
void test_a_cleared_username_stays_cleared() {
    {
        Boot b;
        TEST_ASSERT_TRUE(succeeded(b.post(b.providers.mqtt, "mqtt_settings", "username", "")));
    }
    Boot next;
    TEST_ASSERT_EQUAL_STRING("", next.mqtt->getConfig().username.c_str());
}

void test_a_cleared_manufacturer_stays_cleared() {
    {
        Boot b;
        TEST_ASSERT_TRUE(succeeded(b.post(b.providers.ha, "ha_settings", "manufacturer", "")));
    }
    Boot next;
    TEST_ASSERT_EQUAL_STRING("", next.ha->getConfig().manufacturer);
}

// The card stores what the component applied, so the default will topic that
// followed each rename comes back on the last one.
void test_the_will_follows_two_renames_across_a_reboot() {
    {
        Boot b;
        TEST_ASSERT_TRUE(succeeded(b.post(b.providers.mqtt, "mqtt_settings", "client_id", "first")));
        TEST_ASSERT_TRUE(succeeded(b.post(b.providers.mqtt, "mqtt_settings", "client_id", "second")));
        TEST_ASSERT_EQUAL_STRING("second/status", b.mqtt->getConfig().lwtTopic.c_str());
    }
    Boot next;
    TEST_ASSERT_EQUAL_STRING("second", next.mqtt->getConfig().clientId.c_str());
    TEST_ASSERT_EQUAL_STRING("second/status", next.mqtt->getConfig().lwtTopic.c_str());
}

void test_stored_empty_identity_values_keep_the_compiled_ones() {
    {
        Boot b;
        b.storage->putString("ha_nodeid", "");
        b.storage->putString("ha_disc_prefix", "");
        b.storage->putString("ha_device_name", "");
        b.storage->putString("webui_theme", "");
        b.storage->putString("webui_color", "");
        b.storage->putString("webui_user", "");
        b.storage->putString("ntp_timezone", "");
    }
    Boot next;
    TEST_ASSERT_EQUAL_STRING("compiled_node", next.ha->getConfig().nodeId);
    TEST_ASSERT_EQUAL_STRING("homeassistant", next.ha->getConfig().discoveryPrefix);
    TEST_ASSERT_TRUE(strlen(next.ha->getConfig().deviceName) > 0);
    TEST_ASSERT_TRUE(strlen(next.webui->getConfig().theme) > 0);
    TEST_ASSERT_TRUE(strlen(next.webui->getConfig().primaryColor) > 0);
    TEST_ASSERT_TRUE(strlen(next.webui->getConfig().username) > 0);
    TEST_ASSERT_TRUE(next.ntp->getConfig().timezone.length() > 0);
}

// --- a rename from the SystemInfo card survives a WebUI settings save ----------

void test_a_rename_survives_a_webui_settings_save() {
    {
        Boot b;
        TEST_ASSERT_NOT_NULL(b.providers.sysInfo);
        TEST_ASSERT_TRUE(succeeded(b.post(b.providers.sysInfo, "system_settings", "device_name", "Cellar")));
        TEST_ASSERT_EQUAL_STRING_MESSAGE("Cellar", b.webui->getConfig().deviceName,
            "the page header still shows the old name");
        TEST_ASSERT_TRUE(succeeded(b.post(b.webui, "webui_settings", "theme", "dark")));
    }
    Boot next;
    TEST_ASSERT_EQUAL_STRING_MESSAGE("Cellar", next.config.deviceName.c_str(),
        "a WebUI settings save wrote the old name back");
}

// --- SystemConfig's NTP fields reach the component ------------------------------

void test_the_system_ntp_fields_reach_the_component() {
    SystemConfig cfg;
    cfg.enableNTP = true;
    cfg.ntpServer = "ntp.example.test";
    cfg.ntpTimezone = "CET-1CEST,M3.5.0,M10.5.0/3";
    const NTPConfig n = systemNtpConfig(cfg);
    TEST_ASSERT_EQUAL_STRING("ntp.example.test", n.servers.at(0).c_str());
    TEST_ASSERT_EQUAL_STRING("CET-1CEST,M3.5.0,M10.5.0/3", n.timezone.c_str());
}

void test_the_system_ntp_defaults_are_the_component_defaults() {
    const NTPConfig n = systemNtpConfig(SystemConfig());
    const NTPConfig d;
    TEST_ASSERT_EQUAL_STRING(d.timezone.c_str(), n.timezone.c_str());
    TEST_ASSERT_EQUAL(d.servers.size(), n.servers.size());
}

// --- a card edit comes back after a reboot --------------------------------------

void test_mqtt_card_edits_survive_a_reboot() {
    {
        Boot b;
        TEST_ASSERT_NOT_NULL(b.providers.mqtt);
        TEST_ASSERT_TRUE(succeeded(b.post(b.providers.mqtt, "mqtt_settings", "use_tls", "true")));
        TEST_ASSERT_TRUE(succeeded(b.post(b.providers.mqtt, "mqtt_settings", "lwt_topic", "house/panel/alive")));
        TEST_ASSERT_TRUE(succeeded(b.post(b.providers.mqtt, "mqtt_settings", "lwt_message", "gone")));
        TEST_ASSERT_TRUE(succeeded(b.post(b.providers.mqtt, "mqtt_settings", "lwt_enabled", "false")));
    }
    Boot next;
    const MQTTConfig m = next.mqtt->getConfig();
    TEST_ASSERT_TRUE(m.useTLS);
    TEST_ASSERT_EQUAL_PTR_MESSAGE(Boot::compiledCa(), m.caCert, "the stored settings dropped the firmware's CA");
    TEST_ASSERT_FALSE(m.enableLWT);
    TEST_ASSERT_EQUAL_STRING("house/panel/alive", m.lwtTopic.c_str());
    TEST_ASSERT_EQUAL_STRING("gone", m.lwtMessage.c_str());
}

void test_ha_card_edits_survive_a_reboot() {
    {
        Boot b;
        TEST_ASSERT_NOT_NULL(b.providers.ha);
        TEST_ASSERT_TRUE(succeeded(b.post(b.providers.ha, "ha_settings", "manufacturer", "Acme")));
        TEST_ASSERT_TRUE(succeeded(b.post(b.providers.ha, "ha_settings", "model", "AC-1")));
        TEST_ASSERT_TRUE(succeeded(b.post(b.providers.ha, "ha_settings", "suggested_area", "Cellar")));
    }
    Boot next;
    TEST_ASSERT_EQUAL_STRING("Acme", next.ha->getConfig().manufacturer);
    TEST_ASSERT_EQUAL_STRING("AC-1", next.ha->getConfig().model);
    TEST_ASSERT_EQUAL_STRING("Cellar", next.ha->getConfig().suggestedArea);
}

void test_ota_card_edits_survive_a_reboot() {
    {
        Boot b;
        TEST_ASSERT_NOT_NULL(b.providers.ota);
        TEST_ASSERT_TRUE(succeeded(b.post(b.providers.ota, "ota_unified", "update_url", "http://fw.example.test/fw.bin")));
        TEST_ASSERT_TRUE(succeeded(b.post(b.providers.ota, "ota_unified", "auto_reboot", "false")));
    }
    Boot next;
    TEST_ASSERT_EQUAL_STRING("http://fw.example.test/fw.bin", next.ota->getConfig().updateUrl.c_str());
    TEST_ASSERT_FALSE(next.ota->getConfig().autoReboot);
}

// --- the Last Will topic on the MQTT card, and who owns it ----------------------

// Generated topic, edit saved.
// Given an application built with the Last Will off and no availability topic
//       (Boot with enableLWT false; HomeAssistant's HAConfig names none),
// When it has booted (core.begin, the loaders, the providers) and a person
//      sets the Last Will topic to "probe/will" on the MQTT card,
// Then the page answers success and "probe/will" is stored.
//
// Clauses, each with what fails if a change gets it wrong:
// - Last Will off: willOffMqtt() (setup);
// - no availability topic named: Boot's HAConfig leaves it empty (setup);
// - booted: Boot runs loadAllConfigs, whose HomeAssistant loader is the
//   setConfig pass-through the bug lives in (setup);
// - the page answers success: first assertion, on the response;
// - "probe/will" stored: the "mqtt_lwt_topic" key in Storage reads it;
// - and applied: the MQTT component's will topic is "probe/will".
// Cheapest wrong change: answering success without applying the edit, which
// fails the stored-value assertion.
void test_a_will_topic_edit_is_saved_when_the_availability_topic_was_generated() {
    Boot b(willOffMqtt());
    TEST_ASSERT_NOT_NULL(b.providers.mqtt);

    const String response = b.post(b.providers.mqtt, "mqtt_settings", "lwt_topic", "probe/will");

    TEST_ASSERT_TRUE_MESSAGE(succeeded(response),
        "the page refused the Last Will topic though no topic was named in the code");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("probe/will",
        b.storage->getString("mqtt_lwt_topic", "<nothing stored>").c_str(),
        "the edit was answered with success but not stored");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("probe/will", b.mqtt->getConfig().lwtTopic.c_str(),
        "the edit was answered with success but not applied");
}

// Will turned on first.
// Given that same application (Last Will off, no availability topic, booted),
// When a person turns the Last Will on and then sets its topic to
//      "probe/will" on the MQTT card,
// Then the page answers success, "probe/will" is stored, and after the next
//      connection HomeAssistant's discovery documents name "probe/will".
//
// Clauses, each with what fails if a change gets it wrong:
// - same application: Boot(willOffMqtt()) (setup), one sensor so there is a
//   discovery document to read;
// - Last Will turned on first: the "lwt_enabled" post, checked to succeed;
// - the topic edit answers success: the first assertion on its response;
// - "probe/will" stored: the "mqtt_lwt_topic" key in Storage;
// - after the next connection: a connection event, then the sensor's
//   discovery document parsed; its "avty_t" is "probe/will";
// - the will stays there after that connection: the MQTT component's will
//   topic is still "probe/will".
// Cheapest wrong change: accepting and storing the edit while HomeAssistant
// keeps its generated topic, which fails the "avty_t" assertion.
void test_a_will_turned_on_then_edited_reaches_the_discovery_documents() {
    Boot b(willOffMqtt());
    TEST_ASSERT_NOT_NULL(b.providers.mqtt);
    b.ha->addSensor("s1", "Sensor 1");

    TEST_ASSERT_TRUE_MESSAGE(succeeded(b.post(b.providers.mqtt, "mqtt_settings", "lwt_enabled", "true")),
        "the page refused to turn the Last Will on");
    const String response = b.post(b.providers.mqtt, "mqtt_settings", "lwt_topic", "probe/will");

    TEST_ASSERT_TRUE_MESSAGE(succeeded(response),
        "the page refused the Last Will topic though no topic was named in the code");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("probe/will",
        b.storage->getString("mqtt_lwt_topic", "<nothing stored>").c_str(),
        "the edit was answered with success but not stored");

    const String payload = discoveryAfterConnect(b.core);
    TEST_ASSERT_FALSE_MESSAGE(payload.isEmpty(), "no discovery document was published after the connection");
    JsonDocument doc;
    TEST_ASSERT_EQUAL_MESSAGE(DeserializationError::Ok, deserializeJson(doc, payload.c_str()).code(),
                              "the discovery document is not valid JSON");
    const char* avty = doc["avty_t"];
    TEST_ASSERT_NOT_NULL_MESSAGE(avty, "the discovery document advertises no availability topic");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("probe/will", avty,
        "the discovery documents do not name the Last Will topic the page saved");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("probe/will", b.mqtt->getConfig().lwtTopic.c_str(),
        "the Last Will left the topic the page saved");
}

// Topic named in the code, still refused.
// Given an application whose code names the availability topic
//       "site/panel/alive" (HAConfig handed to the HomeAssistant constructor),
// When a person sets the Last Will topic to "probe/will" on the MQTT card,
// Then the page refuses and nothing is stored.
//
// Clauses, each with what fails if a change gets it wrong:
// - the code names the topic: NamedTopicBoot("site/panel/alive") (setup),
//   booted through the same loaders as Boot;
// - the page refuses: first assertion, the response is not success;
// - nothing stored: no "mqtt_lwt_topic" in Storage is "probe/will";
// - nothing applied: the MQTT will stays on "site/panel/alive".
// Cheapest wrong change: never marking any topic as the application's,
// which accepts the edit and fails the first assertion.
void test_a_will_topic_edit_is_refused_when_the_code_names_the_availability_topic() {
    NamedTopicBoot b("site/panel/alive");
    TEST_ASSERT_NOT_NULL(b.providers.mqtt);

    const String response = b.providers.mqtt->handleWebUIRequest(String("mqtt_settings"),
        String("/api/ui/action"), String("POST"), fieldValue("lwt_topic", "probe/will"));

    TEST_ASSERT_FALSE_MESSAGE(succeeded(response),
        "the page accepted a Last Will topic the application's code names");
    TEST_ASSERT_NOT_EQUAL_MESSAGE(0, strcmp("probe/will",
        b.storage->getString("mqtt_lwt_topic", "<nothing stored>").c_str()),
        "the edit was refused but stored anyway");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("site/panel/alive", b.mqtt->getConfig().lwtTopic.c_str(),
        "the edit was refused but the Last Will moved anyway");
}

// --- the getting-started guide's "add MQTT" and "add NTP" steps -----------------

namespace {

// Reads a file given from the repository's root, whichever directory the test
// program runs from: the working directory and its parents, then the
// directories above this source file.
bool readRepoFile(const char* rel, std::vector<std::string>& lines) {
    std::vector<std::string> bases = {"", "../", "../../", "../../../", "../../../../"};
    std::string here = __FILE__;
    for (size_t cut = here.rfind('/'); cut != std::string::npos && cut > 0; cut = here.rfind('/', cut - 1)) {
        bases.push_back(here.substr(0, cut + 1));
    }
    for (const std::string& base : bases) {
        std::ifstream in(base + rel);
        if (!in.good()) continue;
        std::string line;
        while (std::getline(in, line)) lines.push_back(line);
        return true;
    }
    return false;
}

// The lines, trimmed, of the first fenced code block of a page holding
// `marker`; empty when no block holds it.
std::vector<std::string> snippetHolding(const std::vector<std::string>& page, const char* marker) {
    std::vector<std::string> block;
    bool inside = false;
    bool found = false;
    for (const std::string& raw : page) {
        const size_t from = raw.find_first_not_of(" \t\r");
        const size_t to = raw.find_last_not_of(" \t\r");
        const std::string l = from == std::string::npos ? "" : raw.substr(from, to - from + 1);
        if (l.rfind("```", 0) == 0) {
            if (inside && found) return block;
            inside = !inside;
            block.clear();
            continue;
        }
        if (!inside) continue;
        block.push_back(l);
        if (l.find(marker) != std::string::npos) found = true;
    }
    return {};
}

bool holdsLine(const std::vector<std::string>& block, const std::string& line) {
    for (const std::string& l : block) if (l == line) return true;
    return false;
}

bool setsTheRemovedServerField(const std::vector<std::string>& block) {
    for (const std::string& l : block) {
        if (l.rfind("ntpConfig.server ", 0) == 0 || l.rfind("ntpConfig.server=", 0) == 0) return true;
    }
    return false;
}

// The two ways the NTP step may set its server, each run below as written.
const char* const kNtpAssign = "ntpConfig.servers = {\"pool.ntp.org\"};";
const char* const kNtpPush = "ntpConfig.servers.push_back(\"pool.ntp.org\");";

}  // namespace

// The guide's MQTT and NTP steps work.
// Given the code of the guide's "add MQTT" and "add NTP" steps (read from
//       docs/getting-started.md and, for the same steps, from
//       DomoticsCore-System/README.md; run after the system has begun),
// When it is compiled and run on the native stubs,
// Then it compiles, and both components have begun.
//
// Clauses, each with what fails if a change gets it wrong:
// - the guide's code is the code run here: the guide's MQTT snippet holds,
//   word for word, the four lines run below; its NTP snippet sets no
//   `ntpConfig.server` (a field NTPConfig lacks, so it does not compile) and
//   sets `ntpConfig.servers` by one of the two lines run below, beside the
//   NTPComponent and addComponent lines run below; the System README's same
//   steps likewise (its add line on `system.getCore()`);
// - after system.begin(): a minimal System begun first, asserted true;
//   minimal() adds neither MQTT nor NTP itself;
// - both adds accepted: addComponent returns true for each;
// - it compiles: this suite builds those lines against the real headers;
// - both have begun: after the system's next loop, "MQTT" and "NTP" are
//   found by name, active, with a successful last status (the base leaves
//   both inactive).
// Cheapest wrong change: fix the registry and leave the guide's NTP step
// on `ntpConfig.server`; the guide-text checks fail.
void test_the_guides_mqtt_and_ntp_steps_start_both_components() {
    const char* const mqttLines[] = {
        "MQTTConfig mqttConfig;",
        "mqttConfig.broker = \"192.168.1.100\";",
        "auto mqtt = std::make_unique<MQTTComponent>(mqttConfig);",
    };
    bool guideUsesPush = false;
    const char* const docs[][2] = {
        {"docs/getting-started.md", "domotics->getCore()"},
        {"DomoticsCore-System/README.md", "system.getCore()"},
    };
    for (const auto& doc : docs) {
        const std::string path = doc[0];
        const std::string coreCall = doc[1];
        std::vector<std::string> page;
        TEST_ASSERT_TRUE_MESSAGE(readRepoFile(path.c_str(), page), (path + " was not found").c_str());

        const std::vector<std::string> mqttStep = snippetHolding(page, "std::make_unique<MQTTComponent>(mqttConfig)");
        TEST_ASSERT_FALSE_MESSAGE(mqttStep.empty(), (path + " has no MQTT step").c_str());
        for (const char* line : mqttLines) {
            TEST_ASSERT_TRUE_MESSAGE(holdsLine(mqttStep, line),
                (path + "'s MQTT step does not hold the line this test runs: " + line).c_str());
        }
        TEST_ASSERT_TRUE_MESSAGE(holdsLine(mqttStep, coreCall + ".addComponent(std::move(mqtt));"),
            (path + "'s MQTT step does not add the component as this test does").c_str());

        const std::vector<std::string> ntpStep = snippetHolding(page, "std::make_unique<NTPComponent>(ntpConfig)");
        TEST_ASSERT_FALSE_MESSAGE(ntpStep.empty(), (path + " has no NTP step").c_str());
        TEST_ASSERT_FALSE_MESSAGE(setsTheRemovedServerField(ntpStep),
            (path + "'s NTP step sets ntpConfig.server, a field NTPConfig does not have").c_str());
        const bool assigns = holdsLine(ntpStep, kNtpAssign);
        const bool pushes = holdsLine(ntpStep, kNtpPush);
        TEST_ASSERT_TRUE_MESSAGE(assigns || pushes,
            (path + "'s NTP step does not set the server through a line this test runs").c_str());
        TEST_ASSERT_TRUE(holdsLine(ntpStep, "NTPConfig ntpConfig;"));
        TEST_ASSERT_TRUE(holdsLine(ntpStep, "auto ntp = std::make_unique<NTPComponent>(ntpConfig);"));
        TEST_ASSERT_TRUE_MESSAGE(holdsLine(ntpStep, coreCall + ".addComponent(std::move(ntp));"),
            (path + "'s NTP step does not add the component as this test does").c_str());
        if (path == "docs/getting-started.md") guideUsesPush = pushes && !assigns;
    }

    auto domotics = std::make_unique<System>(SystemConfig::minimal());
    TEST_ASSERT_TRUE(domotics->begin());

    // After system.begin(): the guide's MQTT step.
    MQTTConfig mqttConfig;
    mqttConfig.broker = "192.168.1.100";
    auto mqtt = std::make_unique<MQTTComponent>(mqttConfig);
    TEST_ASSERT_TRUE(domotics->getCore().addComponent(std::move(mqtt)));

    // The guide's NTP step, with the server line the guide holds.
    NTPConfig ntpConfig;
    if (guideUsesPush) {
        ntpConfig.servers.push_back("pool.ntp.org");
    } else {
        ntpConfig.servers = {"pool.ntp.org"};
    }
    auto ntp = std::make_unique<NTPComponent>(ntpConfig);
    TEST_ASSERT_TRUE(domotics->getCore().addComponent(std::move(ntp)));

    domotics->loop();

    IComponent* mqttFound = domotics->getCore().getComponent("MQTT");
    IComponent* ntpFound = domotics->getCore().getComponent("NTP");
    TEST_ASSERT_NOT_NULL_MESSAGE(mqttFound, "the guide's MQTT component is not registered");
    TEST_ASSERT_NOT_NULL_MESSAGE(ntpFound, "the guide's NTP component is not registered");
    TEST_ASSERT_TRUE_MESSAGE(mqttFound->isActive(), "the guide's MQTT component never began");
    TEST_ASSERT_TRUE_MESSAGE(ntpFound->isActive(), "the guide's NTP component never began");
    TEST_ASSERT_EQUAL(ComponentStatus::Success, mqttFound->getLastStatus());
    TEST_ASSERT_EQUAL(ComponentStatus::Success, ntpFound->getLastStatus());

    domotics->getCore().shutdown();
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_the_fixture_persists_across_boots);
    RUN_TEST(test_a_stored_empty_client_id_keeps_the_compiled_one);
    RUN_TEST(test_a_cleared_username_stays_cleared);
    RUN_TEST(test_a_cleared_manufacturer_stays_cleared);
    RUN_TEST(test_the_will_follows_two_renames_across_a_reboot);
    RUN_TEST(test_stored_empty_identity_values_keep_the_compiled_ones);
    RUN_TEST(test_a_rename_survives_a_webui_settings_save);
    RUN_TEST(test_the_system_ntp_fields_reach_the_component);
    RUN_TEST(test_the_system_ntp_defaults_are_the_component_defaults);
    RUN_TEST(test_mqtt_card_edits_survive_a_reboot);
    RUN_TEST(test_ha_card_edits_survive_a_reboot);
    RUN_TEST(test_ota_card_edits_survive_a_reboot);
    RUN_TEST(test_a_will_topic_edit_is_saved_when_the_availability_topic_was_generated);
    RUN_TEST(test_a_will_turned_on_then_edited_reaches_the_discovery_documents);
    RUN_TEST(test_a_will_topic_edit_is_refused_when_the_code_names_the_availability_topic);
    RUN_TEST(test_the_guides_mqtt_and_ntp_steps_start_both_components);
    return UNITY_END();
}

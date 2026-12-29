#ifndef DOMOTICS_CORE_SYSTEM_H
#define DOMOTICS_CORE_SYSTEM_H

/**
 * @file System.h
 * @brief Complete ready-to-use system orchestrator for DomoticsCore.
 * 
 * This is the "batteries included" component that provides automatic
 * WiFi connection, LED status visualization, remote console, state management,
 * and component orchestration.
 * 
 * @example DomoticsCore-System/examples/Minimal/src/main.cpp
 * @example DomoticsCore-System/examples/Standard/src/main.cpp
 * @example DomoticsCore-System/examples/FullStack/src/main.cpp
 */

#include <DomoticsCore/Core.h>
#include <DomoticsCore/Uptime.h>   // #547: the uptime past the 32-bit wrap
#include <DomoticsCore/LED.h>
#include <DomoticsCore/RemoteConsole.h>
#include <DomoticsCore/Wifi.h>
#include <DomoticsCore/Logger.h>
#include <DomoticsCore/Events.h>
#include <DomoticsCore/Platform_HAL.h>     // For HAL::getChipId()
#include <stdarg.h>                         // appendDiag (OBS-4)
#include <memory>                           // getBootDiagnostics' buffer (#302)
#include <new>                              // std::nothrow
// Platform_HAL.h provides: getFreeHeap(), getChipModel(), getChipId()

// System submodules
#include "SystemConfig.h"
#include "SystemPersistence.h"
#include "SystemWebUISetup.h"
#include "SystemTelemetry.h"
#include "SystemTelemetrySetup.h"

// Intentional deviation from Constitution IX (no #ifdef outside HAL):
// __has_include() enables the zero-config "just add components" developer experience.
// This is compile-time optional dependency detection, not platform-specific feature-flagging.
//
// 54 directives across the component: 22 here (initial includes, component
// registration, event orchestration, console commands), 16 in
// SystemPersistence.h and 16 in SystemWebUISetup.h. The count is worth keeping
// honest — it is the measure of how much of this component only exists in some
// builds, and the native suite exercises the arm where none of the optional
// components are present.

// Optional components - include if available
#if __has_include(<DomoticsCore/WebUI.h>)
#include <DomoticsCore/WebUI.h>
#endif

#if __has_include(<DomoticsCore/NTP.h>)
#include <DomoticsCore/NTP.h>
#include <DomoticsCore/NTPEvents.h>
#endif

#if __has_include(<DomoticsCore/Storage.h>)
#include <DomoticsCore/Storage.h>
#endif

#if __has_include(<DomoticsCore/MQTT.h>)
#include <DomoticsCore/MQTT.h>
#include <DomoticsCore/MQTTEvents.h>
#endif

#if __has_include(<DomoticsCore/OTA.h>)
#include <DomoticsCore/OTA.h>
#endif

#if __has_include(<DomoticsCore/SystemInfo.h>)
#include <DomoticsCore/SystemInfo.h>
#endif

#if __has_include(<DomoticsCore/HomeAssistant.h>)
#include <DomoticsCore/HomeAssistant.h>
#include <DomoticsCore/HAEvents.h>
#endif

#include <vector>
#include <functional>

#define LOG_SYSTEM "SYSTEM"

namespace DomoticsCore {

#if __has_include(<DomoticsCore/NTP.h>)
namespace SystemHelpers {
/** @brief The NTP configuration a System builds from its own config. */
inline Components::NTPConfig systemNtpConfig(const SystemConfig& config) {
    Components::NTPConfig ntp;
    if (!config.ntpServer.isEmpty()) {
        if (ntp.servers.empty()) ntp.servers.push_back(config.ntpServer);
        else ntp.servers[0] = config.ntpServer;
    }
    if (!config.ntpTimezone.isEmpty()) ntp.timezone = config.ntpTimezone;
    return ntp;
}
} // namespace SystemHelpers
#endif

/**
 * @brief Complete ready-to-use system
 * 
 * The developer only needs to:
 * 1. Configure via SystemConfig or use presets (minimal/standard/fullStack)
 * 2. Add their custom sensors/actuators
 * 3. Call begin() and loop()
 * 
 * Everything else is handled automatically!
 */
class System {
private:
    SystemConfig config;
    Core core;
    
    // Component references (owned by core)
    Components::LEDComponent* led = nullptr;
    Components::RemoteConsoleComponent* console = nullptr;
    Components::WifiComponent* wifi = nullptr;
    
    // WebUI providers (managed by SystemHelpers::WebUIProviders)
    SystemHelpers::WebUIProviders webUIProviders;
    
    // System state
    SystemState state = SystemState::BOOTING;
    std::vector<std::function<void(SystemState, SystemState)>> stateCallbacks;
    bool initialized = false;

    // OBS-5: the publisher, its sink wired when MQTT is present; the last death
    // as the crash topic says it; the boot count the persistence step produced.
    SystemHelpers::SystemTelemetry telemetry_;
    SystemHelpers::CrashSummary lastDeath_;
    uint32_t bootCount_ = 0;
    
public:
    System(const SystemConfig& cfg = SystemConfig()) : config(cfg) {}
    
    ~System() {
        webUIProviders.cleanup();
    }
    
    /**
     * @brief Initialize the system
     * @return true if initialization successful
     */
    bool begin() {
        // The first act: what the last death left in RTC, before any component
        // runs. Held until the post-init steps have persisted it.
        FlightRecorder::instance().begin(true);
        if (initialized) {
            DLOG_W(LOG_SYSTEM, "System already initialized");
            return true;
        }
        
        printBanner();
        autoDetectModel();
        state = SystemState::BOOTING;
        
        registerComponents();
        if (!core.begin()) {
            DLOG_E(LOG_SYSTEM, "Core initialization failed!");
            setState(SystemState::ERROR);
            return false;
        }
        runPostInitSteps();
        armLoopWatchdog();

        setState(SystemState::READY);
        printReadyBanner();
        initialized = true;
        return true;
    }
    
    /** @brief Each step after core.begin() runs only with at least this much free heap. */
    static constexpr uint32_t MIN_HEAP_POST_INIT = 3072;

    /**
     * @brief Main loop - call this in Arduino loop()
     */
    void loop() {
        core.loop();
        HAL::Platform::feedLoopWatchdog();   // OBS-7: a loop that stops reaching here is the hang
        telemetryTick();                     // OBS-5: one sample per interval, when MQTT is up
    }
    
    // ========== Accessors ==========
    
    Core& getCore() { return core; }
    SystemState getState() const { return state; }
    Components::RemoteConsoleComponent* getConsole() { return console; }
    Components::WifiComponent* getWiFi() { return wifi; }
    /** @brief The last death as the crash topic says it (OBS-5); filled by begin(). */
    const SystemHelpers::CrashSummary& lastDeath() const { return lastDeath_; }
    const SystemHelpers::SystemTelemetry& telemetry() const { return telemetry_; }
    
    void onStateChange(std::function<void(SystemState, SystemState)> callback) {
        if (stateCallbacks.size() >= 8) {
            DLOG_W(LOG_SYSTEM, "Max state callbacks reached (8), ignoring");
            return;
        }
        stateCallbacks.push_back(callback);
    }
    
    void registerCommand(const String& name, std::function<String(const String&)> handler) {
        if (console) console->registerCommand(name, handler);
    }
    
private:
    // ========== Initialization Helpers ==========

    void registerComponents() {
        registerLEDComponent();
        registerStorageComponent();
        registerWifiComponent();
        registerConsoleComponent();
        registerOptionalComponents();
    }

    template <typename Step>
    static void ifHeapAllows(const char* skipped, Step step) {
        if (HAL::getFreeHeap() >= MIN_HEAP_POST_INIT) {
            step();
        } else {
            DLOG_W(LOG_SYSTEM, "Low heap (%u), skipping %s", (unsigned)HAL::getFreeHeap(), skipped);
        }
    }

    void runPostInitSteps() {
        ifHeapAllows("config loading", [this] { SystemHelpers::loadAllConfigs(core, config, wifi); });
        ifHeapAllows("WebUI providers", [this] {
            SystemHelpers::setupWebUIProviders(core, config, webUIProviders, wifi, console);
        });
        ifHeapAllows("event orchestration", [this] { setupEventOrchestration(); });
        ifHeapAllows("boot diagnostics", [this] { initBootDiagnosticsPersistence(); });
        // What the crash topic will say, read while the promoted record is still
        // the one on record; bootCount_ says whether the persistence step ran.
        SystemHelpers::captureLastDeath(core, config, bootCount_ != 0, lastDeath_);
        // Persisted or not, the promoted record has had its chance: the fresh one takes RTC now.
        FlightRecorder::instance().acknowledge();
    }

    // ESP32 only in effect: the Arduino core leaves loopTask off the task watchdog,
    // so a stuck loop() would hang forever. loop() feeds it; expiry panics, hence a core dump.
    void armLoopWatchdog() {
        if (config.loopWatchdogSeconds == 0) return;
        if (HAL::Platform::enableLoopWatchdog(config.loopWatchdogSeconds)) {
            DLOG_I(LOG_SYSTEM, "Loop watchdog armed: %lu s", (unsigned long)config.loopWatchdogSeconds);
        } else if (HAL::Platform::supportsLoopWatchdog()) {
            DLOG_W(LOG_SYSTEM, "Loop watchdog requested (%lu s) but did not arm", (unsigned long)config.loopWatchdogSeconds);
        }
    }
    
    void printBanner() {
        DLOG_I(LOG_SYSTEM, "========================================");
        DLOG_I(LOG_SYSTEM, "DomoticsCore System");
        DLOG_I(LOG_SYSTEM, "Device: %s v%s", config.deviceName.c_str(), config.firmwareVersion.c_str());
        DLOG_I(LOG_SYSTEM, "========================================");
    }
    
    void autoDetectModel() {
        if (config.model.isEmpty()) {
            config.model = HAL::getChipModel();
            DLOG_I(LOG_SYSTEM, "Auto-detected model: %s", config.model.c_str());
        }
        DLOG_I(LOG_SYSTEM, "Manufacturer: %s, Model: %s", config.manufacturer.c_str(), config.model.c_str());
    }
    
    void registerLEDComponent() {
        if (!config.enableLED) return;

        // BUG-23: register only. Do not call led->begin() here.
        //
        // ComponentRegistry::initializeAll() skips any component that is already
        // successfully initialised and active — and that skip is what made the
        // early call harmful rather than merely redundant. The skipped branch is
        // the only place dc_setEventBus() and dc_setCore() are ever called,
        // so a component initialised here never received them and ran for the
        // whole life of the device with both pointers null.
        //
        // It went unnoticed because LEDComponent happens not to use either. It
        // would not stay unnoticed: eventBus() dereferences the pointer with no
        // null check, and the on<T>() helper silently returns 0 instead of
        // subscribing. The first LED event published or consumed would have hit
        // one or the other.
        //
        // Registering and letting core.begin() do the rest restores the
        // injection, in the order Constitution XIII describes.
        auto ledPtr = std::make_unique<Components::LEDComponent>();
        led = ledPtr.get();
        led->addSingleLED(config.ledPin, "status", 255, !config.ledActiveHigh);
        core.addComponent(std::move(ledPtr));
        DLOG_I(LOG_SYSTEM, "LED component registered");
    }
    
    void registerStorageComponent() {
#if __has_include(<DomoticsCore/Storage.h>)
        if (!config.enableStorage) return;
        
        Components::StorageConfig storageConfig;
        storageConfig.namespace_name = config.storageNamespace;
        core.addComponent(std::make_unique<Components::StorageComponent>(storageConfig));
        DLOG_I(LOG_SYSTEM, "✓ Storage component registered (namespace: %s)", config.storageNamespace.c_str());
#else
        if (config.enableStorage) {
            DLOG_W(LOG_SYSTEM, "⚠️  Storage requested but library not installed");
        }
#endif
    }
    
    void registerWifiComponent() {
        auto wifiPtr = std::make_unique<Components::WifiComponent>(config.wifiSSID, config.wifiPassword);
        wifi = wifiPtr.get();
        
        if (config.wifiSSID.isEmpty() && config.wifiAutoConfig) {
            String apSSID = config.wifiAPSSID;
            if (apSSID.isEmpty()) apSSID = SystemHelpers::defaultApSsid(config.deviceName);
            wifi->enableAP(apSSID, config.wifiAPPassword);
            DLOG_I(LOG_SYSTEM, "✓ WiFi AP mode enabled: %s", apSSID.c_str());
        } else if (!config.wifiSSID.isEmpty() &&
                   (config.wifiRescueAPDelay > 0 || !config.wifiAPPassword.isEmpty())) {
            // The rescue AP's name and password, held with the AP left off:
            // with a password, even at a delay of 0, so a delay set later
            // from the page, or stored, finds them. No mode update: the AP
            // stays off.
            wifi->setAPCredentials(config.wifiAPSSID.isEmpty() ? SystemHelpers::defaultApSsid(config.deviceName)
                                                               : config.wifiAPSSID,
                                   config.wifiAPPassword);
        }
        wifi->setRescueAPDelay(config.wifiRescueAPDelay);
        
        core.addComponent(std::move(wifiPtr));
        DLOG_I(LOG_SYSTEM, "✓ WiFi component configured");
    }
    
    void registerConsoleComponent() {
        if (!config.enableConsole) return;
        
        Components::RemoteConsoleConfig consoleConfig;
        consoleConfig.port = config.consolePort;
        consoleConfig.maxClients = config.consoleMaxClients;
        consoleConfig.defaultLogLevel = config.defaultLogLevel;
        if (!config.consolePassword.isEmpty()) {
            consoleConfig.requireAuth = true;
            consoleConfig.password = config.consolePassword;
        }
        
        auto consolePtr = std::make_unique<Components::RemoteConsoleComponent>(consoleConfig);
        console = consolePtr.get();
        
        console->registerCommand("status", [this](const String&) { return getSystemStatus(); });
        console->registerCommand("wifi", [this](const String&) { return getWiFiStatus(); });
        console->registerCommand("storage", [this](const String& args) { return getStorageContents(args); });
        console->registerCommand("bootdiag", [this](const String&) { return getBootDiagnostics(); });
#if DOMOTICS_ENABLE_CRASH_COMMANDS
        // OBS-3: die on purpose so the next boot's record can be checked; OBS-4
        // adds three the firmware survives (nothrow, squeeze, release).
        // Never in a shipped build (SEC-4): the flag lives in test environments only.
        console->registerCommand("crash", [](const String& args) -> String {
            const bool survived = HAL::Platform::crashKindSurvives(args.c_str());
            if (HAL::Platform::crashForTest(args.c_str())) return String(survived ? "done: " : "crashing: ") + args;
            return String("usage: crash abort|oom|null|swdt|hwdt|hang|nothrow|squeeze|release");
        });
#endif
        
        core.addComponent(std::move(consolePtr));
        DLOG_I(LOG_SYSTEM, "✓ RemoteConsole enabled (port %d)", config.consolePort);
    }
    
    void registerOptionalComponents() {
        registerWebUIComponent();
        registerNTPComponent();
        registerMQTTAndHAComponents();
        registerOTAComponent();
        registerSystemInfoComponent();
    }
    
    void registerWebUIComponent() {
#if __has_include(<DomoticsCore/WebUI.h>)
        if (!config.enableWebUI) return;
        
        Components::WebUIConfig webuiConfig;
        webuiConfig.port = config.webUIPort;
        webuiConfig.setDeviceName(config.deviceName.c_str());
        core.addComponent(std::make_unique<Components::WebUIComponent>(webuiConfig));
        DLOG_I(LOG_SYSTEM, "✓ WebUI component added (port %d)", config.webUIPort);
#else
        if (config.enableWebUI) DLOG_W(LOG_SYSTEM, "⚠️  WebUI requested but library not installed");
#endif
    }
    
    void registerNTPComponent() {
#if __has_include(<DomoticsCore/NTP.h>)
        if (!config.enableNTP) return;
        core.addComponent(std::make_unique<Components::NTPComponent>(SystemHelpers::systemNtpConfig(config)));
        DLOG_I(LOG_SYSTEM, "✓ NTP component added");
#else
        if (config.enableNTP) DLOG_W(LOG_SYSTEM, "⚠️  NTP requested but library not installed");
#endif
    }
    
    void registerMQTTAndHAComponents() {
#if __has_include(<DomoticsCore/MQTT.h>)
        if (!config.enableMQTT) return;
        
        Components::MQTTConfig mqttConfig;
        mqttConfig.broker = config.mqttBroker;
        mqttConfig.port = config.mqttPort;
        mqttConfig.username = config.mqttUser;
        mqttConfig.password = config.mqttPassword;
        mqttConfig.clientId = config.mqttClientId;
        mqttConfig.useTLS = config.mqttUseTLS;
        mqttConfig.caCert = config.mqttCaCert;
        mqttConfig.enabled = true;
        core.addComponent(std::make_unique<Components::MQTTComponent>(mqttConfig));
        DLOG_I(LOG_SYSTEM, "✓ MQTT component added");
        
#if __has_include(<DomoticsCore/HomeAssistant.h>)
        if (config.enableHomeAssistant) {
            using namespace Components::HomeAssistant;
            HAConfig haConfig;
            HA::setField(haConfig.deviceName, config.deviceName.c_str(), HA::MAX_DEVICE_NAME);
            HA::setField(haConfig.swVersion, config.firmwareVersion.c_str(), HA::MAX_SW_VERSION);
            HA::setField(haConfig.manufacturer, config.manufacturer.c_str(), HA::MAX_MANUFACTURER);
            HA::setField(haConfig.model, config.model.c_str(), HA::MAX_MODEL);
            // nodeId: copy, lowercase, replace spaces with underscores; the
            // component then replaces what Home Assistant refuses (HA::cleanNodeId)
            HA::setField(haConfig.nodeId, config.deviceName.c_str(), HA::MAX_NODE_ID);
            for (size_t i = 0; haConfig.nodeId[i]; i++) {
                if (haConfig.nodeId[i] == ' ') haConfig.nodeId[i] = '_';
                else haConfig.nodeId[i] = tolower((unsigned char)haConfig.nodeId[i]);
            }
            core.addComponent(std::make_unique<HomeAssistantComponent>(haConfig));
            DLOG_I(LOG_SYSTEM, "✓ HomeAssistant component added (nodeId: %s)", haConfig.nodeId);
        }
#endif
#else
        if (config.enableMQTT) DLOG_W(LOG_SYSTEM, "⚠️  MQTT requested but library not installed");
#endif
    }
    
    void registerOTAComponent() {
#if __has_include(<DomoticsCore/OTA.h>)
        if (!config.enableOTA) return;
        Components::OTAConfig otaConfig;
        otaConfig.firmwareVersion = config.firmwareVersion;  // a manifest is compared with it (#524)
        core.addComponent(std::make_unique<Components::OTAComponent>(otaConfig));
        DLOG_I(LOG_SYSTEM, "✓ OTA component added");
#else
        if (config.enableOTA) DLOG_W(LOG_SYSTEM, "⚠️  OTA requested but library not installed");
#endif
    }
    
    void registerSystemInfoComponent() {
#if __has_include(<DomoticsCore/SystemInfo.h>)
        if (!config.enableSystemInfo) return;
        
        Components::SystemInfoConfig sysInfoConfig;
        sysInfoConfig.deviceName = config.deviceName;
        sysInfoConfig.manufacturer = config.manufacturer;
        sysInfoConfig.firmwareVersion = config.firmwareVersion;
        core.addComponent(std::make_unique<Components::SystemInfoComponent>(sysInfoConfig));
        DLOG_I(LOG_SYSTEM, "✓ SystemInfo component added");
#else
        if (config.enableSystemInfo) DLOG_W(LOG_SYSTEM, "⚠️  SystemInfo requested but library not installed");
#endif
    }
    
    // ========== Boot Diagnostics Persistence ==========
    
    /**
     * @brief Initialize boot diagnostics persistence via Storage
     * 
     * Loads boot_count from Storage, increments it, saves back,
     * and updates SystemInfo component with the value.
     */
    void initBootDiagnosticsPersistence() {
#if __has_include(<DomoticsCore/Storage.h>) && __has_include(<DomoticsCore/SystemInfo.h>)
        if (!config.enableStorage || !config.enableSystemInfo) return;
        
        auto* storage = core.getComponent<Components::StorageComponent>("Storage");
        auto* sysInfo = core.getComponent<Components::SystemInfoComponent>("System Info");
        
        if (!storage || !sysInfo) {
            DLOG_W(LOG_SYSTEM, "Boot diagnostics: Storage or SystemInfo not available");
            return;
        }
        
        uint32_t bootCount = SystemHelpers::persistBootDiagnostics(*storage, *sysInfo);
        bootCount_ = bootCount;
        DLOG_I(LOG_SYSTEM, "Boot #%u persisted (Reset: %s)",
               bootCount, sysInfo->getBootDiagnostics().getResetReasonString().c_str());
#endif
    }
    
    // ========== Event Orchestration ==========
    
    void setupEventOrchestration() {
        DLOG_I(LOG_SYSTEM, "Setting up component event orchestration...");
        
        // WiFi → MQTT
#if __has_include(<DomoticsCore/MQTT.h>)
        auto* mqttComp = core.getComponent<Components::MQTTComponent>("MQTT");
        if (mqttComp && wifi) {
            // MQTT switched off (in the page, or stored off) stays off: WiFi
            // coming back is no reason to open a session the user closed.
            // connect() itself still connects whoever calls it.
            core.getEventBus().subscribe(WifiEvents::EVENT_STA_CONNECTED, [mqttComp](const void* payload) {
                if (payload && *static_cast<const bool*>(payload)) {
                    if (!mqttComp->getConfig().enabled) {
                        DLOG_I(LOG_SYSTEM, "📶 WiFi connected, MQTT switched off → no connection");
                        return;
                    }
                    // #578: MQTT's own reconnection already tried in this turn
                    // (components loop before events are dispatched). A second
                    // attempt now would block the loop again before it feeds
                    // the watchdog; the reconnection timer tries next.
                    if (mqttComp->attemptedThisTurn()) {
                        DLOG_I(LOG_SYSTEM, "📶 WiFi connected, MQTT already tried this turn → next retry");
                        return;
                    }
                    DLOG_I(LOG_SYSTEM, "📶 WiFi connected → triggering MQTT connection");
                    mqttComp->connect();
                }
            });
            DLOG_I(LOG_SYSTEM, "✓ WiFi → MQTT orchestration configured");

            if (wifi->isSTAConnected() && mqttComp->getConfig().enabled) {
                DLOG_I(LOG_SYSTEM, "📶 WiFi already connected → triggering MQTT");
                mqttComp->connect();
            }
        }
        if (mqttComp) SystemHelpers::setupTelemetry(core, config, telemetry_, lastDeath_, mqttComp);
#endif
        
        // NTP event logging
#if __has_include(<DomoticsCore/NTP.h>)
        auto* ntpComp = core.getComponent<Components::NTPComponent>("NTP");
        if (ntpComp && wifi) {
            core.getEventBus().subscribe(NTPEvents::EVENT_SYNCED, [](const void*) {
                DLOG_I(LOG_SYSTEM, "NTP time synchronized");
            });
            DLOG_I(LOG_SYSTEM, "NTP event monitoring configured");
        }
#endif
        
        // HA event logging
#if __has_include(<DomoticsCore/MQTT.h>) && __has_include(<DomoticsCore/HomeAssistant.h>)
        auto* haComp = core.getComponent<Components::HomeAssistant::HomeAssistantComponent>("HomeAssistant");
        if (haComp) {
            core.getEventBus().subscribe(HAEvents::EVENT_DISCOVERY_PUBLISHED, [](const void* payload) {
                int count = payload ? *static_cast<const int*>(payload) : 0;
                DLOG_I(LOG_SYSTEM, "Home Assistant discovery published (%d entities)", count);
            });
            DLOG_I(LOG_SYSTEM, "MQTT -> HomeAssistant orchestration configured");
            if (telemetry_.enabled()) SystemHelpers::registerTelemetryEntities(haComp, telemetry_);
        }
#endif
    }

    // ========== Telemetry (OBS-5) ==========

    void telemetryTick() {
#if __has_include(<DomoticsCore/MQTT.h>)
        SystemHelpers::telemetryTick(telemetry_, wifi, bootCount_, core.getEventBus());
#endif
    }
    
    void printReadyBanner() {
        DLOG_I(LOG_SYSTEM, "========================================");
        DLOG_I(LOG_SYSTEM, "System Ready!");
        if (wifi) {
            String ip = wifi->getLocalIP();
            if (wifi->isSTAConnected()) {
                DLOG_I(LOG_SYSTEM, "WiFi: %s", wifi->getSSID().c_str());
                DLOG_I(LOG_SYSTEM, "IP: %s", ip.c_str());
            } else if (wifi->isAPEnabled()) {
                DLOG_I(LOG_SYSTEM, "WiFi: AP Mode - %s", wifi->getAPSSID().c_str());
                DLOG_I(LOG_SYSTEM, "IP: %s", ip.c_str());
            }
            if (config.enableConsole) {
                DLOG_I(LOG_SYSTEM, "Telnet: telnet %s %d", ip.c_str(), config.consolePort);
            }
            if (config.enableWebUI) {
                DLOG_I(LOG_SYSTEM, "WebUI: http://%s:%d", ip.c_str(), config.webUIPort);
            }
        }
        DLOG_I(LOG_SYSTEM, "========================================");
    }
    
    // ========== State Management ==========
    
    void setState(SystemState newState) {
        if (newState == state) return;
        
        SystemState oldState = state;
        state = newState;
        
        DLOG_I(LOG_SYSTEM, "State: %s → %s", systemStateToString(oldState), systemStateToString(newState));
        updateLEDPattern(newState);
        
        for (auto& callback : stateCallbacks) {
            callback(oldState, newState);
        }
    }
    
    void updateLEDPattern(SystemState state) {
        if (!led) return;
        
        switch (state) {
            case SystemState::BOOTING:
                led->setLEDEffect("status", Components::LEDEffect::Blink, 200);
                break;
            case SystemState::WIFI_CONNECTING:
                led->setLEDEffect("status", Components::LEDEffect::Blink, 1000);
                break;
            case SystemState::WIFI_CONNECTED:
                led->setLEDEffect("status", Components::LEDEffect::Pulse, 2000);
                break;
            case SystemState::SERVICES_STARTING:
                led->setLEDEffect("status", Components::LEDEffect::Fade, 1500);
                break;
            case SystemState::READY:
                led->setLEDEffect("status", Components::LEDEffect::Breathing, 3000);
                break;
            case SystemState::ERROR:
                led->setLEDEffect("status", Components::LEDEffect::Blink, 300);
                break;
            case SystemState::OTA_UPDATE:
                led->setLED("status", Components::LEDColor::White(), 255);
                break;
            case SystemState::SHUTDOWN:
                led->setLED("status", Components::LEDColor::Off(), 0);
                break;
        }
    }
    
    // ========== Console Commands ==========
    
    String getSystemStatus() {
        char buf[256];
        snprintf(buf, sizeof(buf),
                 "System Status:\n"
                 "  Device: %s v%s\n"
                 "  Uptime: %lus\n"
                 "  Free Heap: %lu bytes\n"
                 "  State: %s\n",
                 config.deviceName.c_str(), config.firmwareVersion.c_str(),
                 (unsigned long)Uptime::seconds(),
                 (unsigned long)HAL::getFreeHeap(),
                 systemStateToString(state));
        return String(buf);
    }
    
    String getWiFiStatus() {
        return wifi ? wifi->getDetailedStatus() : "WiFi Status: Not initialized\n";
    }
    
    String getStorageContents(const String& args) {
#if __has_include(<DomoticsCore/Storage.h>)
        auto* storage = core.getComponent<Components::StorageComponent>("Storage");
        if (!storage) return "Storage: Not available\n";
        return storage->dumpContents();
#else
        return "Storage: Not compiled in\n";
#endif
    }
    
    // The text is built on the heap: the console runs this from loop(), on the
    // ESP8266's 4 KB cont stack, where a 1 KB local buffer took a quarter of it
    // (#302). The returned String needs that much heap anyway.
    String getBootDiagnostics() {
        constexpr size_t BOOT_DIAG_LEN = 1024;
        std::unique_ptr<char[]> text(new (std::nothrow) char[BOOT_DIAG_LEN]);
        if (!text) return String("Boot Diagnostics: out of memory\n");
        char* buf = text.get();
        FlightRecorder& rec = FlightRecorder::instance();
        size_t pos = rec.format(buf, BOOT_DIAG_LEN);
        if (rec.hasPromotedRecord()) {
            // The marker is an index into this build's initialization order; say whose.
            const uint16_t ph = rec.promoted().phase();
            const char* who = core.componentNameAtInitIndex(ph & 0xFF);
            if (ph == FlightRecorder::PHASE_EVENT_DISPATCH) who = "event dispatch";
            appendDiag(buf, BOOT_DIAG_LEN, pos, "  phase %u = %s%s\n", (unsigned)ph,
                       who ? who : (ph == FlightRecorder::PHASE_IDLE ? "idle" : "?"),
                       (ph & FlightRecorder::PHASE_INIT) ? " (during begin())" : "");
        }
        // OBS-4: survived failures of this run, readable without a reboot.
        uint32_t fails = 0, lastFailSize = 0;
        rec.failedAllocSnapshot(fails, lastFailSize);
        if (fails > 0) {
            appendDiag(buf, BOOT_DIAG_LEN, pos, "  this boot: failed allocs %lu, last %lu B\n",
                       (unsigned long)fails, (unsigned long)lastFailSize);
        }
#if __has_include(<DomoticsCore/SystemInfo.h>)
        auto* sysInfo = core.getComponent<Components::SystemInfoComponent>("System Info");
        if (!sysInfo) {
            appendDiag(buf, BOOT_DIAG_LEN, pos, "Boot Diagnostics: SystemInfo not available\n");
        } else {
            pos += sysInfo->formatBootDiagnostics(buf + pos, BOOT_DIAG_LEN - pos);
            if (pos >= BOOT_DIAG_LEN) pos = BOOT_DIAG_LEN - 1;
        }
#else
        appendDiag(buf, BOOT_DIAG_LEN, pos, "Boot Diagnostics: SystemInfo not compiled in\n");
#endif
#if __has_include(<DomoticsCore/Storage.h>) && __has_include(<DomoticsCore/SystemInfo.h>)
        auto* storage = core.getComponent<Components::StorageComponent>("Storage");
        if (storage) {
            pos += SystemHelpers::formatPersistedBootDiagnostics(*storage, buf + pos, BOOT_DIAG_LEN - pos);
            if (pos >= BOOT_DIAG_LEN) pos = BOOT_DIAG_LEN - 1;
        }
#endif
        if (pos >= BOOT_DIAG_LEN - 1) memcpy(buf + BOOT_DIAG_LEN - 5, "...\n", 5);   // cut, and say so
        return String(buf);
    }

    // snprintf reports the length it wanted, not what it wrote: clamp the
    // cursor after every append or `len - pos` wraps (OBS-4 review).
    static void appendDiag(char* buf, size_t len, size_t& pos, const char* fmt, ...) {
        if (pos >= len - 1) return;
        va_list args;
        va_start(args, fmt);
        int n = vsnprintf(buf + pos, len - pos, fmt, args);
        va_end(args);
        if (n > 0) pos += static_cast<size_t>(n) < len - pos ? static_cast<size_t>(n) : len - pos - 1;
    }
};

} // namespace DomoticsCore

#endif // DOMOTICS_CORE_SYSTEM_H

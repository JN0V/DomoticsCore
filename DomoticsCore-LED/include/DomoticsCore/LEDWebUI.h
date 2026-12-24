#pragma once

#include <DomoticsCore/Platform_HAL.h>
#include <DomoticsCore/IWebUIProvider.h>
#include <DomoticsCore/LED.h>
#include <ArduinoJson.h>
#include <DomoticsCore/BaseWebUIComponents.h>

namespace DomoticsCore {
namespace Components {

// Simple WebUI provider wrapper for LEDComponent
class LEDWebUI : public CachingWebUIProvider {
private:
    LEDComponent* led; // non-owning
    // The page's controls, for the selected LED. They are read from the LED
    // (syncFromSelected) whenever the page shows or drives it, so the page
    // shows the LED as it is; the defaults below are what a LED no code has
    // lit shows: off, and switched on at 128, Solid.
    size_t selected = 0;
    bool enabled = false;
    uint8_t brightness = 128;
    LEDEffect effect = LEDEffect::Solid;

    // What the page last set on each LED. A LED still as the page left it
    // shows the page's own settings, which the LED alone cannot tell (an
    // effect kept while off, an effect held at brightness 0); a LED changed
    // since, by code, shows what it does.
    struct PageSetting {
        bool set = false;
        bool enabled = false;
        uint8_t brightness = 128;
        LEDEffect effect = LEDEffect::Solid;
    };
    std::vector<PageSetting> settings_;

    // Cached LED names for context building
    mutable std::vector<String> cachedNames_;
    mutable bool namesCached_ = false;

    // Adding the page changes no LED: it only reads the first one.
    void ensureInitialized() {
        syncFromSelected();
    }

    static bool isDark(const LEDColor& c) { return c.red == 0 && c.green == 0 && c.blue == 0; }

    // Whether the LED is in the state applyOutput() leaves for this setting.
    static bool matches(const PageSetting& p, const LEDState& s) {
        if (!p.enabled) {
            return isDark(s.currentColor) && s.brightness == 0 && s.effect == LEDEffect::Solid;
        }
        LEDEffect running = (p.effect != LEDEffect::Solid && p.brightness > 0) ? p.effect : LEDEffect::Solid;
        return s.enabled && s.currentColor.red == 255 && s.currentColor.green == 255 &&
               s.currentColor.blue == 255 && s.brightness == p.brightness && s.effect == running;
    }

    // Set the page's controls from the selected LED; the LED is not touched.
    void syncFromSelected() {
        if (!led) return;
        LEDState s;
        if (!led->getLEDState(selected, s)) return;
        if (selected < settings_.size() && settings_[selected].set && matches(settings_[selected], s)) {
            const PageSetting& p = settings_[selected];
            enabled = p.enabled;
            brightness = p.brightness;
            effect = p.effect;
            return;
        }
        bool lit = !isDark(s.currentColor) && s.brightness > 0;
        if (s.enabled && lit) {
            enabled = true;
            brightness = s.brightness;
            effect = s.effect;
        } else {
            // Dark: shown off. A LED switched off by code keeps its
            // brightness for when the page switches it on; one never lit
            // keeps the page's.
            enabled = false;
            if (lit) brightness = s.brightness;
        }
    }

    // Remember what the page set on the selected LED.
    void recordSetting() {
        if (settings_.size() <= selected) settings_.resize(selected + 1);
        PageSetting& p = settings_[selected];
        p.set = true;
        p.enabled = enabled;
        p.brightness = brightness;
        p.effect = effect;
    }

    // Drive the selected LED's output to the page's state: off stays dark
    // whatever the effect (setLEDEffect would switch it on); on is white at
    // the page's brightness with its effect. setLED clears the effect, so
    // the effect is applied after it. At brightness 0 the LED stays dark:
    // setLEDEffect lifts a brightness of 0 to the LED's maximum, so the
    // effect is not started then; the page keeps it and starts it again
    // when the brightness is raised. What it sets is remembered for the LED.
    void applyOutput() {
        recordSetting();
        if (enabled) {
            led->setLED(selected, LEDColor::White(), brightness);
            if (effect != LEDEffect::Solid && brightness > 0) {
                led->setLEDEffect(selected, effect, 1000);
            }
        } else {
            led->setLED(selected, LEDColor::Off(), 0);
        }
    }

    std::vector<String> liveNames() const {
        std::vector<String> names = led->getLEDNames();
        if (names.empty()) {
            size_t count = led->getLEDCount();
            for (size_t i = 0; i < count; ++i) {
                names.push_back(String("LED_") + String(i));
            }
        }
        return names;
    }

    // The schema holds the names it was built with; when the live list has
    // moved on (addLED, rename), drop both caches so it is rebuilt.
    void refreshIfNamesChanged() {
        if (!led || !contextsCached_ || !namesCached_) return;
        if (liveNames() != cachedNames_) {
            namesCached_ = false;
            invalidateContextCache();
        }
    }

    const std::vector<String>& getCachedNames() const {
        if (!namesCached_ && led) {
            cachedNames_ = liveNames();
            namesCached_ = true;
        }
        return cachedNames_;
    }

public:
    explicit LEDWebUI(LEDComponent* comp) : led(comp) {}

    String getWebUIName() const override { return led ? led->metadata.name : String("LED"); }
    String getWebUIVersion() const override { return led ? led->metadata.version : String(); }

protected:
    void buildContexts(std::vector<WebUIContext>& contexts) override {
        if (!led) return;

        // Read the first LED's state, changing none
        ensureInitialized();

        // Status badge showing ON/OFF quickly at the top - placeholder values
        contexts.push_back(WebUIContext::statusBadge("led_status", "LED", "bulb-twotone")
            .withField(WebUIField("state", "State", WebUIFieldType::Status, "OFF"))
            .withRealTime(1000)
            .withCustomCss(R"(
                .status-indicator[data-context-id='led_status'] .status-icon { color: var(--text-secondary); }
                .status-indicator[data-context-id='led_status'].active .status-icon { color: #ffc107; filter: drop-shadow(0 0 6px rgba(255,193,7,0.6)); }
            )"));

        // Dashboard: selection + primary controls
        // Build LED names list for select options (cached)
        const auto& names = getCachedNames();
        contexts.push_back(WebUIContext::dashboard("led_dashboard", "LED Control")
            .withField(WebUIField("led_select", "LED", WebUIFieldType::Select, names.empty() ? "" : names[0]).choices(names))
            .withField(WebUIField("enabled_toggle", "Enabled", WebUIFieldType::Boolean, "false"))
            .withField(WebUIField("brightness", "Brightness", WebUIFieldType::Slider, "128").range(0, 255))
            .withField(WebUIField("effect", "Effect", WebUIFieldType::Select, "Solid").choices({"Solid","Blink","Fade","Pulse","Rainbow","Breathing"}))
            .withRealTime(1000));
    }

public:
    void forEachContext(std::function<bool(const WebUIContext&)> callback) override {
        refreshIfNamesChanged();
        CachingWebUIProvider::forEachContext(callback);
    }
    size_t getContextCount() override {
        refreshIfNamesChanged();
        return CachingWebUIProvider::getContextCount();
    }
    bool getContextAt(size_t index, WebUIContext& outContext) override {
        refreshIfNamesChanged();
        return CachingWebUIProvider::getContextAt(index, outContext);
    }
    const WebUIContext* getContextAtRef(size_t index) override {
        refreshIfNamesChanged();
        return CachingWebUIProvider::getContextAtRef(index);
    }
    WebUIContext getWebUIContext(const String& contextId) override {
        refreshIfNamesChanged();
        return CachingWebUIProvider::getWebUIContext(contextId);
    }

    String getWebUIData(const String& contextId) override {
        // Without a component there is nothing to report, and the dashboard
        // branch below reads the LED names straight off it.
        if (!led) return "{}";

        // Show the selected LED as it is now.
        syncFromSelected();

        JsonDocument doc;
        if (contextId == "led_dashboard") {
            // reflect current LED name as the selected value
            {
                auto names = led->getLEDNames();
                if (!names.empty()) {
                    size_t idx = selected < names.size() ? selected : 0;
                    doc["led_select"] = names[idx];
                } else {
                    doc["led_select"] = "";
                }
            }
            doc["enabled_toggle"] = enabled;
            doc["brightness"] = (int)brightness;
            doc["effect"] = effectToString(effect);
        } else if (contextId == "led_status") {
            doc["state"] = enabled ? "ON" : "OFF";
        }
        return webUIContextData(doc);
    }

    String handleWebUIRequest(const String& contextId, const String& endpoint, const String& method, const std::map<String, String>& params) override {
        if (!led) return "{\"success\":false,\"error\":\"Component not available\"}";
        if (method != "POST") return "{\"success\":false,\"error\":\"Method not allowed\"}";
        if (contextId != "led_dashboard") return "{\"success\":false,\"error\":\"Unknown context\"}";
        auto fieldIt = params.find("field"); auto valueIt = params.find("value");
        if (fieldIt == params.end() || valueIt == params.end()) return "{\"success\":false,\"error\":\"Invalid request\"}";
        const String& field = fieldIt->second;
        const String& value = valueIt->second;

        // Helper to clamp selected index
        auto clampIndex = [this](size_t idx){ size_t n = led->getLEDCount(); return (n == 0) ? (size_t)0 : (idx < n ? idx : n-1); };

        if (field == "led_select") {
            // The value is the LED name; one that matches none is refused
            // rather than leaving the selection where it was.
            auto names = led->getLEDNames();
            for (size_t i = 0; i < names.size(); ++i) {
                if (names[i] == value) {
                    // Choosing a LED changes none: the page shows it.
                    selected = clampIndex(i);
                    syncFromSelected();
                    return "{\"success\":true}";
                }
            }
            return "{\"success\":false,\"error\":\"Unknown LED\"}";
        }
        if (field == "enabled_toggle") {
            // Same vocabulary as the WiFi provider for true; the matching
            // false words are accepted, anything else is refused.
            bool on;
            if (value == "true" || value == "1" || value == "on") on = true;
            else if (value == "false" || value == "0" || value == "off") on = false;
            else return "{\"success\":false,\"error\":\"Invalid boolean value\"}";
            // Ensure selected index is valid before using
            selected = clampIndex(selected);
            // Start from the LED as it is, so the other controls keep it.
            syncFromSelected();
            enabled = on;
            led->enableLED(selected, enabled);
            applyOutput();
            return "{\"success\":true}";
        }
        if (field == "brightness") {
            // The field is unsigned, so a malformed value is refused rather
            // than coerced to one; a value that parses and overshoots is
            // clamped, which is what a slider does.
            uint32_t b = 0;
            if (!webUIParseUnsigned(value, b)) return "{\"success\":false,\"error\":\"Invalid brightness\"}";
            if (b > 255) b = 255;
            // Ensure selected index is valid before using
            selected = clampIndex(selected);
            // Start from the LED as it is, so the other controls keep it.
            syncFromSelected();
            brightness = (uint8_t)b;
            // The effect the page shows keeps running at the new brightness.
            applyOutput();
            return "{\"success\":true}";
        }
        if (field == "effect") {
            LEDEffect parsed;
            if (!parseEffect(value, parsed)) return "{\"success\":false,\"error\":\"Unknown effect\"}";
            // Ensure selected index is valid before using
            selected = clampIndex(selected);
            // Start from the LED as it is, so the other controls keep it.
            syncFromSelected();
            effect = parsed;
            // A LED switched off stays dark: the effect is kept and starts
            // when the LED is switched on.
            applyOutput();
            return "{\"success\":true}";
        }
        return "{\"success\":false,\"error\":\"Unknown field\"}";
    }

private:
    static String effectToString(LEDEffect e) {
        switch (e) {
            case LEDEffect::Solid: return "Solid";
            case LEDEffect::Blink: return "Blink";
            case LEDEffect::Fade: return "Fade";
            case LEDEffect::Pulse: return "Pulse";
            case LEDEffect::Rainbow: return "Rainbow";
            case LEDEffect::Breathing: return "Breathing";
            default: return "Solid";
        }
    }
    static bool parseEffect(const String& s, LEDEffect& out) {
        if (s == "Solid")          { out = LEDEffect::Solid;     return true; }
        if (s == "Blink")          { out = LEDEffect::Blink;     return true; }
        if (s == "Fade")           { out = LEDEffect::Fade;      return true; }
        if (s == "Pulse")          { out = LEDEffect::Pulse;     return true; }
        if (s == "Rainbow")        { out = LEDEffect::Rainbow;   return true; }
        if (s == "Breathing")      { out = LEDEffect::Breathing; return true; }
        return false;
    }
};

} // namespace Components
} // namespace DomoticsCore

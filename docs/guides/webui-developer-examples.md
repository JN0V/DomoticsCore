<!-- workline
sources: [DomoticsCore-WebUI/include/DomoticsCore/IWebUIProvider.h]
checked: b17f0a1
judged-in-parts: 3a4db78
-->
Part of the [WebUI Developer Guide](webui-developer.md).

## Complete Examples

### Example 1: Simple Sensor WebUI

```cpp
class SensorWebUI : public IWebUIProvider {
private:
    SensorComponent* sensor;
    LazyState<float> temperatureState;
    LazyState<float> humidityState;
    
public:
    explicit SensorWebUI(SensorComponent* comp) : sensor(comp) {}
    
    String getWebUIName() const override {
        return "Sensor";
    }
    
    String getWebUIVersion() const override {
        return "1.0.0";
    }
    
    std::vector<WebUIContext> getWebUIContexts() override {
        std::vector<WebUIContext> contexts;
        if (!sensor) return contexts;
        
        // Dashboard card with live sensor readings
        WebUIContext dashboard = WebUIContext::dashboard("sensor_dash", "Environment", "dc-temp");
        dashboard.withField(WebUIField("temperature", "Temperature", WebUIFieldType::Display,
                                       String(sensor->getTemperature(), 1) + "°C", "", true))
                 .withField(WebUIField("humidity", "Humidity", WebUIFieldType::Display,
                                       String(sensor->getHumidity(), 1) + "%", "", true))
                 .withRealTime(2000)  // Update every 2 seconds
                 .withPriority(90);
        
        contexts.push_back(dashboard);
        return contexts;
    }
    
    String getWebUIData(const String& contextId) override {
        if (!sensor) return "{}";
        
        if (contextId == "sensor_dash") {
            JsonDocument doc;
            doc["temperature"] = String(sensor->getTemperature(), 1) + "°C";
            doc["humidity"] = String(sensor->getHumidity(), 1) + "%";
            
            String json;
            serializeJson(doc, json);
            return json;
        }
        
        return "{}";
    }
    
    bool hasDataChanged(const String& contextId) override {
        if (!sensor) return false;
        
        if (contextId == "sensor_dash") {
            bool changed = false;
            changed |= temperatureState.hasChanged(sensor->getTemperature());
            changed |= humidityState.hasChanged(sensor->getHumidity());
            return changed;
        }
        
        return false;
    }
    
    String handleWebUIRequest(const String& contextId, const String& endpoint,
                             const String& method, const std::map<String, String>& params) override {
        return "{\"success\":false,\"error\":\"No actions available\"}";
    }
};
```

### Example 2: Configuration WebUI with Settings

```cpp
class ConfigWebUI : public IWebUIProvider {
private:
    ConfigComponent* config;
    
    struct ConfigState {
        bool enabled;
        String mode;
        int interval;
        
        bool operator==(const ConfigState& other) const {
            return enabled == other.enabled && 
                   mode == other.mode && 
                   interval == other.interval;
        }
        bool operator!=(const ConfigState& other) const { return !(*this == other); }
    };
    LazyState<ConfigState> configState;
    
public:
    explicit ConfigWebUI(ConfigComponent* comp) : config(comp) {}
    
    std::vector<WebUIContext> getWebUIContexts() override {
        std::vector<WebUIContext> contexts;
        if (!config) return contexts;
        
        // Settings panel
        WebUIContext settings = WebUIContext::settings("config_settings", "Configuration", "dc-settings");
        settings.withField(WebUIField("enabled", "Enabled", WebUIFieldType::Boolean,
                                      config->isEnabled() ? "true" : "false"))
                .withField(WebUIField("mode", "Mode", WebUIFieldType::Select, config->getMode())
                          .choices({"auto", "manual", "scheduled"}))
                .withField(WebUIField("interval", "Interval (sec)", WebUIFieldType::Number,
                                      String(config->getInterval()))
                          .range(1, 3600))
                .withAPI("/api/config/settings");
        
        contexts.push_back(settings);
        return contexts;
    }
    
    String getWebUIData(const String& contextId) override {
        if (!config) return "{}";
        
        if (contextId == "config_settings") {
            JsonDocument doc;
            doc["enabled"] = config->isEnabled() ? "true" : "false";
            doc["mode"] = config->getMode();
            doc["interval"] = String(config->getInterval());
            
            String json;
            serializeJson(doc, json);
            return json;
        }
        
        return "{}";
    }
    
    bool hasDataChanged(const String& contextId) override {
        if (!config) return false;
        
        if (contextId == "config_settings") {
            ConfigState current = {
                config->isEnabled(),
                config->getMode(),
                config->getInterval()
            };
            return configState.hasChanged(current);
        }
        
        return false;
    }
    
    String handleWebUIRequest(const String& contextId, const String& endpoint,
                             const String& method, const std::map<String, String>& params) override {
        if (!config) {
            return "{\"success\":false,\"error\":\"Component not available\"}";
        }
        
        if (contextId == "config_settings" && method == "POST") {
            auto fieldIt = params.find("field");
            auto valueIt = params.find("value");
            
            if (fieldIt != params.end() && valueIt != params.end()) {
                const String& field = fieldIt->second;
                const String& value = valueIt->second;
                
                if (field == "enabled") {
                    config->setEnabled(value == "true" || value == "1");
                    return "{\"success\":true}";
                }
                else if (field == "mode") {
                    config->setMode(value);
                    return "{\"success\":true}";
                }
                else if (field == "interval") {
                    config->setInterval(value.toInt());
                    return "{\"success\":true}";
                }
            }
        }
        
        return "{\"success\":false,\"error\":\"Unknown request\"}";
    }
};
```

---

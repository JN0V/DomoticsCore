<!-- workline
sources: [DomoticsCore-WebUI/include/DomoticsCore/IWebUIProvider.h, DomoticsCore-WebUI/include/DomoticsCore/WebUI.h]
checked: b17f0a1
-->
Part of the [WebUI Developer Guide](webui-developer.md).

## Creating a WebUI Provider

### Step 1: Define the Provider Class

```cpp
#include <DomoticsCore/IWebUIProvider.h>

namespace DomoticsCore {
namespace Components {
namespace WebUI {

class MyComponentWebUI : public IWebUIProvider {
private:
    MyComponent* component;  // Non-owning pointer
    
    // State tracking (optional, for optimization)
    LazyState<bool> enabledState;
    LazyState<String> statusState;
    
public:
    explicit MyComponentWebUI(MyComponent* comp) : component(comp) {}
    
    // Required interface methods
    String getWebUIName() const override;
    String getWebUIVersion() const override;
    std::vector<WebUIContext> getWebUIContexts() override;
    String getWebUIData(const String& contextId) override;
    String handleWebUIRequest(const String& contextId, const String& endpoint,
                              const String& method, const std::map<String, String>& params) override;
    
    // Optional: for bandwidth optimization
    bool hasDataChanged(const String& contextId) override;
};

} // namespace WebUI
} // namespace Components
} // namespace DomoticsCore
```

### Step 2: Implement Required Methods

#### **getWebUIName() & getWebUIVersion()**

```cpp
String getWebUIName() const override {
    return component ? String(component->metadata.name) : String("MyComponent");
}

String getWebUIVersion() const override {
    return "1.0.0";
}
```

#### **getWebUIContexts()**

Define where and how your component appears in the UI:

```cpp
std::vector<WebUIContext> getWebUIContexts() override {
    std::vector<WebUIContext> contexts;
    if (!component) return contexts;
    
    // 1. Status badge (top-right corner)
    contexts.push_back(
        WebUIContext::statusBadge("mycomp_status", "MyComp", "dc-myicon")
            .withField(WebUIField("enabled", "Enabled", WebUIFieldType::Boolean,
                                 component->isEnabled() ? "true" : "false"))
            .withAPI("/api/mycomp/status")
            .withRealTime(5000)  // Update every 5 seconds
    );
    
    // 2. Dashboard card
    WebUIContext dashboard = WebUIContext::dashboard("mycomp_dash", "My Component", "dc-myicon");
    dashboard.withField(WebUIField("status", "Status", WebUIFieldType::Display, 
                                   component->getStatus(), "", true))
             .withField(WebUIField("value", "Current Value", WebUIFieldType::Display,
                                   String(component->getValue()), "", true))
             .withRealTime(1000)
             .withPriority(50);
    contexts.push_back(dashboard);
    
    // 3. Settings panel
    WebUIContext settings = WebUIContext::settings("mycomp_settings", "My Component Settings", "dc-settings");
    settings.withField(WebUIField("enabled", "Enabled", WebUIFieldType::Boolean,
                                  component->isEnabled() ? "true" : "false"))
            .withField(WebUIField("threshold", "Threshold", WebUIFieldType::Number,
                                  String(component->getThreshold())))
            .withAPI("/api/mycomp/settings");
    contexts.push_back(settings);
    
    return contexts;
}
```

#### **getWebUIData()**

Provide real-time data for contexts:

```cpp
String getWebUIData(const String& contextId) override {
    if (!component) return "{}";
    
    JsonDocument doc;
    
    if (contextId == "mycomp_status") {
        doc["enabled"] = component->isEnabled();
        doc["status"] = component->getStatus();
    }
    else if (contextId == "mycomp_dash") {
        doc["status"] = component->getStatus();
        doc["value"] = component->getValue();
        doc["lastUpdate"] = component->getLastUpdateTime();
    }
    else if (contextId == "mycomp_settings") {
        doc["enabled"] = component->isEnabled();
        doc["threshold"] = component->getThreshold();
    }
    
    String json;
    serializeJson(doc, json);
    return json;
}
```

#### **handleWebUIRequest()**

Handle user interactions (button clicks, setting changes):

```cpp
String handleWebUIRequest(const String& contextId, const String& endpoint,
                         const String& method, const std::map<String, String>& params) override {
    if (!component) {
        return "{\"success\":false,\"error\":\"Component not available\"}";
    }
    
    if (contextId == "mycomp_settings" && method == "POST") {
        auto fieldIt = params.find("field");
        auto valueIt = params.find("value");
        
        if (fieldIt != params.end() && valueIt != params.end()) {
            const String& field = fieldIt->second;
            const String& value = valueIt->second;
            
            if (field == "enabled") {
                component->setEnabled(value == "true" || value == "1");
                return "{\"success\":true}";
            }
            else if (field == "threshold") {
                component->setThreshold(value.toInt());
                return "{\"success\":true}";
            }
        }
    }
    
    return "{\"success\":false,\"error\":\"Unknown request\"}";
}
```

### Step 3: Register the Provider

In your application:

```cpp
void setup() {
    // Add components
    core.addComponent(std::make_unique<WebUIComponent>());
    core.addComponent(std::make_unique<MyComponent>());
    
    // Initialize
    core.begin();
    
    // Register WebUI provider
    auto* webui = core.getComponent<WebUIComponent>("WebUI");
    auto* mycomp = core.getComponent<MyComponent>("MyComponent");
    
    if (webui && mycomp) {
        webui->registerProviderWithComponent(new MyComponentWebUI(mycomp), mycomp);
    }
}
```

---

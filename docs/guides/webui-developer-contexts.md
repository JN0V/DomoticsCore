<!-- workline
sources: [DomoticsCore-WebUI/include/DomoticsCore/IWebUIProvider.h]
checked: b17f0a1
judged-in-parts: 894d731
-->
Part of the [WebUI Developer Guide](webui-developer.md).

## UI Contexts

### Available Locations

```cpp
enum class WebUILocation {
    Dashboard,          // Main dashboard cards
    ComponentDetail,    // Detailed component view
    HeaderStatus,       // Top-right status badges
    QuickControls,      // Quick controls, drawn above the Dashboard grid
    Settings,           // Settings/configuration panels
    HeaderInfo          // Main header info zone (time, uptime, etc.)
};
```

### Factory Methods

#### Status Badge
```cpp
WebUIContext::statusBadge("context_id", "Label", "icon-name")
    .withField(WebUIField("status", "Status", WebUIFieldType::Boolean, "true"))
    .withRealTime(5000)
    .withAPI("/api/component/status");
```

#### Dashboard Card
```cpp
WebUIContext::dashboard("context_id", "Title", "icon-name")
    .withField(WebUIField("value", "Value", WebUIFieldType::Display, "123"))
    .withRealTime(1000)
    .withPriority(100);  // Higher = appears first
```

#### Settings Panel
```cpp
WebUIContext::settings("context_id", "Settings Title", "icon-name")
    .withField(WebUIField("option", "Option", WebUIFieldType::Boolean, "false"))
    .withAPI("/api/component/settings");
```

#### Header Info
```cpp
WebUIContext::headerInfo("context_id", "Label", "icon-name")
    .withField(WebUIField("time", "Time", WebUIFieldType::Display, "12:34:56", "", true))
    .withRealTime(1000);
```

### Field Types

```cpp
enum class WebUIFieldType {
    Text,              // Text input/display
    Number,            // Number input/display
    Float,             // Float input/display
    Boolean,           // Checkbox/toggle
    Select,            // Dropdown selection
    Slider,            // Range slider
    Color,             // Color picker
    Button,            // Action button
    Display,           // Read-only display (most common)
    Chart,             // Chart data
    Status,            // Status indicator
    Progress,          // Progress value
    Password,          // Password input
    File,              // File upload input
    Multiselect        // Multi-line multiple selection (JSON array value)
};
```

---

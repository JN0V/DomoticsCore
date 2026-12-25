#pragma once

#include <DomoticsCore/Platform_HAL.h>
#include <DomoticsCore/Logger.h>

namespace DomoticsCore {
namespace Components {
namespace WebUI {

/**
 * Optimized WebUI Component Configuration
 * Uses fixed-size char[] arrays instead of String to avoid heap fragmentation.
 * Pattern: same as MQTTConfig, WifiConfig, OTAConfig, HAConfig, NTPConfig.
 */
struct WebUIConfig {
    // User-configurable fields (exposed in WebUI settings)
    char deviceName[32] = "DomoticsCore Device";
    char theme[8] = "auto";
    
    // Advanced fields (configured at compile-time, not exposed in WebUI)
    uint16_t port = 80;
    bool enableWebSocket = true;
    int wsUpdateInterval = 5000;
    bool useFileSystem = false;
    char staticPath[16] = "/webui";
    char primaryColor[8] = "#007acc";
    bool enableAuth = false;
    char username[32] = "admin";
    char password[48] = "";
    uint32_t authDelayMaxMs = 8000;  // cap of the doubling wait after a wrong password (0 = none)
    int maxWebSocketClients = 3;
    int apiTimeout = 5000;
    bool enableCompression = true;
    bool enableCaching = true;
    bool enableCORS = false;

    // Getters (return String for backward compatibility)
    String getDeviceName() const { return String(deviceName); }
    String getTheme() const { return String(theme); }
    String getStaticPath() const { return String(staticPath); }
    String getPrimaryColor() const { return String(primaryColor); }
    String getUsername() const { return String(username); }
    String getPassword() const { return String(password); }

    // Setters (safe strncpy + null-termination + truncation warning)
    void setDeviceName(const char* v) {
        if (strlen(v) >= sizeof(deviceName)) {
            DLOG_W("WebUI", "deviceName truncated: '%s' (%zu >= %zu)", v, strlen(v), sizeof(deviceName));
        }
        strncpy(deviceName, v, sizeof(deviceName) - 1);
        deviceName[sizeof(deviceName) - 1] = '\0';
    }
    void setTheme(const char* v) {
        if (strlen(v) >= sizeof(theme)) {
            DLOG_W("WebUI", "theme truncated: '%s' (%zu >= %zu)", v, strlen(v), sizeof(theme));
        }
        strncpy(theme, v, sizeof(theme) - 1);
        theme[sizeof(theme) - 1] = '\0';
    }
    void setStaticPath(const char* v) {
        if (strlen(v) >= sizeof(staticPath)) {
            DLOG_W("WebUI", "staticPath truncated: '%s' (%zu >= %zu)", v, strlen(v), sizeof(staticPath));
        }
        strncpy(staticPath, v, sizeof(staticPath) - 1);
        staticPath[sizeof(staticPath) - 1] = '\0';
    }
    void setPrimaryColor(const char* v) {
        if (strlen(v) >= sizeof(primaryColor)) {
            DLOG_W("WebUI", "primaryColor truncated: '%s' (%zu >= %zu)", v, strlen(v), sizeof(primaryColor));
        }
        strncpy(primaryColor, v, sizeof(primaryColor) - 1);
        primaryColor[sizeof(primaryColor) - 1] = '\0';
    }
    void setUsername(const char* v) {
        if (strlen(v) >= sizeof(username)) {
            DLOG_W("WebUI", "username truncated: '%s' (%zu >= %zu)", v, strlen(v), sizeof(username));
        }
        strncpy(username, v, sizeof(username) - 1);
        username[sizeof(username) - 1] = '\0';
    }
    void setPassword(const char* v) {
        if (strlen(v) >= sizeof(password)) {
            DLOG_W("WebUI", "password truncated (len %zu >= %zu)", strlen(v), sizeof(password));
        }
        strncpy(password, v, sizeof(password) - 1);
        password[sizeof(password) - 1] = '\0';
    }

    /** SEC-14: authentication with an empty password is authentication with none. */
    bool authIsUsable() const { return !enableAuth || password[0] != '\0'; }

    /** SEC-14: clears enableAuth when the password is empty; true when it did. */
    bool normalizeAuth() {
        if (authIsUsable()) return false;
        enableAuth = false;
        return true;
    }

    /**
     * Apply one settings-card field. Returns false with `error` set when the
     * value is refused, and the config is then untouched (SEC-14).
     */
    bool applySetting(const String& field, const String& value, const char*& error) {
        error = nullptr;
        // A stored empty value would win over the default at every boot.
        if (field == "theme") {
            if (value != "dark" && value != "light" && value != "auto") {
                error = "Theme must be dark, light or auto";
                return false;
            }
            setTheme(value.c_str());
            return true;
        }
        if (field == "primary_color") {
            if (value.length() == 0) { error = "Primary color cannot be empty"; return false; }
            setPrimaryColor(value.c_str());
            return true;
        }
        // The setters cut a value too long for its field (a value loaded from
        // storage); the settings card refuses it instead, as a cut username or
        // password would not open the page. Lengths are in bytes.
        static_assert(sizeof(username) == 32 && sizeof(password) == 48,
                      "update the length messages of applySetting");
        if (field == "username") {
            if (value.length() == 0) { error = "Username cannot be empty"; return false; }
            if (value.length() >= sizeof(username)) {
                error = "Username is too long: 31 bytes at most (an accented letter counts for two)";
                return false;
            }
            setUsername(value.c_str());
            return true;
        }
        if (field == "enable_auth") {
            const bool on = (value == "true" || value == "1");
            if (on && password[0] == '\0') { error = "Set a password before enabling authentication"; return false; }
            enableAuth = on;
            if (on && enableCORS) DLOG_W("WebUI", "CORS headers are not sent while authentication is enabled");  // SEC-6
            return true;
        }
        if (field == "password") {
            if (value.length() == 0) {
                error = enableAuth ? "Authentication is enabled; the password cannot be empty" : "Password unchanged";
                return false;
            }
            if (value.length() >= sizeof(password)) {
                error = "Password is too long: 47 bytes at most (an accented letter counts for two)";
                return false;
            }
            setPassword(value.c_str());
            return true;
        }
        error = "Unknown field";
        return false;
    }
};

} // namespace WebUI
} // namespace Components
} // namespace DomoticsCore

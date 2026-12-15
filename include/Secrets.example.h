#pragma once

#include <stdint.h>

// Secrets.example.h
//
// Copy this file to Secrets.h (same folder) and fill in the real values.
// AppConfig.h uses Secrets.h when it exists, otherwise these placeholders
// (the sensor then measures but does not send anything).
//
// Secrets.h is excluded from version control (see .gitignore).

namespace surfacesensor {
namespace secrets {

constexpr const char* kWifiSsid = "YOUR_WIFI_SSID";
constexpr const char* kWifiPassword = "YOUR_WIFI_PASSWORD";

// AirMonitor address. Use the IP address: the ESP8266 cannot resolve
// "airmonitor.local" names (give AirMonitor a fixed IP / DHCP reservation).
constexpr const char* kServerHost = "192.168.1.100";
constexpr uint16_t kServerPort = 80;

// Same value as AIRMONITOR_REMOTE_API_KEY on AirMonitor, "" if not used.
constexpr const char* kApiKey = "";

} // namespace secrets
} // namespace surfacesensor

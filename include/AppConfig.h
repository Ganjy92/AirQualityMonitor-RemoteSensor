#pragma once

#include <stdint.h>

#ifndef USE_MOCK_SENSOR
#define USE_MOCK_SENSOR 1
#endif

// Credentials: include/Secrets.h if present (not versioned), otherwise the
// placeholders in Secrets.example.h.
#if defined(__has_include)
#if __has_include("Secrets.h")
#include "Secrets.h"
#else
#include "Secrets.example.h"
#endif
#else
#include "Secrets.example.h"
#endif

namespace surfacesensor {

// Centralized configuration.
struct AppConfig {
    const char* firmwareVersion = "0.1.0";
    const char* hostname = "surface-sensor";

    // Wi-Fi
    const char* ssid = secrets::kWifiSsid;
    const char* password = secrets::kWifiPassword;

    // AirMonitor remote sensor API.
    // AirMonitor is found through mDNS by its hostname (kHostname in its
    // Secrets.h, advertised as http://<name>.local). "" disables mDNS.
    const char* serverMdnsName = "airmonitor";
    uint16_t mdnsQueryTimeoutMs = 1000;
    // Optional fallback when mDNS finds nothing: IP or DNS name ("" = none).
    const char* serverHost = secrets::kServerHost;
    uint16_t serverPort = secrets::kServerPort;
    const char* serverPath = "/api/v1/remote";
    const char* apiKey = secrets::kApiKey;
    uint16_t httpTimeoutMs = 5000;

    // Identity on AirMonitor: device id (1-23 chars: letters, digits . _ -)
    // and the name/unit of the value shown on the dashboard.
    const char* deviceId = "muro-surface";
    const char* sensorName = "Temp. superficie";
    const char* sensorUnit = "\xC2\xB0" "C"; // °C (UTF-8)

    // Seconds between two sends (also sent as "interval": AirMonitor marks
    // the values stale after 3 missed intervals).
    uint32_t sendIntervalSeconds = 60;

    // Retry delay after a network/server error (shorter than the interval).
    uint32_t retryDelaySeconds = 10;

    // Mock sensor range (°C).
    float mockMinC = 10.0f;
    float mockMaxC = 14.0f;
};

} // namespace surfacesensor

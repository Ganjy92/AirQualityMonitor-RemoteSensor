#pragma once

#include <stdint.h>

// domain::services: the contract of the AirMonitor remote sensor API
// (POST /api/v1/remote), as plain structs.
//
//   { "device": "...", "interval": 60,
//     "sensors": [ { "name": "...", "value": 12.3, "unit": "°C",
//                    "tag": "surfaceTemperature" } ] }
//
// No JSON or HTTP here: the client layer converts and transports them.

namespace surfacesensor::domain::services {

// One value: name, value, unit and optional tag.
//
// The tag is the AirMonitor metric key the value stands for (e.g.
// "surfaceTemperature"): AirMonitor lets the user promote the device to
// feed that metric (wall surface for the mold risk). "" = not tagged.
// A device sending several values tags each with a different key.
struct RemoteReadingDto {
    const char* name = "";
    float value = 0.0f;
    const char* unit = "";
    const char* tag = "";
};

// Request body.
struct RemotePostRequestDto {
    // Limits enforced by AirMonitor.
    static constexpr uint8_t kMaxSensors = 8;
    static constexpr uint8_t kMaxIdLength = 23;
    static constexpr uint8_t kMaxNameLength = 23; // bytes (UTF-8)
    static constexpr uint8_t kMaxUnitLength = 11; // bytes (UTF-8)
    static constexpr uint8_t kMaxTagLength = 23;  // letters and digits (a metric key)

    const char* device = "";
    uint32_t intervalSeconds = 0; // 0 = not sent (AirMonitor default: 60 s)
    RemoteReadingDto sensors[kMaxSensors];
    uint8_t count = 0;
};

enum class RemotePostStatus : uint8_t {
    Ok,            // 200: values stored
    Rejected,      // 400/413: payload refused (configuration problem: do not retry)
    Unauthorized,  // 401: wrong or missing API key (do not retry)
    ServerError,   // 5xx (e.g. 507: no free device slot) or unexpected code: retry later
    NetworkError,  // Wi-Fi down, server unreachable, timeout: retry later
    NotConfigured, // no server/Wi-Fi configured (Secrets.h missing)
};

// Outcome of a send.
struct RemotePostResultDto {
    RemotePostStatus status = RemotePostStatus::NetworkError;
    int httpCode = 0;      // HTTP status, or a negative client error code
    uint8_t accepted = 0;  // values stored by AirMonitor (when Ok)
    char error[64] = {0};  // reason reported by AirMonitor or by the client
};

} // namespace surfacesensor::domain::services

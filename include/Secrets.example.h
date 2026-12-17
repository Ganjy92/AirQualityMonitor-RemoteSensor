#pragma once

// Secrets.example.h
//
// Copy this file to Secrets.h (same folder) to change these values.
// AppConfig.h uses Secrets.h when it exists, otherwise these defaults.
//
// The Wi-Fi credentials, AirMonitor address, device id and API key are NOT
// set here any more: on first boot the sensor starts the access point
// "surface-sensor-setup" with the setup page (see README, "First setup").
//
// Secrets.h is excluded from version control (see .gitignore).

namespace surfacesensor {
namespace secrets {

// Password of the "surface-sensor-setup" access point (min. 8 characters,
// otherwise the access point is open). Change it before deploying.
constexpr const char* kApPassword = "surfacesensor";

} // namespace secrets
} // namespace surfacesensor

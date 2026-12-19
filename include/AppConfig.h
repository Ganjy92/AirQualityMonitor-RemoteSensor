#pragma once

#include <stdint.h>

// Deep sleep between two sends (set it in platformio.ini build_flags).
// REQUIRES the GPIO16 -> RST bridge on the board ("sleep" pad of the WeMos
// ESP-WROOM-02 18650 board): without it the sensor never wakes up.
#ifndef USE_DEEP_SLEEP
#define USE_DEEP_SLEEP 0
#endif

// Build-time secrets (setup access point password): include/Secrets.h if
// present (not versioned), otherwise the defaults in Secrets.example.h.
// Wi-Fi credentials, AirMonitor address, device id and API key are NOT here:
// they are entered on the setup page (access point "<hostname>-setup") and
// kept in flash (provisioning/).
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

    // Set at boot from the stored credentials (setup page). The values here
    // are the defaults proposed by the setup page.
    const char* ssid = "";
    const char* password = "";
    // AirMonitor: its hostname ("airmonitor", found through mDNS as
    // airmonitor.local), an IP address or a name of the local DNS.
    const char* server = "airmonitor";
    const char* apiKey = ""; // sent as X-Api-Key, "" = none
    // Identity on AirMonitor: device id (1-23 chars: letters, digits . _ -).
    const char* deviceId = "muro-surface";

    // AirMonitor remote sensor API.
    uint16_t serverPort = 80; // when not given by mDNS
    const char* serverPath = "/api/v1/remote";
    uint16_t httpTimeoutMs = 5000;
    uint16_t mdnsQueryTimeoutMs = 1000;

    // Setup access point "<hostname>-setup" (first boot / after a reset).
    const char* apPassword = secrets::kApPassword; // >= 8 chars, otherwise open
    // New credentials must connect within this time, otherwise the sensor
    // goes back to the setup access point with the reason. Credentials that
    // already worked once are never discarded.
    uint32_t firstConnectTimeoutMs = 30000;

    // Credentials reset: hold this button for resetHoldMs while the sensor
    // runs to erase the credentials and restart into the setup access point.
    // GPIO0 = the FLASH/BOOT button of the development boards. Button to
    // GND, internal pull-up. Do not hold it at power-on (flash bootloader).
    uint8_t resetButtonPin = 0;
    uint32_t resetHoldMs = 5000;

    // On-board LED: blinks 5 times to confirm the credentials reset.
    // GPIO16 = the blue LED of the WeMos ESP-WROOM-02 18650 board, on when
    // LOW. With deep sleep GPIO16 is tied to RST by the sleep bridge:
    // driving it LOW would reset the chip (and, with FLASH still held,
    // start the bootloader). So with deep sleep the LED is never driven and
    // the reset is confirmed only on the serial log. With USE_DEEP_SLEEP=0
    // it blinks, as long as the bridge is not soldered.
    uint8_t statusLedPin = 16;
    bool statusLedActiveLow = true;
    bool statusLedEnabled = USE_DEEP_SLEEP == 0;

    // Name and unit of the value shown on the AirMonitor dashboard.
    const char* sensorName = "Temp. superficie";
    const char* sensorUnit = "\xC2\xB0" "C"; // °C (UTF-8)

    // Second value: relative humidity at the wall, sent when the sensor
    // measures it (SHT31). Tag "surfaceHumidity": promoted on AirMonitor,
    // the mold risk uses the measured surface humidity. humidityName = ""
    // does not send it.
    const char* humidityName = "Umid. superficie";
    const char* humidityUnit = "%";
    const char* humidityTag = "surfaceHumidity";

    // Tag of the value: the AirMonitor metric it stands for. With it, the
    // sensor can be promoted on the AirMonitor dashboard (drag and drop on
    // "Superficie del muro") to feed the wall surface temperature of the
    // mold and condensation risk. "" = untagged, generic value only.
    const char* sensorTag = "surfaceTemperature";

    // Seconds between two sends (also sent as "interval": AirMonitor marks
    // the values stale after 3 missed intervals; it accepts up to 3600).
    // Deep sleep: one send an hour.
    uint32_t sendIntervalSeconds = USE_DEEP_SLEEP ? 3600 : 60;

    // Retry delay after a network/server error (shorter than the interval).
    // Deep sleep: doubled at each consecutive failure, up to the interval.
    uint32_t retryDelaySeconds = USE_DEEP_SLEEP ? 300 : 10;

    // Deep sleep (USE_DEEP_SLEEP): after each cycle the sensor sleeps until
    // the next one; every wake-up is a full restart.
    bool deepSleep = USE_DEEP_SLEEP != 0;
    // After power-on or the RST button (not after a timer wake-up) it stays
    // awake this long: time to hold FLASH for the credentials reset and to
    // read the serial log.
    uint32_t awakeAfterResetMs = 30000;
    // A timer wake-up that cannot connect within this time goes back to
    // sleep (retry later) instead of draining the battery.
    uint32_t maxAwakeMs = 20000;
    // Fast connection with the saved channel/BSSID: after this time without
    // connection, a normal connection (with scan) is started.
    uint32_t wifiHintTimeoutMs = 5000;

    // I2C bus of the SHT31 (same wiring as AirMonitor): SDA = GPIO4 (D2),
    // SCL = GPIO5 (D1). The breakout boards have their own pull-ups.
    uint8_t i2cSdaPin = 4;
    uint8_t i2cSclPin = 5;
    uint32_t i2cClockHz = 100000;
};

} // namespace surfacesensor

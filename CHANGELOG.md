# Changelog

All notable changes to the Remote Surface Sensor. Details on each feature are in the
[README](README.md).

## [Unreleased] — branch `feature/sht31`

### Added

- **SHT31-D sensor** (I2C, SDA GPIO4/D2, SCL GPIO5/D1, same wiring as AirMonitor): driver without
  external libraries, address auto-detected (`0x44`/`0x45`), single-shot measurement with high
  repeatability, CRC check, retries with I2C diagnostics in the error message, reset and new
  detection after 3 failed reads. A sensor missing at startup is looked for again at every cycle.
- **Surface humidity**: sent as a second value tagged `surfaceHumidity` (`humidityName`,
  `humidityUnit`, `humidityTag` in `AppConfig.h`; `humidityName = ""` disables it).
- I2C bus scan at startup, listed on the serial monitor.
- Unit tests for the SHT31 CRC/conversions and for the humidity value.

### Changed

- Status LED on GPIO16 (the blue LED of the WeMos ESP-WROOM-02 18650 board) instead of GPIO2.
- `ISurfaceSensor::read()` fills a `SurfaceReading` (temperature + optional humidity).

### Removed

- The simulated sensor (`MockSurfaceSensor`), the `USE_MOCK_SENSOR` flag and the mock range.

## Branch `feature/surfaceSensorRoles`

### Added

- **Metric tag**: the value is sent with `"tag": "surfaceTemperature"`, the AirMonitor metric it
  stands for. On the AirMonitor dashboard the sensor can then be promoted (drag and drop on
  "Superficie del muro", or the "Usa come temperatura superficiale" button) to feed the wall surface
  temperature used by the mold and condensation risk.
- `sensorTag` in `include/AppConfig.h` (default `surfaceTemperature`); `""` sends an untagged,
  generic value.
- The tag is checked before sending: 1–23 letters/digits, and each tag on one value only (for
  devices sending several values, e.g. `surfaceTemperature` + `surfaceHumidity`).

### Requires

- An AirMonitor with tag support (branch `feature/surfaceSensorRoles`). Older AirMonitor versions
  ignore the tag.

## 2026-12-16 — First setup through a dedicated access point

- **No credentials in the source code**: without valid settings the sensor starts its own access
  point with a captive setup page (Wi-Fi SSID/password, device id, optional server and API key).
  Once configured it works as a normal Wi-Fi station only.
- Settings stored as JSON in the EEPROM sector (magic + length + CRC32).
- **Reset**: hold the FLASH button (GPIO0) for 5 s; the on-board LED blinks 5 times, then the sensor
  restarts into the setup access point.
- Setup page: list of visible Wi-Fi networks, advanced options (server, API key) behind an arrow
  toggle.
- **No connection test before saving**: new settings are saved as *pending*; if the first connection
  fails within 30 s the sensor returns to the setup access point, with the previous values pre-filled
  and the error shown.

## 2026-12-15 — AirMonitor found via mDNS

- The server address is no longer a fixed IP: the sensor finds AirMonitor on the local network with
  an mDNS query (`airmonitor.local`, `_http._tcp`), the ESP8266 DNS resolver cannot resolve `.local`
  names. An explicit server (host or IP) can still be set.

## 2026-12-15 — First version

- Simulated wall surface temperature (10–14 °C) sent every 60 s to the AirMonitor remote sensor API,
  with retry on network/server errors and validation against the AirMonitor rules.

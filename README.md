# Remote Surface Sensor

Wall surface temperature sensor based on an **ESP-WROOM-02 (ESP8266)**. It measures the surface
temperature and sends it to **AirMonitor** through its remote sensor API (`POST /api/v1/remote`),
where it appears on the dashboard as a remote card.

> For now the sensor is **simulated**: random values between 10 and 14 °C.

---

## How it works

Every 60 s (only while Wi-Fi is connected):

1. reads the surface temperature;
2. sends it to AirMonitor:

```json
{
  "device": "muro-surface",
  "interval": 60,
  "sensors": [ { "name": "Temp. superficie", "value": 12.34, "unit": "°C" } ]
}
```

| Outcome | What happens |
|---|---|
| `200` | Next send after the interval |
| Network error, timeout, `5xx` (e.g. `507` no free slot) | Retry after 10 s |
| `400`/`413` (payload refused), `401` (wrong API key) | Configuration problem: no fast retry, next attempt after the interval |
| Sensor error | Nothing is sent, retry after 10 s |

Device id, value name and unit are checked against the AirMonitor rules before sending.

---

## Project structure

```
include/
  AppConfig.h           Configuration (device id, interval, mock range, ...)
  Secrets.example.h     Template for Wi-Fi and server settings (copy to Secrets.h)
src/
  main.cpp              Wiring of the layers and main loop
  domain/
    services/           DTOs of the AirMonitor remote API (the contract)
    business/           IBusiness + Business (measure/send cycle, retries),
                        ports ISurfaceSensor and IRemoteClient, business model
  client/               HttpRemoteClient (IRemoteClient over HTTP), JsonMapper,
                        ServerLocator (finds AirMonitor through mDNS)
  sensors/              Sensor drivers (today: MockSurfaceSensor)
  platform/             Wi-Fi connection, logging
test/test_native/       Unit tests of business and JSON mapper, run on the host
```

| Layer (namespace) | Responsibility | Depends on |
|---|---|---|
| `domain::services` | DTOs: request and result of `POST /api/v1/remote` | nothing |
| `domain::business` | When to measure and send, validation, retries | DTOs, its ports |
| `client` | HTTP, headers, timeout, JSON ⇄ DTO | DTOs, ArduinoJson |
| `sensors`, `platform` | Hardware, Wi-Fi, logging | business ports |

The business layer has no Arduino, HTTP or JSON dependency: it talks to the sensor through
`ISurfaceSensor` and to AirMonitor through `IRemoteClient`, so it is unit tested with fakes.

---

## Getting started

1. Copy `include/Secrets.example.h` to `include/Secrets.h` and fill in:
   - `kWifiSsid` / `kWifiPassword`
   - `kServerHost` (optional): fallback address used only when mDNS can't find AirMonitor,
     an IP or a local DNS name (not `.local`), or `""`. AirMonitor is normally found
     automatically through mDNS by its hostname (`serverMdnsName` in `AppConfig.h`,
     default `airmonitor`, the same as `kHostname` on AirMonitor)
   - `kApiKey`: the same value as `AIRMONITOR_REMOTE_API_KEY` on AirMonitor, or `""`
2. Build and flash:

```bash
pio run -e esp_wroom_02 -t upload
pio device monitor
```

Other settings (device id, value name, interval, retry delay, mock range) are in `AppConfig.h`.

### Real sensor

Implement `domain::business::ISurfaceSensor` in `src/sensors/` (e.g. a DS18B20 stuck to the wall),
create it in `main.cpp` instead of `MockSurfaceSensor` and build with `USE_MOCK_SENSOR=0`.

---

## Testing

```bash
pio test -e native
```

Needs a host `gcc`/`g++` (e.g. MSYS2/MinGW on Windows).

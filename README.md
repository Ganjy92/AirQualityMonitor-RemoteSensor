# Remote Surface Sensor

Wall surface temperature sensor based on an **ESP-WROOM-02 (ESP8266)**. It measures the surface
temperature and sends it to **AirMonitor** through its remote sensor API (`POST /api/v1/remote`),
where it appears on the dashboard as a remote card. The value is tagged `surfaceTemperature`, so on
the AirMonitor dashboard the sensor can be promoted to **wall surface temperature** for the mold and
condensation risk (see [Tag](#tag-wall-surface-temperature)).

> For now the sensor is **simulated**: random values between 10 and 14 °C.

---

## How it works

On first boot the sensor has no settings: it starts its own access point for the setup
(see [First setup](#first-setup)). Once configured it works as a normal Wi-Fi station.

Every 60 s (only while Wi-Fi is connected):

1. reads the surface temperature;
2. sends it to AirMonitor:

```json
{
  "device": "muro-surface",
  "interval": 60,
  "sensors": [ { "name": "Temp. superficie", "value": 12.34, "unit": "°C", "tag": "surfaceTemperature" } ]
}
```

| Outcome | What happens |
|---|---|
| `200` | Next send after the interval |
| Network error, timeout, `5xx` (e.g. `507` no free slot) | Retry after 10 s |
| `400`/`413` (payload refused), `401` (wrong API key) | Configuration problem: no fast retry, next attempt after the interval |
| Sensor error | Nothing is sent, retry after 10 s |

Device id, value name, unit and tag are checked against the AirMonitor rules before sending.

### Tag: wall surface temperature

The `tag` says which AirMonitor metric the value stands for. On the AirMonitor dashboard, drag the
sensor card onto **Superficie del muro → Temp. superficie muro** (or use its **Usa come temperatura
superficiale** button): the mold risk is then calculated on the humidity at the wall, and the
condensation risk on the real wall temperature. Only one device per metric can be promoted.

- `sensorTag` in `include/AppConfig.h` (default `surfaceTemperature`); `""` sends an untagged,
  generic value.
- A tag is a metric key of AirMonitor (1–23 letters/digits): an unknown one is refused with `400`.
- A device sending several values tags each with a different key, e.g. a probe that also measures
  the humidity at the wall would send its second value with `surfaceHumidity`.

---

## Project structure

```
include/
  AppConfig.h           Configuration (interval, value name, mock range, reset button, ...)
  Secrets.example.h     Build-time secrets: setup access point password (copy to Secrets.h)
src/
  main.cpp              Wiring of the layers and main loop
  domain/
    services/           DTOs of the AirMonitor remote API (the contract)
    business/           IBusiness + Business (measure/send cycle, retries),
                        ports ISurfaceSensor and IRemoteClient, business model
  client/               HttpRemoteClient (IRemoteClient over HTTP), JsonMapper,
                        ServerLocator + ServerAddress (find AirMonitor: mDNS name, IP or DNS)
  sensors/              Sensor drivers (today: MockSurfaceSensor)
  platform/             Wi-Fi connection, logging
  provisioning/         Credentials (validation, JSON, EEPROM store), setup access point
                        and page (SetupPortal), reset button
test/test_native/       Unit tests of business, JSON mapper and provisioning, run on the host
```

| Layer (namespace) | Responsibility | Depends on |
|---|---|---|
| `domain::services` | DTOs: request and result of `POST /api/v1/remote` | nothing |
| `domain::business` | When to measure and send, validation, retries | DTOs, its ports |
| `client` | HTTP, headers, timeout, JSON ⇄ DTO, finding AirMonitor | DTOs, ArduinoJson |
| `provisioning` | First setup, stored credentials, reset button | ArduinoJson, ESP8266 core |
| `sensors`, `platform` | Hardware, Wi-Fi, logging | business ports |

The business layer has no Arduino, HTTP or JSON dependency: it talks to the sensor through
`ISurfaceSensor` and to AirMonitor through `IRemoteClient`, so it is unit tested with fakes.

---

## Getting started

1. Build and flash:

```bash
pio run -e esp_wroom_02 -t upload
pio device monitor
```

2. Configure the sensor from a phone or PC (see [First setup](#first-setup)).

Optional: to change the password of the setup access point, copy `include/Secrets.example.h` to
`include/Secrets.h` and set `kApPassword` (min. 8 characters, default `surfacesensor`).
Constants from older versions (`kWifiSsid`, `kWifiPassword`, `kServerHost`, `kServerPort`, `kApiKey`)
are ignored and can be deleted.

Other settings (value name and unit, interval, retry delay, mock range, reset button pin) are in
`AppConfig.h`.

### First setup

Without stored settings (first boot, or after a reset) the sensor sends nothing and starts the
access point **`surface-sensor-setup`** (password `kApPassword`, default `surfacesensor`):

1. Connect a phone or PC to `surface-sensor-setup`.
2. The setup page opens by itself (captive portal). Otherwise open `http://192.168.4.1/login`
   or `http://surface-sensor.local/login`.
3. Fill in:
   - **Rete Wi-Fi** / **Password**: tap your home network in the list (strongest first, with
     signal and lock icons; **Aggiorna** scans again, hidden networks can be typed below), 2.4 GHz only;
   - **ID dispositivo**: the id shown on AirMonitor (default `muro-surface`);
   - under **Opzioni avanzate** (press the arrow), only if the defaults don't fit:
     - **Indirizzo AirMonitor**: its hostname (default `airmonitor`, found through mDNS as
       `airmonitor.local`), an IP address or a name of your local DNS;
     - **API key**: the same one set on AirMonitor, empty if not used.
4. Press **Salva e collega**. The sensor saves the settings, restarts, turns the access point off,
   joins your network and starts sending. If AirMonitor can't be reached (e.g. it's off), the
   sensor keeps retrying.

There is no connection test from the setup page: when the ESP8266 joins the router, its access
point moves to the router's channel and the phone drops off, so the result couldn't reach the page.
The first real connection decides instead:

- new credentials that never connected must succeed within **30 s** (`firstConnectTimeoutMs`), or
  at once fail on a wrong password: then the sensor goes back to the setup access point by itself, and
  the page shows the reason with the values already filled in (type the Wi-Fi password again);
- once they have connected, the credentials are confirmed for good: if the router is off later
  (e.g. a power cut), the sensor keeps retrying and never falls back to the setup page.

The settings are kept as JSON in the ESP8266 **EEPROM sector**: they survive firmware uploads and
are removed only by the reset button or a full flash erase (`pio run -t erase`).

### Reset the settings

Hold the **FLASH/BOOT** button (GPIO0) for **5 seconds** while the sensor is running: the settings
are erased, the on-board LED (GPIO2) **blinks 5 times** to confirm, and the sensor restarts with
the setup access point as soon as you release the button. A shorter press does nothing. The LED
pin is `statusLedPin` in `AppConfig.h`.

- Don't hold it while powering on or pressing RST: GPIO0 low at boot starts the flash bootloader.
- The RST button can't be used: while it's pressed the chip is held in reset.
- If your board has no button on GPIO0, wire one between GPIO0 and GND, or set `resetButtonPin`
  in `AppConfig.h` to another free pin (internal pull-up, pressed = LOW).

### Real sensor

Implement `domain::business::ISurfaceSensor` in `src/sensors/` (e.g. a DS18B20 stuck to the wall),
create it in `main.cpp` instead of `MockSurfaceSensor` and build with `USE_MOCK_SENSOR=0`.

---

## Testing

```bash
pio test -e native
```

Needs a host `gcc`/`g++` (e.g. MSYS2/MinGW on Windows).

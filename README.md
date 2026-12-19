# Remote Surface Sensor

Wall surface sensor based on an **ESP-WROOM-02 (ESP8266)** and a **Sensirion SHT31-D**. It measures
the surface temperature and humidity and sends them to **AirMonitor** through its remote sensor API (`POST /api/v1/remote`),
where it appears on the dashboard as a remote card. The value is tagged `surfaceTemperature`, so on
the AirMonitor dashboard the sensor can be promoted to **wall surface temperature** for the mold and
condensation risk (see [Tag](#tag-wall-surface-temperature)).

The humidity is tagged `surfaceHumidity`: promoted too, the mold risk uses the humidity measured
at the wall instead of calculating it.

## Wiring

The SHT31-D breakout is on the I2C bus, with the same pins as AirMonitor:

| SHT31-D | ESP-WROOM-02 |
|---|---|
| VIN | 3V3 |
| GND | GND |
| SDA | GPIO4 (D2) |
| SCL | GPIO5 (D1) |
| ADDR | unconnected / GND → `0x44`, 3V3 → `0x45` (both are detected) |

The breakout has its own pull-up resistors. At startup the serial monitor lists the devices found
on the bus and the address of the SHT31. Pins and bus speed are `i2cSdaPin`, `i2cSclPin` and
`i2cClockHz` in `AppConfig.h`.

The sensor runs one single-shot measurement per cycle (high repeatability, ~15 ms), with CRC check
on every value; after 3 failed reads in a row it is reset and detected again. If it is missing at
startup the firmware keeps running and tries again at every cycle (nothing is sent meanwhile).

---

## How it works

On first boot the sensor has no settings: it starts its own access point for the setup
(see [First setup](#first-setup)). Once configured it works as a normal Wi-Fi station.

Once an hour (deep sleep in between, see [Low power](#low-power-deep-sleep); every 60 s with
`USE_DEEP_SLEEP=0`), only while Wi-Fi is connected:

1. reads the surface temperature and humidity;
2. sends them to AirMonitor:

```json
{
  "device": "muro-surface",
  "interval": 60,
  "sensors": [
    { "name": "Temp. superficie", "value": 12.34, "unit": "°C", "tag": "surfaceTemperature" },
    { "name": "Umid. superficie", "value": 78.5, "unit": "%", "tag": "surfaceHumidity" }
  ]
}
```

| Outcome | What happens |
|---|---|
| `200` | Next send after the interval |
| Network error, timeout, `5xx` (e.g. `507` no free slot) | Retry after 5 min, then 10, 20, 40 min, then hourly (10 s without deep sleep) |
| `400`/`413` (payload refused), `401` (wrong API key) | Configuration problem: no fast retry, next attempt after the interval |
| Sensor error | Nothing is sent, retry as for a network error |

Device id, value name, unit and tag are checked against the AirMonitor rules before sending.

### Tag: wall surface temperature

The `tag` says which AirMonitor metric the value stands for. On the AirMonitor dashboard, drag the
sensor card onto **Superficie del muro → Temp. superficie muro** (or use its **Usa come temperatura
superficiale** button): the mold risk is then calculated on the humidity at the wall, and the
condensation risk on the real wall temperature. Only one device per metric can be promoted.

- `sensorTag` in `include/AppConfig.h` (default `surfaceTemperature`); `""` sends an untagged,
  generic value.
- A tag is a metric key of AirMonitor (1–23 letters/digits): an unknown one is refused with `400`.
- The humidity is sent as a second value with `humidityTag` (default `surfaceHumidity`): drag it onto
  **Umidità superficie muro** to have the mold risk use the measured wall humidity.
  `humidityName = ""` sends the temperature only.

---

## Low power (deep sleep)

Built with `USE_DEEP_SLEEP=1` (default in `platformio.ini`) the sensor sleeps between two sends:

1. the RTC timer wakes it (a full restart);
2. it connects to Wi-Fi, reads the SHT31 and sends;
3. it deep sleeps until the next send: 1 hour, or the retry delay after an error.

**Hardware: solder the GPIO16 → RST bridge.** On the WeMos ESP-WROOM-02 18650 board it's the pad
marked for sleep mode next to the module. The timer wakes the chip by pulling GPIO16 low, and only
that bridge turns it into a reset. **Without it the sensor goes to sleep and never wakes up**
(build with `USE_DEEP_SLEEP=0` until it's soldered). The blue LED of this board is on GPIO16: with
deep sleep the firmware never drives it, because with the bridge that would reset the chip (see
[Reset the settings](#reset-the-settings)).

To keep the time awake short (~1–2 s instead of 3–5 s), the RTC memory keeps between wake-ups the
Wi-Fi channel and BSSID (connection without scan) and the AirMonitor address found through mDNS.
If the fast connection doesn't come within 5 s, a normal one starts; if Wi-Fi doesn't connect
within 20 s the sensor goes back to sleep and retries later. After consecutive failures (AirMonitor
off, router off) the retry delay doubles each time: 5, 10, 20, 40 min, then once an hour.

After **power-on or the RST button** the sensor stays awake **30 s** before the first sleep: time
to read the serial log and to hold FLASH for the reset (see [Reset the settings](#reset-the-settings)).

**No deep sleep during the setup.** In setup mode (access point `surface-sensor-setup`, page
`/login`) the sensor stays awake until the settings are saved, and after saving it stays awake until
the new credentials have connected (or fail and bring the setup page back). Deep sleep starts only
after the first successful connection. Entering setup mode also forgets the Wi-Fi hint and the
AirMonitor address kept for the old settings. Note that on battery the setup access point keeps the
sensor fully awake: complete the setup soon, or turn the board off with its switch.

AirMonitor receives `"interval": 3600` (its maximum): the values turn stale after 3 missed hours.

Settings in `AppConfig.h`: `sendIntervalSeconds`, `retryDelaySeconds`, `awakeAfterResetMs`,
`maxAwakeMs`, `wifiHintTimeoutMs`.

**Battery life** depends more on the board than on the firmware: the ESP8266 draws ~20 µA in deep
sleep, but regulator, charger and LEDs of a development board can draw several mA. Measure the
current in deep sleep with a multimeter in series with the battery: with ~0.1 mA a 18650 lasts
well over a year, with 5 mA a few weeks.

## Project structure

```
include/
  AppConfig.h           Configuration (interval, value names, I2C pins, reset button, ...)
  Secrets.example.h     Build-time secrets: setup access point password (copy to Secrets.h)
src/
  main.cpp              Wiring of the layers and main loop
  domain/
    services/           DTOs of the AirMonitor remote API (the contract)
    business/           IBusiness + Business (measure/send cycle, retries),
                        ports ISurfaceSensor and IRemoteClient, business model
  client/               HttpRemoteClient (IRemoteClient over HTTP), JsonMapper,
                        ServerLocator + ServerAddress (find AirMonitor: mDNS name, IP or DNS)
  sensors/              Sensor drivers: Sht31 (I2C) and Sht31Codec (CRC and conversions,
                        unit tested)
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

Other settings (value names and units, interval, retry delay, I2C pins, reset button pin) are in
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

With deep sleep the sensor is asleep almost all the time: first press and release **RST**, then,
within 30 s (after about one second, not while RST is pressed), hold FLASH.

Hold the **FLASH/BOOT** button (GPIO0) for **5 seconds** while the sensor is running: the settings
are erased, the blue on-board LED (GPIO16) **blinks 5 times** to confirm, and the sensor restarts
with the setup access point as soon as you release the button. A shorter press does nothing. The LED
pin is `statusLedPin` in `AppConfig.h`.

**With deep sleep the LED doesn't blink**: GPIO16 is tied to RST by the sleep bridge, and lighting
the LED (GPIO16 low) would reset the chip while FLASH is still held, starting the bootloader. The
confirmation is then only on the serial log ("Credenziali cancellate"); after releasing FLASH the
setup access point `surface-sensor-setup` appears. Without deep sleep (`USE_DEEP_SLEEP=0`) the LED
blinks, as long as the bridge isn't soldered.

- Don't hold it while powering on or pressing RST: GPIO0 low at boot starts the flash bootloader.
- The RST button can't be used: while it's pressed the chip is held in reset.
- If your board has no button on GPIO0, wire one between GPIO0 and GND, or set `resetButtonPin`
  in `AppConfig.h` to another free pin (internal pull-up, pressed = LOW).

### Another sensor

Implement `domain::business::ISurfaceSensor` in `src/sensors/` (fill `humidityPct` only if it
measures humidity, NAN otherwise) and create it in `main.cpp` instead of `Sht31`.

---

## Testing

```bash
pio test -e native
```

Needs a host `gcc`/`g++` (e.g. MSYS2/MinGW on Windows).

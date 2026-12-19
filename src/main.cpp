// Remote Surface Sensor - ESP-WROOM-02 (ESP8266).
//
// Measures the wall surface temperature and humidity (SHT31 on I2C, SDA =
// GPIO4/D2, SCL = GPIO5/D1) and sends them to AirMonitor through its remote
// sensor API (POST /api/v1/remote).
//
// Layers:
//   domain::services  DTOs of the AirMonitor remote API (the contract)
//   domain::business  IBusiness + Business (measure/send cycle), ports for
//                     the sensor (ISurfaceSensor) and the client (IRemoteClient)
//   client            HTTP client (HttpRemoteClient) and JSON mapping
//   sensors, platform: infrastructure (sensor drivers, Wi-Fi, logging)
//   provisioning      first setup: credentials in flash, setup access point
//                     and page, reset button
//
// Deep sleep (USE_DEEP_SLEEP, needs the GPIO16 -> RST bridge): each wake-up
// is a full restart that reads, sends and goes back to sleep until the next
// send (one an hour; retries after errors, with a growing delay). Wi-Fi
// channel/BSSID and the AirMonitor address are kept in the RTC memory for a
// fast connection. After power-on or RST the sensor stays awake 30 s (FLASH
// reset, serial log) before the first sleep.
// Never in setup mode (setup access point, /login page) nor while new
// credentials are being checked: deep sleep starts only once the sensor is
// configured and its credentials have connected.
//
// Without stored credentials the sensor starts the access point
// "<hostname>-setup" with the setup page and sends nothing. Once configured
// it restarts as a normal Wi-Fi station. Holding the reset button (GPIO0)
// for 5 s erases the credentials and restarts into the setup access point.

#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <Wire.h>

#include "AppConfig.h"
#include "client/HttpRemoteClient.h"
#include "client/ServerLocator.h"
#include "domain/business/Business.h"
#include "domain/business/SleepPlanner.h"
#include "platform/Log.h"
#include "platform/RtcState.h"
#include "platform/WifiConnection.h"
#include "provisioning/CredentialStore.h"
#include "provisioning/Credentials.h"
#include "provisioning/PendingConnection.h"
#include "provisioning/ResetButton.h"
#include "provisioning/SetupPortal.h"
#include "provisioning/StatusLed.h"
#include "sensors/Sht31.h"

using namespace surfacesensor;
using domain::services::RemotePostStatus;

namespace {

AppConfig gConfig; // credentials applied at boot

// Temperature and humidity at the wall surface (I2C).
Sht31 gSensor;

WifiConnection gWifi;
client::ServerLocator gLocator(gConfig);
client::HttpRemoteClient gClient(gConfig, gLocator);
domain::business::Business gBusiness(gConfig, gSensor, gClient);

// Credentials (EEPROM sector), reset button and setup access point.
provisioning::Credentials gCredentials;
provisioning::CredentialStore gCredentialStore;
provisioning::ResetButton gResetButton(gConfig.resetButtonPin, gConfig.resetHoldMs);
// Disabled with deep sleep: GPIO16 is tied to RST by the sleep bridge.
provisioning::StatusLed gStatusLed(gConfig.statusLedPin, gConfig.statusLedActiveLow, gConfig.statusLedEnabled);
provisioning::SetupPortal* gPortal = nullptr; // created only in setup mode
// Watches the first connection of credentials just saved from the setup page.
provisioning::PendingConnection gPendingConnection(gConfig.firstConnectTimeoutMs);
bool gCredentialsPending = false;

// Deep sleep.
RtcState gRtc;               // kept across wake-ups
bool gTimerWakeUp = false;   // woken by the deep sleep timer (not power-on/RST)
bool gCycleDone = false;     // the cycle of this wake-up has run
uint32_t gStayAwakeUntilMs = 0;

// Points the configuration to the stored credentials.
void applyCredentials(const provisioning::Credentials& c) {
    gConfig.ssid = c.ssid;
    gConfig.password = c.password;
    gConfig.server = c.server;
    gConfig.apiKey = c.apiKey;
    gConfig.deviceId = c.deviceId;
}

// `previous`: the credentials whose first connection failed (form prefill).
void startSetupMode(const provisioning::Credentials* previous) {
    provisioning::SetupPortal::Options options;
    options.hostname = gConfig.hostname;
    options.defaultDeviceId = gConfig.deviceId;
    options.defaultServer = gConfig.server;
    options.apPassword = gConfig.apPassword;
    options.previous = previous;
    // Heap, only in setup mode: normal operation does not pay its RAM.
    gPortal = new provisioning::SetupPortal(options, gCredentialStore);
    gPortal->begin();

    if (gConfig.deepSleep) {
        // The saved Wi-Fi hint and AirMonitor address belong to the old
        // settings: the new ones start without them.
        gRtc.clear();
        gRtc.save();
        LOG_INFO("Modalita' configurazione: deep sleep sospeso fino al salvataggio delle impostazioni");
    }
}

provisioning::PendingConnection::Link linkState() {
    using Link = provisioning::PendingConnection::Link;
    switch (WiFi.status()) {
        case WL_CONNECTED: return Link::Connected;
        case WL_WRONG_PASSWORD: return Link::WrongPassword;
        case WL_NO_SSID_AVAIL: return Link::NoNetwork;
        case WL_CONNECT_FAILED: return Link::Refused;
        default: return Link::Connecting;
    }
}

// First connection of new credentials: confirm them, or go back to the
// setup access point (with the reason) when they do not work.
void checkPendingCredentials(uint32_t now) {
    using Result = provisioning::PendingConnection::Result;
    using Status = provisioning::Credentials::Status;
    const Result r = gPendingConnection.update(linkState(), now);
    if (r == Result::Confirmed) {
        gCredentialsPending = false;
        gCredentials.status = Status::Confirmed;
        gCredentialStore.save(gCredentials);
        LOG_INFO("Prima connessione riuscita: credenziali confermate");
    } else if (r == Result::Failed) {
        gCredentials.status = Status::Failed;
        provisioning::copyField(gCredentials.lastError, sizeof(gCredentials.lastError),
                                gPendingConnection.reason());
        gCredentialStore.save(gCredentials);
        LOG_WARN("Connessione a '%s' non riuscita (%s): torno alla configurazione", gCredentials.ssid,
                 gPendingConnection.reason());
        delay(100);
        ESP.restart();
    }
}

// Lists the devices on the I2C bus (wiring check at startup).
void scanI2cBus() {
    uint8_t found = 0;
    for (uint8_t address = 1; address < 127; ++address) {
        Wire.beginTransmission(address);
        if (Wire.endTransmission() == 0) {
            LOG_INFO("I2C: dispositivo all'indirizzo 0x%02X", address);
            ++found;
        }
    }
    if (found == 0) {
        LOG_WARN("I2C: nessun dispositivo trovato (SDA GPIO%u, SCL GPIO%u)", gConfig.i2cSdaPin,
                 gConfig.i2cSclPin);
    }
}

// Saves what the next wake-up needs and deep sleeps for `seconds`.
void goToSleep(uint32_t seconds) {
    if (gPortal != nullptr || gCredentialsPending) {
        return; // never in setup mode or before the new credentials connected
    }
    WifiConnection::Hint hint;
    if (gWifi.currentHint(hint)) {
        gRtc.wifiChannel = hint.channel;
        memcpy(gRtc.bssid, hint.bssid, sizeof(gRtc.bssid));
    }
    IPAddress ip;
    uint16_t port = 0;
    if (gLocator.cached(ip, port)) {
        gRtc.serverIp = (uint32_t)ip;
        gRtc.serverPort = port;
    } else {
        gRtc.serverIp = 0;
        gRtc.serverPort = 0;
    }
    gRtc.save();

    const uint64_t maxUs = ESP.deepSleepMax();
    uint64_t us = (uint64_t)seconds * 1000000ull;
    if (us > maxUs) us = maxUs;
    LOG_INFO("Deep sleep per %lus (sveglio da %lums)", (unsigned long)(us / 1000000ull), (unsigned long)millis());
    Serial.flush();
    WiFi.disconnect(true);
    ESP.deepSleep(us, WAKE_RF_DEFAULT); // does not return: the wake-up is a restart
}

// After this wake-up's cycle (or when Wi-Fi does not come): sleep until the
// next send, with back-off after consecutive failures.
void manageDeepSleep(uint32_t now) {
    using domain::business::sleepSeconds;
    if (!gConfig.deepSleep) {
        return;
    }
    if (gPortal != nullptr) {
        return; // setup mode (/login): awake until the settings are saved
    }
    if (gCredentialsPending) {
        return; // new credentials: first the connection check (PendingConnection)
    }
    // Fast connection that does not come: the hint may be stale.
    if (!gWifi.isConnected() && gWifi.usingHint() && now >= gConfig.wifiHintTimeoutMs) {
        gWifi.dropHint();
        gRtc.wifiChannel = 0;
    }
    if ((int32_t)(now - gStayAwakeUntilMs) < 0) {
        return; // awake window after power-on / RST
    }
    if (gCycleDone) {
        const domain::business::SendStatus& st = gBusiness.status();
        const bool ok = st.lastSendAttempted && st.lastResult.status == RemotePostStatus::Ok;
        gRtc.consecutiveFailures = ok ? 0 : (uint8_t)(gRtc.consecutiveFailures < 255 ? gRtc.consecutiveFailures + 1 : 255);
        // Seconds still to wait (the awake window may have used part of them).
        const int32_t leftMs = (int32_t)(st.nextAttemptMs - now);
        const uint32_t planned = leftMs > 0 ? (uint32_t)leftMs / 1000u : 1u;
        goToSleep(sleepSeconds(planned, ok ? 0 : gRtc.consecutiveFailures, gConfig.sendIntervalSeconds));
    } else if (now >= gConfig.maxAwakeMs + (gTimerWakeUp ? 0 : gConfig.awakeAfterResetMs)) {
        // No connection: retry later, without the hint (it may be the cause).
        LOG_WARN("Wi-Fi non connesso entro %lus: riprovo piu' tardi", (unsigned long)(now / 1000u));
        gRtc.wifiChannel = 0;
        gRtc.consecutiveFailures = (uint8_t)(gRtc.consecutiveFailures < 255 ? gRtc.consecutiveFailures + 1 : 255);
        goToSleep(sleepSeconds(gConfig.retryDelaySeconds, gRtc.consecutiveFailures, gConfig.sendIntervalSeconds));
    }
}

const char* toString(RemotePostStatus s) {
    switch (s) {
        case RemotePostStatus::Ok: return "ok";
        case RemotePostStatus::Rejected: return "rifiutato";
        case RemotePostStatus::Unauthorized: return "chiave API errata";
        case RemotePostStatus::ServerError: return "errore server";
        case RemotePostStatus::NetworkError: return "errore di rete";
        default: return "non configurato";
    }
}

void logCycle(const domain::business::SendStatus& st, uint32_t nowMs) {
    const uint32_t nextInS = (st.nextAttemptMs - nowMs) / 1000u;
    if (st.lastSensorError[0] != '\0') {
        LOG_ERROR("Sensore %s: %s (nuovo tentativo tra %lus)", gSensor.name(), st.lastSensorError,
                  (unsigned long)nextInS);
        return;
    }
    const float t = st.lastReading.temperatureC;
    const float rh = st.lastReading.humidityPct; // NAN printed as "nan"
    if (st.lastResult.status == RemotePostStatus::Ok) {
        LOG_INFO("Inviato %.2f C, %.1f %% (HTTP %d, totale valori inviati %lu)", t, rh, st.lastResult.httpCode,
                 (unsigned long)st.sent);
    } else {
        LOG_WARN("Invio di %.2f C, %.1f %% fallito: %s - %s (HTTP %d, nuovo tentativo tra %lus)", t, rh,
                 toString(st.lastResult.status), st.lastResult.error, st.lastResult.httpCode,
                 (unsigned long)nextInS);
    }
}

} // namespace

void setup() {
    Serial.begin(115200);
    delay(100);
    Serial.println();

    gResetButton.begin();
    // Setup access point without credentials, or when the first connection
    // of the last saved ones failed.
    const bool hasCredentials = gCredentialStore.load(gCredentials);
    const bool lastAttemptFailed =
        hasCredentials && gCredentials.status == provisioning::Credentials::Status::Failed;
    const bool configured = hasCredentials && !lastAttemptFailed;
    if (configured) {
        applyCredentials(gCredentials);
        gCredentialsPending = gCredentials.status == provisioning::Credentials::Status::Pending;
    }
    LOG_INFO("Avvio Remote Surface Sensor v%s (device '%s')", gConfig.firmwareVersion, gConfig.deviceId);

    // I2C (same wiring as AirMonitor: SDA D2, SCL D1).
    Wire.begin(gConfig.i2cSdaPin, gConfig.i2cSclPin);
    Wire.setClock(gConfig.i2cClockHz);
    scanI2cBus();

    // A missing sensor is not fatal: every cycle tries to detect it again.
    if (gSensor.begin()) {
        LOG_INFO("Sensore %s su I2C 0x%02X", gSensor.name(), gSensor.address());
    } else {
        LOG_ERROR("Inizializzazione sensore %s fallita: %s", gSensor.name(), gSensor.lastError());
    }

    if (!configured) {
        startSetupMode(lastAttemptFailed ? &gCredentials : nullptr); // nothing is sent until the setup is done
        return;
    }

    // Deep sleep: reason of this start, and what the last wake-up saved.
    const rst_info* reset = ESP.getResetInfoPtr();
    gTimerWakeUp = reset != nullptr && reset->reason == REASON_DEEP_SLEEP_AWAKE;
    WifiConnection::Hint hint;
    const WifiConnection::Hint* useHint = nullptr;
    if (gConfig.deepSleep) {
        const bool kept = gRtc.load(); // invalid after a power-on
        if (!gTimerWakeUp) {
            gStayAwakeUntilMs = gConfig.awakeAfterResetMs;
            LOG_INFO("Deep sleep attivo: sveglio %lus (tieni premuto FLASH ora per il reset)",
                     (unsigned long)(gConfig.awakeAfterResetMs / 1000u));
        }
        if (kept && gRtc.wifiChannel != 0 && !gCredentialsPending) {
            hint.channel = gRtc.wifiChannel;
            memcpy(hint.bssid, gRtc.bssid, sizeof(hint.bssid));
            useHint = &hint;
        }
        if (kept && gRtc.serverIp != 0) {
            gLocator.seed(IPAddress(gRtc.serverIp), gRtc.serverPort);
        }
    }

    gWifi.begin(gConfig.hostname, gConfig.ssid, gConfig.password, useHint);
    if (gCredentialsPending) {
        gPendingConnection.start(millis());
        LOG_INFO("Prima connessione con le nuove credenziali: %lu s per riuscire",
                 (unsigned long)(gConfig.firstConnectTimeoutMs / 1000u));
    }
    LOG_INFO("Invio ad AirMonitor '%s'%s ogni %lus", gConfig.server, gConfig.serverPath,
             (unsigned long)gConfig.sendIntervalSeconds);
}

void loop() {
    const uint32_t now = millis();

    if (gPortal != nullptr) {
        gPortal->update(now);
    } else {
        gWifi.update();
        gLocator.update();
        if (gCredentialsPending) {
            checkPendingCredentials(now);
        }

        // The only purpose of the device is to send: the cycle runs only while
        // connected. After a disconnection the overdue cycle runs immediately.
        if (gWifi.isConnected()) {
            const uint32_t t = millis();
            if (gBusiness.update(t)) {
                logCycle(gBusiness.status(), t);
                gCycleDone = true;
            }
        }
        manageDeepSleep(millis());
    }

    // Reset button: held for 5 s erases the credentials; the LED blinks
    // 5 times to confirm (not with deep sleep: GPIO16 is tied to RST, the
    // confirmation is the log only), then the sensor restarts once it is
    // released.
    if (gResetButton.update(now)) {
        LOG_WARN("Tasto reset tenuto premuto: cancello le credenziali");
        if (gCredentialStore.clear()) {
            gStatusLed.blink(5);
            LOG_WARN("Credenziali cancellate%s: rilascia il tasto, riavvio in modalita' configurazione",
                     gStatusLed.enabled() ? "" : " (LED disattivato: GPIO16 collegato a RST per il deep sleep)");
            gResetButton.waitForRelease(10000);
            delay(100);
            ESP.restart();
        }
    }

    delay(10); // nothing else to do: let the Wi-Fi stack run
}

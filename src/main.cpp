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
#include "platform/Log.h"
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
provisioning::StatusLed gStatusLed(gConfig.statusLedPin, gConfig.statusLedActiveLow);
provisioning::SetupPortal* gPortal = nullptr; // created only in setup mode
// Watches the first connection of credentials just saved from the setup page.
provisioning::PendingConnection gPendingConnection(gConfig.firstConnectTimeoutMs);
bool gCredentialsPending = false;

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

    gWifi.begin(gConfig.hostname, gConfig.ssid, gConfig.password);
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
            }
        }
    }

    // Reset button: held for 5 s erases the credentials; the LED blinks
    // 5 times to confirm, then the sensor restarts once it is released.
    if (gResetButton.update(now)) {
        LOG_WARN("Tasto reset tenuto premuto: cancello le credenziali");
        if (gCredentialStore.clear()) {
            gStatusLed.blink(5);
            LOG_WARN("Credenziali cancellate: rilascia il tasto, riavvio in modalita' configurazione");
            gResetButton.waitForRelease(10000);
            delay(100);
            ESP.restart();
        }
    }

    delay(10); // nothing else to do: let the Wi-Fi stack run
}

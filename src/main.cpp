// Remote Surface Sensor - ESP-WROOM-02 (ESP8266).
//
// Measures the wall surface temperature and sends it to AirMonitor through
// its remote sensor API (POST /api/v1/remote).
//
// Layers:
//   domain::services  DTOs of the AirMonitor remote API (the contract)
//   domain::business  IBusiness + Business (measure/send cycle), ports for
//                     the sensor (ISurfaceSensor) and the client (IRemoteClient)
//   client            HTTP client (HttpRemoteClient) and JSON mapping
//   sensors, platform: infrastructure (sensor drivers, Wi-Fi, logging)

#include <Arduino.h>

#include "AppConfig.h"
#include "client/HttpRemoteClient.h"
#include "client/ServerLocator.h"
#include "domain/business/Business.h"
#include "platform/Log.h"
#include "platform/WifiConnection.h"
#include "sensors/MockSurfaceSensor.h"

using namespace surfacesensor;
using domain::services::RemotePostStatus;

namespace {

const AppConfig gConfig;

#if USE_MOCK_SENSOR
// Random values in 10-14 °C, until the real sensor is wired.
MockSurfaceSensor gSensor(gConfig.mockMinC, gConfig.mockMaxC);
#else
#error "No real surface sensor driver yet: build with USE_MOCK_SENSOR=1"
#endif

WifiConnection gWifi;
client::ServerLocator gLocator(gConfig);
client::HttpRemoteClient gClient(gConfig, gLocator);
domain::business::Business gBusiness(gConfig, gSensor, gClient);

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
    if (st.lastResult.status == RemotePostStatus::Ok) {
        LOG_INFO("Inviato %.2f C (HTTP %d, totale inviati %lu)", t, st.lastResult.httpCode,
                 (unsigned long)st.sent);
    } else {
        LOG_WARN("Invio di %.2f C fallito: %s - %s (HTTP %d, nuovo tentativo tra %lus)", t,
                 toString(st.lastResult.status), st.lastResult.error, st.lastResult.httpCode,
                 (unsigned long)nextInS);
    }
}

} // namespace

void setup() {
    Serial.begin(115200);
    delay(100);
    Serial.println();
    LOG_INFO("Avvio Remote Surface Sensor v%s (device '%s')", gConfig.firmwareVersion, gConfig.deviceId);

    if (!gSensor.begin()) {
        LOG_ERROR("Inizializzazione sensore %s fallita: %s", gSensor.name(), gSensor.lastError());
    } else if (gSensor.isSimulated()) {
        LOG_WARN("Sensore simulato: valori casuali %.0f-%.0f C", gConfig.mockMinC, gConfig.mockMaxC);
    }

    gWifi.begin(gConfig.hostname, gConfig.ssid, gConfig.password);
    if (gConfig.serverMdnsName[0] != '\0') {
        LOG_INFO("Invio a http://%s.local%s ogni %lus (riserva: %s)", gConfig.serverMdnsName, gConfig.serverPath,
                 (unsigned long)gConfig.sendIntervalSeconds, gConfig.serverHost[0] != '\0' ? gConfig.serverHost : "nessuna");
    } else {
        LOG_INFO("Invio a http://%s:%u%s ogni %lus", gConfig.serverHost, (unsigned)gConfig.serverPort,
                 gConfig.serverPath, (unsigned long)gConfig.sendIntervalSeconds);
    }
}

void loop() {
    gWifi.update();
    gLocator.update();

    // The only purpose of the device is to send: the cycle runs only while
    // connected. After a disconnection the overdue cycle runs immediately.
    if (gWifi.isConnected()) {
        const uint32_t now = millis();
        if (gBusiness.update(now)) {
            logCycle(gBusiness.status(), now);
        }
    }

    delay(10); // nothing else to do: let the Wi-Fi stack run
}

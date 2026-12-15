#include "WifiConnection.h"

#include <ESP8266WiFi.h>
#include <string.h>

#include "platform/Log.h"

namespace surfacesensor {

bool WifiConnection::begin(const char* hostname, const char* ssid, const char* password) {
    mConfigured = ssid != nullptr && ssid[0] != '\0' && strcmp(ssid, "YOUR_WIFI_SSID") != 0;

    WiFi.persistent(false); // do not wear the flash with credentials
    WiFi.mode(WIFI_STA);
    WiFi.hostname(hostname);
    WiFi.setAutoReconnect(true);

    if (!mConfigured) {
        LOG_ERROR("Wi-Fi: credenziali non configurate (crea include/Secrets.h)");
        return false;
    }
    LOG_INFO("Wi-Fi: connessione in corso...");
    WiFi.begin(ssid, password);
    return true;
}

bool WifiConnection::isConnected() const { return WiFi.status() == WL_CONNECTED; }

void WifiConnection::update() {
    const bool connected = isConnected();
    if (connected && !mWasConnected) {
        LOG_INFO("Wi-Fi connesso: IP %s, RSSI %d dBm", WiFi.localIP().toString().c_str(), (int)WiFi.RSSI());
    } else if (!connected && mWasConnected) {
        LOG_WARN("Wi-Fi disconnesso, riconnessione automatica in corso");
    }
    mWasConnected = connected;
}

} // namespace surfacesensor

#include "WifiConnection.h"

#include <ESP8266WiFi.h>
#include <string.h>

#include "platform/Log.h"

namespace surfacesensor {

bool WifiConnection::begin(const char* hostname, const char* ssid, const char* password, const Hint* hint) {
    mConfigured = ssid != nullptr && ssid[0] != '\0';
    mSsid = ssid;
    mPassword = password;

    WiFi.persistent(false); // do not wear the flash with credentials
    WiFi.mode(WIFI_STA);
    WiFi.hostname(hostname);
    WiFi.setAutoReconnect(true);

    if (!mConfigured) {
        LOG_ERROR("Wi-Fi: credenziali non configurate");
        return false;
    }
    mUsingHint = hint != nullptr && hint->channel != 0;
    if (mUsingHint) {
        LOG_INFO("Wi-Fi: connessione rapida (canale %u)...", (unsigned)hint->channel);
        WiFi.begin(ssid, password, hint->channel, hint->bssid, true);
    } else {
        LOG_INFO("Wi-Fi: connessione in corso...");
        WiFi.begin(ssid, password);
    }
    return true;
}

bool WifiConnection::dropHint() {
    if (!mUsingHint || !mConfigured || isConnected()) return false;
    mUsingHint = false;
    LOG_WARN("Wi-Fi: connessione rapida non riuscita, ricerca della rete");
    WiFi.disconnect();
    WiFi.begin(mSsid, mPassword);
    return true;
}

bool WifiConnection::currentHint(Hint& out) const {
    if (!isConnected()) return false;
    const uint8_t* bssid = WiFi.BSSID();
    if (bssid == nullptr) return false;
    out.channel = (uint8_t)WiFi.channel();
    memcpy(out.bssid, bssid, sizeof(out.bssid));
    return out.channel != 0;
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

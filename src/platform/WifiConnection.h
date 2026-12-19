#pragma once

#include <stdint.h>

namespace surfacesensor {

// WifiConnection: station mode with automatic reconnection, non-blocking.
//
// Fast connection (deep sleep): with a hint (channel + BSSID of the access
// point saved before sleeping) the station joins without scanning. If the
// hint is stale (router moved to another channel, replaced), dropHint()
// starts a normal connection.
class WifiConnection {
  public:
    struct Hint {
        uint8_t channel = 0; // 0 = none
        uint8_t bssid[6] = {0};
    };

    // Returns false when no SSID is given. `hint` may be nullptr.
    bool begin(const char* hostname, const char* ssid, const char* password, const Hint* hint = nullptr);

    // A hint was used and the connection did not come: connect normally.
    // Returns true if it restarted the connection.
    bool dropHint();
    bool usingHint() const { return mUsingHint; }

    // Channel and BSSID of the current connection (false if not connected).
    bool currentHint(Hint& out) const;

    // Call every loop: logs connections and disconnections.
    void update();

    bool isConnected() const;

  private:
    bool mConfigured = false;
    bool mUsingHint = false;
    const char* mSsid = "";
    const char* mPassword = "";
    bool mWasConnected = false;
};

} // namespace surfacesensor

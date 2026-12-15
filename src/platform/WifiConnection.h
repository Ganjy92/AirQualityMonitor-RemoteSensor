#pragma once

#include <stdint.h>

namespace surfacesensor {

// WifiConnection: station mode with automatic reconnection, non-blocking.
class WifiConnection {
  public:
    // Returns false when the credentials are still the placeholders.
    bool begin(const char* hostname, const char* ssid, const char* password);

    // Call every loop: logs connections and disconnections.
    void update();

    bool isConnected() const;

  private:
    bool mConfigured = false;
    bool mWasConnected = false;
};

} // namespace surfacesensor

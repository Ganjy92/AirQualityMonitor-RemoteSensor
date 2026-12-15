#pragma once

#include <IPAddress.h>
#include <stdint.h>

#include "AppConfig.h"

namespace surfacesensor::client {

// ServerLocator: finds AirMonitor on the local network.
//
// The ESP8266 DNS resolver cannot resolve "<name>.local" names, so AirMonitor
// is looked up through mDNS service discovery: a query for "_http._tcp"
// answered by the host named AppConfig::serverMdnsName. The address found is
// cached until invalidate() (called after a network error), so the query
// (about 1 s, blocking) runs only at the first send and after failures.
//
// When mDNS finds nothing, AppConfig::serverHost (optional, Secrets.h) is
// used as a fallback: an IP address or a name resolvable by the normal DNS.
class ServerLocator {
  public:
    struct Target {
        bool found = false;
        char host[40] = {}; // IP address or host name, for HTTPClient::begin
        uint16_t port = 0;
    };

    explicit ServerLocator(const AppConfig& config) : mConfig(config) {}

    // True when there is at least one way to find the server.
    bool isConfigured() const;

    // Call only while Wi-Fi is connected. May block for the mDNS query.
    Target locate();

    // Forget the cached address: the next locate() queries mDNS again.
    void invalidate() { mCached = false; }

    // Call every loop (keeps the mDNS responder running).
    void update();

  private:
    bool startMdns();
    bool queryMdns(IPAddress& ip, uint16_t& port);

    const AppConfig& mConfig;
    bool mMdnsStarted = false;
    bool mCached = false;
    IPAddress mCachedIp;
    uint16_t mCachedPort = 0;
};

} // namespace surfacesensor::client

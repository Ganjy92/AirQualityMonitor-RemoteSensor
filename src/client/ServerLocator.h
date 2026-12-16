#pragma once

#include <IPAddress.h>
#include <stddef.h>
#include <stdint.h>

#include "AppConfig.h"

namespace surfacesensor::client {

// ServerLocator: finds AirMonitor on the local network.
//
// AppConfig::server (from the setup page) is either an mDNS name, looked up
// through service discovery ("_http._tcp" answered by that host), or an IP /
// DNS name used as is (see ServerAddress.h). The mDNS answer is cached until
// invalidate() (called after a network error), so the query (about 1 s,
// blocking) runs only at the first send and after failures.
class ServerLocator {
  public:
    struct Target {
        bool found = false;
        char host[64] = {}; // IP address or host name, for HTTPClient::begin
        uint16_t port = 0;
    };

    explicit ServerLocator(const AppConfig& config) : mConfig(config) {}

    bool isConfigured() const { return mConfig.server != nullptr && mConfig.server[0] != '\0'; }

    // Call only while Wi-Fi is connected. May block for the mDNS query.
    Target locate();

    // Forget the cached address: the next locate() queries mDNS again.
    void invalidate() { mCached = false; }

    // Call every loop (keeps the mDNS responder running).
    void update();

    // Setup page check, with Wi-Fi connected: is AirMonitor reachable at
    // `server`? Writes a short message for the page into `note`.
    // `hostname` starts mDNS if needed.
    static bool probe(const char* server, uint16_t defaultPort, uint16_t timeoutMs, const char* hostname,
                      char* note, size_t noteSize);

    // Starts the mDNS responder once (shared by the whole firmware).
    static bool startMdns(const char* hostname);

  private:
    static bool queryMdns(const char* name, uint16_t timeoutMs, uint16_t defaultPort, IPAddress& ip,
                          uint16_t& port);

    const AppConfig& mConfig;
    bool mCached = false;
    IPAddress mCachedIp;
    uint16_t mCachedPort = 0;
};

} // namespace surfacesensor::client

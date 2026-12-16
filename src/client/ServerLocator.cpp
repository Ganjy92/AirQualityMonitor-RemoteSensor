#include "ServerLocator.h"

#include <ESP8266WiFi.h>
#include <ESP8266mDNS.h>
#include <WiFiClient.h>
#include <string.h>
#include <strings.h>

#include "client/ServerAddress.h"
#include "platform/Log.h"

namespace surfacesensor::client {

namespace {

bool gMdnsStarted = false;

// "airmonitor.local" (or "airmonitor") matches the name "airmonitor".
bool hostMatches(const char* answer, const char* name) {
    if (answer == nullptr) return false;
    const size_t len = strlen(name);
    return strncasecmp(answer, name, len) == 0 && (answer[len] == '\0' || answer[len] == '.');
}

void copyHost(char* dst, size_t size, const char* src) {
    strncpy(dst, src, size - 1);
    dst[size - 1] = '\0';
}

} // namespace

ServerLocator::Target ServerLocator::locate() {
    Target t;
    if (!isConfigured()) return t;

    char name[64];
    if (!mdnsName(mConfig.server, name, sizeof(name))) {
        // IP or normal DNS name: HTTPClient resolves it.
        t.found = true;
        copyHost(t.host, sizeof(t.host), mConfig.server);
        t.port = mConfig.serverPort;
        return t;
    }

    if (!mCached) {
        mCached = startMdns(mConfig.hostname) &&
                  queryMdns(name, mConfig.mdnsQueryTimeoutMs, mConfig.serverPort, mCachedIp, mCachedPort);
        if (mCached) {
            LOG_INFO("mDNS: %s.local trovato a %s:%u", name, mCachedIp.toString().c_str(), (unsigned)mCachedPort);
        } else {
            LOG_WARN("mDNS: %s.local non trovato", name);
        }
    }
    if (mCached) {
        t.found = true;
        copyHost(t.host, sizeof(t.host), mCachedIp.toString().c_str());
        t.port = mCachedPort;
    }
    return t;
}

void ServerLocator::update() {
    if (gMdnsStarted) MDNS.update();
}

bool ServerLocator::probe(const char* server, uint16_t defaultPort, uint16_t timeoutMs, const char* hostname,
                          char* note, size_t noteSize) {
    char name[64];
    if (mdnsName(server, name, sizeof(name))) {
        IPAddress ip;
        uint16_t port = 0;
        if (startMdns(hostname) && queryMdns(name, timeoutMs, defaultPort, ip, port)) {
            snprintf(note, noteSize, "AirMonitor trovato a %s:%u", ip.toString().c_str(), (unsigned)port);
            return true;
        }
        snprintf(note, noteSize, "AirMonitor (%s.local) non trovato: e' acceso e sulla stessa rete?", name);
        return false;
    }

    WiFiClient tcp;
    tcp.setTimeout(timeoutMs);
    if (tcp.connect(server, defaultPort)) {
        tcp.stop();
        snprintf(note, noteSize, "AirMonitor raggiungibile a %s:%u", server, (unsigned)defaultPort);
        return true;
    }
    snprintf(note, noteSize, "AirMonitor non raggiungibile a %s:%u", server, (unsigned)defaultPort);
    return false;
}

bool ServerLocator::startMdns(const char* hostname) {
    if (!gMdnsStarted) {
        // The responder is needed to send queries; it also advertises the
        // sensor as <hostname>.local.
        gMdnsStarted = MDNS.begin(hostname);
        if (!gMdnsStarted) LOG_ERROR("mDNS: avvio fallito");
    }
    return gMdnsStarted;
}

bool ServerLocator::queryMdns(const char* name, uint16_t timeoutMs, uint16_t defaultPort, IPAddress& ip,
                              uint16_t& port) {
    const uint32_t count = MDNS.queryService("http", "tcp", timeoutMs);
    bool found = false;
    for (uint32_t i = 0; i < count && !found; ++i) {
        if (!hostMatches(MDNS.answerHostname(i), name)) continue;
        const IPAddress answerIp = MDNS.answerIP(i);
        if (answerIp.isSet()) {
            ip = answerIp;
            const uint16_t answerPort = MDNS.answerPort(i);
            port = answerPort != 0 ? answerPort : defaultPort;
            found = true;
        }
    }
    MDNS.removeQuery();
    return found;
}

} // namespace surfacesensor::client
